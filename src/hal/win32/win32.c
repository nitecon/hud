#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <io.h>
#include <ole2.h>
#include <shellapi.h>

#include "win32.h"

#include <stdlib.h>
#include <string.h>

/* Messages of our own. WM_HUD_LATER carries an event that arrived while the
   handler or a table function was running: the event type, with LATER_COPY
   if the copy key was held, and the pointer position in pixels as for
   WM_MOUSEMOVE. WM_HUD_FRAME comes once the display has shown a frame.
   WM_HUD_PAINT asks a transparent window for a paint, as it gets no useful
   WM_PAINT. */
enum { WM_HUD_INPUT = WM_APP, WM_HUD_INPUT_ENDED, WM_HUD_LATER, WM_HUD_FRAME, WM_HUD_PAINT };
enum { LATER_COPY = 0x100 };

/* The timer of a wake after some time. */
enum { WAKE_TIMER = 1 };

static const wchar_t class_name[] = L"hud";

typedef struct drop_target drop_target;

struct hal_window {
    HWND hwnd;
    hud_handle node;
    bool title_bar;
    bool transparent;  /* layered, with its pixels' alpha */
    bool paint;        /* WM_HUD_PAINT is on its way */
    bool pressed;      /* the window has the capture for a press */
    bool nonclient;    /* the pointer is over the window, outside what Windows takes as its client area */
    int width, height; /* the size last reported, in pixels */
    float scale;
    bool maximized;    /* as last reported */
    HCURSOR cursor;    /* over the client area */
    hal_cursor shape;  /* the one asked for */
    bool frame;        /* wants a paint at the display's next frame */
    drop_target *drop; /* registered with OLE, or NULL */
};

/* The one platform of the process: the main thread's, while run runs. */
typedef struct {
    hal_handler handler;
    hal_hit hit;
    void *context;
    int busy; /* inside the handler or a table function */
    HWND input; /* message-only window that the reader posts to */
    HANDLE in, thread;
    HANDLE handled; /* set when the main thread is done with the buffer */
    HANDLE pacer;   /* waits for the display's frames while frame_wanted is set */
    HANDLE frame_wanted;
    volatile LONG stopping;
    char buffer[4096];
} platform_state;

static platform_state platform;

/* The steady clock of every event, in seconds. */
static double now(void)
{
    LARGE_INTEGER count, frequency;
    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&frequency);
    return (double)count.QuadPart / (double)frequency.QuadPart;
}

static void deliver(hal_event event)
{
    if (!platform.handler)
        return;
    platform.busy++;
    platform.handler(platform.context, &event);
    platform.busy--;
}

/* Delivers a window event now, or later if that would be inside a call. For
   pointer events, lparam holds the position in pixels, and copy whether the
   copy key, Ctrl, was held. */
static void send(hal_window *w, hal_event_type type, LPARAM lparam, bool copy)
{
    if (platform.busy) {
        PostMessageW(w->hwnd, WM_HUD_LATER, (WPARAM)type | (copy ? LATER_COPY : 0), lparam);
        return;
    }
    hal_event event = {.type = type, .window = w->node, .time = now(), .copy = copy};
    if (type == HAL_RESIZED) {
        RECT r;
        float scale = (float)GetDpiForWindow(w->hwnd) / 96;
        bool maximized = IsZoomed(w->hwnd) != 0;
        if (IsIconic(w->hwnd) || !GetClientRect(w->hwnd, &r) ||
            (r.right == w->width && r.bottom == w->height && scale == w->scale && maximized == w->maximized))
            return;
        w->width = event.width = r.right;
        w->height = event.height = r.bottom;
        w->scale = event.scale = scale;
        w->maximized = event.maximized = maximized;
    }
    /* The middle of the pixel. */
    event.x = ((float)GET_X_LPARAM(lparam) + 0.5f) / w->scale;
    event.y = ((float)GET_Y_LPARAM(lparam) + 0.5f) / w->scale;
    deliver(event);
}

/* Files dragged in from another program, through OLE (architecture 7.9).
   OLE may hold the target after the window has gone, so it is counted and
   forgets the window when that closes. */
