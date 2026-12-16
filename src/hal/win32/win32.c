#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <io.h>

#include "win32.h"

#include <stdlib.h>

/* Messages of our own. WM_HUD_LATER carries an event that arrived while the
   handler or a table function was running: the event type, and the pointer
   position in pixels as for WM_MOUSEMOVE. */
enum { WM_HUD_INPUT = WM_APP, WM_HUD_INPUT_ENDED, WM_HUD_LATER };

static const wchar_t class_name[] = L"hud";

struct hal_window {
    HWND hwnd;
    hud_handle node;
    bool pressed;      /* the window has the capture for a press */
    int width, height; /* the size last reported, in pixels */
    float scale;
};

/* The one platform of the process: the main thread's, while run runs. */
typedef struct {
    hal_handler handler;
    void *context;
    int busy; /* inside the handler or a table function */
    HWND input; /* message-only window that the reader posts to */
    HANDLE in, thread;
    HANDLE handled; /* set when the main thread is done with the buffer */
    volatile LONG stopping;
    char buffer[4096];
} platform_state;

static platform_state platform;

static void deliver(hal_event event)
{
    if (!platform.handler)
        return;
    platform.busy++;
    platform.handler(platform.context, &event);
    platform.busy--;
}

/* Delivers a window event now, or later if that would be inside a call. For
   pointer events, lparam holds the position in pixels. */
static void send(hal_window *w, hal_event_type type, LPARAM lparam)
{
    if (platform.busy) {
        PostMessageW(w->hwnd, WM_HUD_LATER, (WPARAM)type, lparam);
        return;
    }
    hal_event event = {.type = type, .window = w->node};
    if (type == HAL_RESIZED) {
        RECT r;
        float scale = (float)GetDpiForWindow(w->hwnd) / 96;
        if (IsIconic(w->hwnd) || !GetClientRect(w->hwnd, &r) ||
            (r.right == w->width && r.bottom == w->height && scale == w->scale))
            return;
        w->width = event.width = r.right;
        w->height = event.height = r.bottom;
        w->scale = event.scale = scale;
    }
    /* The middle of the pixel. */
    event.x = ((float)GET_X_LPARAM(lparam) + 0.5f) / w->scale;
    event.y = ((float)GET_Y_LPARAM(lparam) + 0.5f) / w->scale;
    deliver(event);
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
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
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
        send(w, (hal_event_type)wparam, lparam);
        return 0;
    case WM_SIZE:
        send(w, HAL_RESIZED, 0);
        return 0;
    case WM_DPICHANGED: {
        const RECT *r = (const RECT *)lparam;
        SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        send(w, HAL_RESIZED, 0); /* in case only the scale changed */
        return 0;
    }
    case WM_ERASEBKGND:
        return 1; /* the paint covers it, so erasing would only flicker */
    case WM_PAINT:
        ValidateRect(hwnd, NULL);
        send(w, HAL_PAINT, 0);
        return 0;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT track = {sizeof track, TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&track);
        send(w, HAL_POINTER_MOVE, lparam);
        return 0;
    }
    case WM_MOUSELEAVE:
        send(w, HAL_POINTER_LEAVE, 0);
        return 0;
    case WM_LBUTTONDOWN:
        SetCapture(hwnd);
        w->pressed = true;
        send(w, HAL_POINTER_DOWN, lparam);
        return 0;
    case WM_LBUTTONUP:
        send(w, HAL_POINTER_UP, lparam);
        if (w->pressed) {
            w->pressed = false; /* so that releasing it is not a loss */
            ReleaseCapture();
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (w->pressed) {
            w->pressed = false;
            send(w, HAL_CAPTURE_LOST, 0);
        }
        return 0;
    case WM_CLOSE:
        send(w, HAL_CLOSE_REQUESTED, 0); /* the host decides */
        return 0;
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

static bool run(FILE *in, hal_handler handler, void *context)
{
    /* Fails if already set, which is fine. */
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    platform.handler = handler;
    platform.context = context;
    platform.busy = 0;
    platform.stopping = 0;
    platform.in = (HANDLE)_get_osfhandle(_fileno(in));
    platform.input = register_class() ? CreateWindowExW(0, class_name, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL,
                                                        GetModuleHandleW(NULL), NULL)
                                      : NULL;
    platform.handled = CreateEventW(NULL, FALSE, FALSE, NULL);
    platform.thread = platform.input && platform.handled ? CreateThread(NULL, 0, read_input, NULL, 0, NULL) : NULL;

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

static hal_window *window_open(hud_handle node, hud_str title, double width, double height)
{
    const DWORD style = WS_OVERLAPPEDWINDOW;
    platform.busy++;
    wchar_t *wide = to_wide(title);
    HWND hwnd = CreateWindowExW(0, class_name, wide, style, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                                CW_USEDEFAULT, NULL, NULL, GetModuleHandleW(NULL), NULL);
    free(wide);
    hal_window *w = NULL;
    if (hwnd) {
        UINT dpi = GetDpiForWindow(hwnd);
        w = hud_realloc(NULL, 1, sizeof *w);
        *w = (hal_window){.hwnd = hwnd, .node = node, .scale = (float)dpi / 96};
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)w);

        /* The size asked for is the content, rounded as a snapshot is. */
        RECT r = {0, 0, (LONG)(width * w->scale + 0.5), (LONG)(height * w->scale + 0.5)};
        AdjustWindowRectExForDpi(&r, style, FALSE, 0, dpi);
        SetWindowPos(hwnd, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(hwnd, SW_SHOWNORMAL);
        send(w, HAL_RESIZED, 0); /* later, as this is inside a call */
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
    InvalidateRect(w->hwnd, NULL, FALSE);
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
    HDC dc = GetDC(w->hwnd);
    SetDIBitsToDevice(dc, 0, 0, (DWORD)width, (DWORD)height, 0, 0, 0, (UINT)height, pixels, &info,
                      DIB_RGB_COLORS);
    ReleaseDC(w->hwnd, dc);
}

const hal_platform win32_platform = {
    .run = run,
    .stop = stop,
    .window_open = window_open,
    .window_close = window_close,
    .window_repaint = window_repaint,
    .window_present = window_present,
};