struct drop_target {
    IDropTarget target; /* first, so that OLE's pointer is the whole */
    LONG refs;
    hal_window *window; /* NULL once closed */
    bool files;         /* what is over the window is files */
};

static drop_target *drop_of(IDropTarget *target)
{
    return (drop_target *)target;
}

static HRESULT STDMETHODCALLTYPE drop_query(IDropTarget *target, REFIID id, void **object)
{
    if (!IsEqualIID(id, &IID_IUnknown) && !IsEqualIID(id, &IID_IDropTarget)) {
        *object = NULL;
        return E_NOINTERFACE;
    }
    *object = target;
    IDropTarget_AddRef(target);
    return S_OK;
}

static ULONG STDMETHODCALLTYPE drop_add_ref(IDropTarget *target)
{
    return (ULONG)InterlockedIncrement(&drop_of(target)->refs);
}

static ULONG STDMETHODCALLTYPE drop_release(IDropTarget *target)
{
    LONG refs = InterlockedDecrement(&drop_of(target)->refs);
    if (refs == 0)
        free(drop_of(target));
    return (ULONG)refs;
}

static const FORMATETC hdrop_format = {CF_HDROP, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};

/* Whether the cursor the window last asked for lets files be dropped. */
static bool allows_drop(const hal_window *w)
{
    return w->shape == HAL_CURSOR_COPY || w->shape == HAL_CURSOR_MOVE;
}

/* Delivers files moving to the screen point, or leaving, and answers OLE
   with the cursor the handler then asks for: a copy, never a move, as a
   source told it moved may delete the files. The target is held meanwhile,
   as the handler may close the window. */
static DWORD files_event(drop_target *d, hal_event_type type, POINTL point)
{
    hal_window *w = d->window;
    if (!w || !d->files || platform.busy)
        return DROPEFFECT_NONE;
    POINT p = {point.x, point.y};
    ScreenToClient(w->hwnd, &p);
    send(w, type, MAKELPARAM(p.x, p.y), false);
    return d->window && allows_drop(d->window) ? DROPEFFECT_COPY : DROPEFFECT_NONE;
}

/* Only files are taken, and only if the source lets them be copied. */
static HRESULT STDMETHODCALLTYPE drop_enter(IDropTarget *target, IDataObject *data, DWORD keys, POINTL point,
                                            DWORD *effect)
{
    (void)keys;
    drop_target *d = drop_of(target);
    FORMATETC format = hdrop_format;
    IDropTarget_AddRef(target);
    d->files = (*effect & DROPEFFECT_COPY) && IDataObject_QueryGetData(data, &format) == S_OK;
    *effect = files_event(d, HAL_FILES_MOVE, point);
    IDropTarget_Release(target);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE drop_over(IDropTarget *target, DWORD keys, POINTL point, DWORD *effect)
{
    (void)keys;
    IDropTarget_AddRef(target);
    *effect = files_event(drop_of(target), HAL_FILES_MOVE, point);
    IDropTarget_Release(target);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE drop_leave(IDropTarget *target)
{
    drop_target *d = drop_of(target);
    IDropTarget_AddRef(target);
    files_event(d, HAL_FILES_LEAVE, (POINTL){0, 0});
    d->files = false;
    IDropTarget_Release(target);
    return S_OK;
}

/* Each file's path as UTF-8, any length. One that cannot be written as
   UTF-8 is left out. Sets *count, and *text to the block the paths are in,
   which is released with the result by free(). */
static hud_str *drop_paths(HDROP drop, size_t *count, char **text)
{
    UINT files = DragQueryFileW(drop, 0xFFFFFFFF, NULL, 0);
    hud_str *paths = hud_realloc(NULL, files ? files : 1, sizeof *paths);
    size_t *ends = hud_realloc(NULL, files ? files : 1, sizeof *ends);
    size_t len = 0;
    *text = NULL;
    *count = 0;
    for (UINT i = 0; i < files; i++) {
        UINT wide_len = DragQueryFileW(drop, i, NULL, 0);
        wchar_t *wide = hud_realloc(NULL, (size_t)wide_len + 1, sizeof *wide);
        int size = wide_len && DragQueryFileW(drop, i, wide, wide_len + 1) == wide_len
                       ? WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, (int)wide_len, NULL, 0, NULL, NULL)
                       : 0;
        if (size > 0) {
            *text = hud_realloc(*text, len + (size_t)size, 1);
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, (int)wide_len, *text + len, size, NULL, NULL);
            len += (size_t)size;
            ends[(*count)++] = len;
        }
        free(wide);
    }
    /* The block may have moved while growing, so the paths are made last. */
    for (size_t i = 0, start = 0; i < *count; start = ends[i++])
        paths[i] = (hud_str){*text + start, ends[i] - start};
    free(ends);
    return paths;
}

/* Delivers the paths, or a leave if there are none, and answers OLE as for
   the last move. */
static HRESULT STDMETHODCALLTYPE drop_drop(IDropTarget *target, IDataObject *data, DWORD keys, POINTL point,
                                           DWORD *effect)
{
    (void)keys;
    drop_target *d = drop_of(target);
    hal_window *w = d->window;
    bool files = d->files;
    d->files = false;
    *effect = DROPEFFECT_NONE;
    if (!w || !files || platform.busy)
        return S_OK;
    bool allowed = allows_drop(w);

    FORMATETC format = hdrop_format;
    STGMEDIUM medium;
    size_t count = 0;
    char *text = NULL;
    hud_str *paths = NULL;
    if (IDataObject_GetData(data, &format, &medium) == S_OK) {
        if (medium.tymed == TYMED_HGLOBAL)
            paths = drop_paths((HDROP)medium.hGlobal, &count, &text);
        ReleaseStgMedium(&medium);
    }
    POINT p = {point.x, point.y};
    ScreenToClient(w->hwnd, &p);
    hal_event event = {.type = count ? HAL_FILES_DROP : HAL_FILES_LEAVE,
                       .window = w->node,
                       .time = now(),
                       .x = ((float)p.x + 0.5f) / w->scale,
                       .y = ((float)p.y + 0.5f) / w->scale,
                       .paths = paths,
                       .path_count = count};
    deliver(event);
    free(paths);
    free(text);
    *effect = count && allowed ? DROPEFFECT_COPY : DROPEFFECT_NONE;
    return S_OK;
}

static IDropTargetVtbl drop_methods = {drop_query, drop_add_ref, drop_release, drop_enter, drop_over, drop_leave,
                                       drop_drop};

/* Lets files be dropped on the window, if OLE can be used on this thread. */
static void register_drop(hal_window *w)
{
    static HRESULT ole = E_FAIL;
    if (FAILED(ole))
        ole = OleInitialize(NULL);
    if (FAILED(ole))
        return;
    drop_target *d = hud_realloc(NULL, 1, sizeof *d);
    *d = (drop_target){.target = {.lpVtbl = &drop_methods}, .refs = 1, .window = w};
    if (FAILED(RegisterDragDrop(w->hwnd, &d->target))) {
        free(d);
        return;
    }
    w->drop = d;
}

static void revoke_drop(hal_window *w)
{
    if (!w->drop)
        return;
    RevokeDragDrop(w->hwnd);
    w->drop->window = NULL;
    IDropTarget_Release(&w->drop->target);
    w->drop = NULL;
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);

/* Paints a window of ours that wants the frame. */
static BOOL CALLBACK paint_frame(HWND hwnd, LPARAM unused)
{
    (void)unused;
    hal_window *w = (hal_window *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if ((WNDPROC)GetWindowLongPtrW(hwnd, GWLP_WNDPROC) == window_proc && w && w->frame) {
        w->frame = false;
        send(w, HAL_PAINT, 0, false);
    }
    return TRUE;
}

static LRESULT input_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_HUD_INPUT:
        deliver((hal_event){.type = HAL_INPUT, .bytes = {platform.buffer, (size_t)wparam}});
        SetEvent(platform.handled);
        return 0;
    case WM_HUD_INPUT_ENDED:
        deliver((hal_event){.type = HAL_INPUT_ENDED, .failed = wparam != 0});
        return 0;
    case WM_HUD_FRAME:
        EnumThreadWindows(GetCurrentThreadId(), paint_frame, 0);
        return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

/* The thickness of the resize frame, in pixels. */
static int frame(HWND hwnd)
{
    UINT dpi = GetDpiForWindow(hwnd);
    return GetSystemMetricsForDpi(SM_CYFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}

/* Fits the content of a window without a title bar into the rectangle that
   Windows proposes for the whole window: the sides and bottom keep their
   resize frame, and the top has none. Maximized, the window reaches beyond
   the screen by the frame on every side, so the top is inset by as much, and
   a pixel is left free on an edge with a taskbar that hides itself, so that
   it can still appear. */
static void fit_content(HWND hwnd, RECT *r)
{
    LONG top = r->top;
    DefWindowProcW(hwnd, WM_NCCALCSIZE, TRUE, (LPARAM)r);
    r->top = top;
    if (!IsZoomed(hwnd))
        return;
    r->top += frame(hwnd);

    APPBARDATA bar = {.cbSize = sizeof bar};
    if (!(SHAppBarMessage(ABM_GETSTATE, &bar) & ABS_AUTOHIDE))
        return;
    MONITORINFO monitor = {.cbSize = sizeof monitor};
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor))
        return;
    static const UINT edges[] = {ABE_TOP, ABE_BOTTOM, ABE_LEFT, ABE_RIGHT};
    for (size_t i = 0; i < sizeof edges / sizeof *edges; i++) {
        bar.uEdge = edges[i];
        bar.rc = monitor.rcMonitor;
        if (!SHAppBarMessage(ABM_GETAUTOHIDEBAREX, &bar))
            continue;
        if (edges[i] == ABE_TOP)
            r->top++;
        else if (edges[i] == ABE_BOTTOM)
            r->bottom--;
        else if (edges[i] == ABE_LEFT)
            r->left++;
        else
            r->right--;
    }
}

/* What Windows should take a point of a window without a title bar to be:
   the resize frame at the sides and bottom, a band along the top, and then
   what the content says. lparam is the point on the screen. */
static LRESULT hit_test(hal_window *w, LPARAM lparam)
{
    LRESULT hit = DefWindowProcW(w->hwnd, WM_NCHITTEST, 0, lparam);
    if (hit != HTCLIENT)
        return hit;
    POINT p = {GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
    RECT r;
    ScreenToClient(w->hwnd, &p);
    GetClientRect(w->hwnd, &r);
    int band = frame(w->hwnd);
    /* A transparent window has no edge to resize it by. */
    if (!w->transparent && !IsZoomed(w->hwnd) && p.y < band)
        return p.x < band ? HTTOPLEFT : p.x >= r.right - band ? HTTOPRIGHT : HTTOP;
    if (platform.busy || !platform.hit)
        return HTCLIENT;
    /* The middle of the pixel. */
    hal_part part = platform.hit(platform.context, w->node, ((float)p.x + 0.5f) / w->scale,
                                 ((float)p.y + 0.5f) / w->scale);
    return part == HAL_PART_DRAG ? HTCAPTION : part == HAL_PART_MAXIMIZE ? HTMAXBUTTON : HTCLIENT;
}

/* The point of a non-client mouse message, on the screen, as a client mouse
   message has it. */
static LPARAM client_point(HWND hwnd, LPARAM lparam)
{
    POINT p = {GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
    ScreenToClient(hwnd, &p);
    return MAKELPARAM(p.x, p.y);
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (hwnd == platform.input)
        return input_proc(hwnd, message, wparam, lparam);
    hal_window *w = (hal_window *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (!w)
        return DefWindowProcW(hwnd, message, wparam, lparam);

    switch (message) {
    case WM_HUD_LATER:
        send(w, (hal_event_type)(wparam & ~(WPARAM)LATER_COPY), lparam, (wparam & LATER_COPY) != 0);
        return 0;
    case WM_HUD_PAINT:
        w->paint = false;
        send(w, HAL_PAINT, 0, false);
        return 0;
    case WM_NCCALCSIZE:
        if (!wparam || w->title_bar || w->transparent)
            break;
        fit_content(hwnd, &((NCCALCSIZE_PARAMS *)lparam)->rgrc[0]);
        return 0;
    case WM_NCHITTEST:
        if (w->title_bar)
            break;
        return hit_test(w, lparam);
    /* Without a title bar, the content covers what Windows takes to be
       outside the client area, where the content moves the window and over
       its maximize button. The pointer is handled there as it is inside, and
       over the button Windows draws and tracks no button of its own. */
    case WM_NCMOUSEMOVE:
        if (w->title_bar)
            break;
        if (!w->nonclient) {
            TRACKMOUSEEVENT track = {sizeof track, TME_LEAVE | TME_NONCLIENT, hwnd, 0};
            TrackMouseEvent(&track);
            w->nonclient = true;
        }
        send(w, HAL_POINTER_MOVE, client_point(hwnd, lparam), GetKeyState(VK_CONTROL) < 0);
        if (wparam != HTMAXBUTTON)
            break;
        return 0;
    case WM_NCMOUSELEAVE:
        if (w->nonclient) {
            w->nonclient = false;
            send(w, HAL_POINTER_LEAVE, 0, false);
        }
        break;
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        if (wparam != HTMAXBUTTON)
            break;
        SetCapture(hwnd);
        w->pressed = true;
        send(w, HAL_POINTER_DOWN, client_point(hwnd, lparam), GetKeyState(VK_CONTROL) < 0);
        return 0;
    case WM_NCLBUTTONUP:
        if (wparam != HTMAXBUTTON)
            break;
        send(w, HAL_POINTER_UP, client_point(hwnd, lparam), GetKeyState(VK_CONTROL) < 0);
        return 0;
    case WM_GETMINMAXINFO: {
        /* Maximized, a window without a frame would cover the taskbar too. */
        MONITORINFO monitor = {.cbSize = sizeof monitor};
        if (!w->transparent || !GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor))
            break;
        MINMAXINFO *info = (MINMAXINFO *)lparam;
        info->ptMaxPosition.x = monitor.rcWork.left - monitor.rcMonitor.left;
        info->ptMaxPosition.y = monitor.rcWork.top - monitor.rcMonitor.top;
        info->ptMaxSize.x = monitor.rcWork.right - monitor.rcWork.left;
        info->ptMaxSize.y = monitor.rcWork.bottom - monitor.rcWork.top;
        return 0;
    }
    case WM_SIZE:
        send(w, HAL_RESIZED, 0, false);
        return 0;
    case WM_DPICHANGED: {
        const RECT *r = (const RECT *)lparam;
        SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        send(w, HAL_RESIZED, 0, false); /* in case only the scale changed */
        return 0;
    }
    case WM_SETCURSOR:
        if ((HWND)wparam != hwnd || LOWORD(lparam) != HTCLIENT)
            break;
        SetCursor(w->cursor);
        return TRUE;
    case WM_ERASEBKGND:
        return 1; /* the paint covers it, so erasing would only flicker */
    case WM_PAINT:
        ValidateRect(hwnd, NULL);
        send(w, HAL_PAINT, 0, false);
        return 0;
    case WM_TIMER:
        if (wparam != WAKE_TIMER)
            break;
        KillTimer(hwnd, WAKE_TIMER);
        send(w, HAL_PAINT, 0, false);
        return 0;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT track = {sizeof track, TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&track);
        send(w, HAL_POINTER_MOVE, lparam, (wparam & MK_CONTROL) != 0);
        return 0;
    }
    case WM_MOUSELEAVE:
        send(w, HAL_POINTER_LEAVE, 0, false);
        return 0;
    case WM_LBUTTONDOWN:
        SetCapture(hwnd);
        w->pressed = true;
        send(w, HAL_POINTER_DOWN, lparam, (wparam & MK_CONTROL) != 0);
        return 0;
    case WM_LBUTTONUP:
        send(w, HAL_POINTER_UP, lparam, (wparam & MK_CONTROL) != 0);
        if (w->pressed) {
            w->pressed = false; /* so that releasing it is not a loss */
            ReleaseCapture();
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (w->pressed) {
            w->pressed = false;
            send(w, HAL_CAPTURE_LOST, 0, false);
        }
        return 0;
    case WM_KEYDOWN:
        if (wparam != VK_ESCAPE)
            break;
        send(w, HAL_ESCAPE, 0, false);
        return 0;
    case WM_CLOSE:
        send(w, HAL_CLOSE_REQUESTED, 0, false); /* the host decides */
        return 0;
    case WM_DESTROY:
        revoke_drop(w);
        break;
    case WM_NCDESTROY:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        free(w);
        break;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

static bool stopping(void)
{
    return InterlockedCompareExchange(&platform.stopping, 0, 0) != 0;
}

/* Reads a chunk at a time, and waits for the main thread to handle it before
   reading the next, so the buffer is never shared. ReadFile returns as soon as
   a pipe has any data. */
static DWORD WINAPI read_input(void *unused)
{
    (void)unused;
    for (;;) {
        DWORD len = 0;
        BOOL ok = ReadFile(platform.in, platform.buffer, sizeof platform.buffer, &len, NULL);
        if (stopping())
            return 0;
        if (!ok || len == 0) {
            bool failed = !ok && GetLastError() != ERROR_BROKEN_PIPE;
            PostMessageW(platform.input, WM_HUD_INPUT_ENDED, failed, 0);
            return 0;
        }
        PostMessageW(platform.input, WM_HUD_INPUT, len, 0);
        WaitForSingleObject(platform.handled, INFINITE);
        if (stopping())
            return 0;
    }
}

/* Waits for each frame of the display that a window wants, without
   spinning, and tells the main thread, also while Windows moves or resizes
   a window, as its loop handles posted messages too. */
static DWORD WINAPI pace(void *unused)
{
    (void)unused;
    while (WaitForSingleObject(platform.frame_wanted, INFINITE) == WAIT_OBJECT_0 && !stopping()) {
        /* Without composition there are no frames to wait for. */
        if (FAILED(DwmFlush()))
            Sleep(16);
        PostMessageW(platform.input, WM_HUD_FRAME, 0, 0);
    }
    return 0;
}

static bool register_class(void)
{
    WNDCLASSEXW wc = {
        .cbSize = sizeof wc,
        .lpfnWndProc = window_proc,
        .hInstance = GetModuleHandleW(NULL),
        .hCursor = LoadCursorW(NULL, (const wchar_t *)IDC_ARROW),
        .lpszClassName = class_name,
    };
    return RegisterClassExW(&wc) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

static bool run(FILE *in, hal_handler handler, hal_hit hit, void *context)
{
    /* Fails if already set, which is fine. */
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    platform.handler = handler;
    platform.hit = hit;
    platform.context = context;
    platform.busy = 0;
    platform.stopping = 0;
    platform.in = (HANDLE)_get_osfhandle(_fileno(in));
    platform.input = register_class() ? CreateWindowExW(0, class_name, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL,
                                                        GetModuleHandleW(NULL), NULL)
                                      : NULL;
    platform.handled = CreateEventW(NULL, FALSE, FALSE, NULL);
    platform.frame_wanted = CreateEventW(NULL, FALSE, FALSE, NULL);
    platform.pacer = platform.input && platform.frame_wanted ? CreateThread(NULL, 0, pace, NULL, 0, NULL) : NULL;
    platform.thread = platform.input && platform.handled && platform.pacer
                          ? CreateThread(NULL, 0, read_input, NULL, 0, NULL)
                          : NULL;

    MSG msg;
    while (platform.thread && GetMessageW(&msg, NULL, 0, 0) > 0)
        DispatchMessageW(&msg);

    /* The reader may be waiting for the buffer, or blocked in ReadFile. */
    InterlockedExchange(&platform.stopping, 1);
    if (platform.thread) {
        SetEvent(platform.handled);
        do
            CancelSynchronousIo(platform.thread);
        while (WaitForSingleObject(platform.thread, 10) == WAIT_TIMEOUT);
        CloseHandle(platform.thread);
    }
    if (platform.pacer) {
        SetEvent(platform.frame_wanted);
        WaitForSingleObject(platform.pacer, INFINITE);
        CloseHandle(platform.pacer);
    }
    if (platform.frame_wanted)
        CloseHandle(platform.frame_wanted);
    if (platform.handled)
        CloseHandle(platform.handled);
    if (platform.input)
        DestroyWindow(platform.input);
    bool started = platform.thread != NULL;
    platform = (platform_state){0};
    return started;
}

static void stop(void)
{
    PostQuitMessage(0);
}

static wchar_t *to_wide(hud_str text)
{
    int len = text.len ? MultiByteToWideChar(CP_UTF8, 0, text.data, (int)text.len, NULL, 0) : 0;
    wchar_t *wide = hud_realloc(NULL, (size_t)len + 1, sizeof *wide);
    if (len)
        MultiByteToWideChar(CP_UTF8, 0, text.data, (int)text.len, wide, len);
    wide[len] = 0;
    return wide;
}

static hal_window *window_open(hud_handle node, hud_str title, double width, double height, bool title_bar,
                               bool transparent)
{
    /* A transparent window is layered, without a frame, but keeps the
       buttons' commands. Windows places only overlapped windows itself, so
       it goes in the middle of the main screen's work area. */
    const DWORD style =
        transparent ? WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX : WS_OVERLAPPEDWINDOW;
    RECT work = {0, 0, 0, 0};
    if (transparent)
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    platform.busy++;
    wchar_t *wide = to_wide(title);
    HWND hwnd = CreateWindowExW(transparent ? WS_EX_LAYERED : 0, class_name, wide, style,
                                transparent ? work.left : CW_USEDEFAULT, transparent ? work.top : CW_USEDEFAULT,
                                CW_USEDEFAULT, CW_USEDEFAULT, NULL, NULL, GetModuleHandleW(NULL), NULL);
    free(wide);
    hal_window *w = NULL;
    if (hwnd) {
        UINT dpi = GetDpiForWindow(hwnd);
        w = hud_realloc(NULL, 1, sizeof *w);
        *w = (hal_window){.hwnd = hwnd,
                          .node = node,
                          .title_bar = title_bar,
                          .transparent = transparent,
                          .scale = (float)dpi / 96,
                          .cursor = LoadCursorW(NULL, (const wchar_t *)IDC_ARROW)};
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)w);
        register_drop(w);

        /* The size asked for is the content, rounded as a snapshot is.
           Without a title bar, the content is the top of the window. The
           frame is worked out again before the window is shown, so the
           title bar it was made with is never seen. */
        RECT r = {0, 0, (LONG)(width * w->scale + 0.5), (LONG)(height * w->scale + 0.5)};
        AdjustWindowRectExForDpi(&r, style, FALSE, 0, dpi);
        if (!title_bar)
            r.top = 0;
        int x = (work.left + work.right - (r.right - r.left)) / 2, y = (work.top + work.bottom - (r.bottom - r.top)) / 2;
        SetWindowPos(hwnd, NULL, x, y, r.right - r.left, r.bottom - r.top,
                     (transparent ? 0 : SWP_NOMOVE) | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        ShowWindow(hwnd, SW_SHOWNORMAL);
        send(w, HAL_RESIZED, 0, false); /* later, as this is inside a call */
    }
    platform.busy--;
    return w;
}

static void window_close(hal_window *w)
{
    platform.busy++;
    DestroyWindow(w->hwnd);
    platform.busy--;
}

static void window_repaint(hal_window *w)
{
    if (!w->transparent) {
        InvalidateRect(w->hwnd, NULL, FALSE);
    } else if (!w->paint) {
        w->paint = true;
        PostMessageW(w->hwnd, WM_HUD_PAINT, 0, 0);
    }
}

static void window_wake(hal_window *w, double seconds)
{
    KillTimer(w->hwnd, WAKE_TIMER);
    w->frame = !(seconds > 0);
    if (w->frame)
        SetEvent(platform.frame_wanted);
    else
        SetTimer(w->hwnd, WAKE_TIMER, seconds < 1e6 ? (UINT)(seconds * 1000 + 0.999) : 1000000000u, NULL);
}

/* Windows' setting "Show animations in Windows". */
static bool reduce_motion(void)
{
    BOOL animate = TRUE;
    return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0) && !animate;
}

/* Shows the pixels of a transparent window, which Windows keeps and blends
   with what is beneath it, premultiplied as they are. Pixels of another size
   are left out, as they would resize the window, and a resize, with a paint
   after it, is on its way. */
static void present_layered(hal_window *w, const BITMAPINFO *info, const uint32_t *pixels, int width, int height)
{
    RECT r;
    if (!GetClientRect(w->hwnd, &r) || r.right != width || r.bottom != height)
        return;
    HDC screen = GetDC(NULL);
    HDC dc = CreateCompatibleDC(screen);
    void *bits = NULL;
    HBITMAP bitmap = dc ? CreateDIBSection(dc, info, DIB_RGB_COLORS, &bits, NULL, 0) : NULL;
    if (bitmap) {
        memcpy(bits, pixels, (size_t)width * (size_t)height * sizeof *pixels);
        HGDIOBJ old = SelectObject(dc, bitmap);
        SIZE size = {width, height};
        POINT origin = {0, 0};
        BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(w->hwnd, screen, NULL, &size, dc, &origin, 0, &blend, ULW_ALPHA);
        SelectObject(dc, old);
        DeleteObject(bitmap);
    }
    if (dc)
        DeleteDC(dc);
    ReleaseDC(NULL, screen);
}

static void window_present(hal_window *w, const uint32_t *pixels, int width, int height)
{
    BITMAPINFO info = {.bmiHeader = {
                           .biSize = sizeof info.bmiHeader,
                           .biWidth = width,
                           .biHeight = -height, /* rows from the top */
                           .biPlanes = 1,
                           .biBitCount = 32,
                           .biCompression = BI_RGB,
                       }};
    if (w->transparent) {
        present_layered(w, &info, pixels, width, height);
        return;
    }
    HDC dc = GetDC(w->hwnd);
    SetDIBitsToDevice(dc, 0, 0, (DWORD)width, (DWORD)height, 0, 0, 0, (UINT)height, pixels, &info,
                      DIB_RGB_COLORS);
    ReleaseDC(w->hwnd, dc);
}

/* As the system's own buttons do, later, through the window's system menu
   commands. */
static void window_control(hal_window *w, hal_control control)
{
    WPARAM command = control == HAL_MINIMIZE ? SC_MINIMIZE : IsZoomed(w->hwnd) ? SC_RESTORE : SC_MAXIMIZE;
    PostMessageW(w->hwnd, WM_SYSCOMMAND, command, 0);
}

/* Shows it at once if the pointer is over the client area, or captured.
   Windows has no cursor of its own for a move or copy, so those are the
   arrow. */
static void window_cursor(hal_window *w, hal_cursor cursor)
{
    static const wchar_t *const shapes[] = {
        [HAL_CURSOR_ARROW] = (const wchar_t *)IDC_ARROW,
        [HAL_CURSOR_RESIZE_X] = (const wchar_t *)IDC_SIZEWE,
        [HAL_CURSOR_RESIZE_Y] = (const wchar_t *)IDC_SIZENS,
        [HAL_CURSOR_MOVE] = (const wchar_t *)IDC_ARROW,
        [HAL_CURSOR_COPY] = (const wchar_t *)IDC_ARROW,
        [HAL_CURSOR_NOT_ALLOWED] = (const wchar_t *)IDC_NO,
    };
    w->cursor = LoadCursorW(NULL, shapes[cursor]);
    w->shape = cursor;
    /* While files are dragged over it, OLE shows its own. */
    if (w->drop && w->drop->files)
        return;
    POINT p;
    if (GetCapture() == w->hwnd ||
        (GetCursorPos(&p) && WindowFromPoint(p) == w->hwnd &&
         SendMessageW(w->hwnd, WM_NCHITTEST, 0, MAKELPARAM(p.x, p.y)) == HTCLIENT))
        SetCursor(w->cursor);
}

const hal_platform win32_platform = {
    .run = run,
    .stop = stop,
    .window_open = window_open,
    .window_close = window_close,
    .window_repaint = window_repaint,
    .window_present = window_present,
    .window_control = window_control,
    .window_cursor = window_cursor,
    .window_wake = window_wake,
    .reduce_motion = reduce_motion,
};
