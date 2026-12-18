/* Runs the Windows backend with a real window and real pipe input. Pointer
   input is posted to the window, so the real mouse is never used. */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <dwmapi.h>
#include <fcntl.h>
#include <io.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>

#include "test.h"
#include "win32.h"

#include <string.h>

static const hal_platform *const p = &win32_platform;
static const hud_handle node = {7, 1};

static struct {
    HANDLE write; /* the test's end of the pipe */
    hal_window *window;
    HWND hwnd;
    int width, height;
    float scale;
    int inputs, resizes, paints;
    ULONGLONG written_at;
    double pressed_at;
    int keys, middles;
    bool moved, pressed, released, inactive, reactivated, escaped, close_requested, lost, ended;
} t;

static FILE *pipe_input(HANDLE *write)
{
    HANDLE read;
    CHECK(CreatePipe(&read, write, NULL, 0));
    FILE *in = _fdopen(_open_osfhandle((intptr_t)read, _O_RDONLY | _O_BINARY), "rb");
    CHECK(in);
    return in;
}

static void put(HANDLE write, const char *text)
{
    DWORD len = (DWORD)strlen(text), written;
    CHECK(WriteFile(write, text, len, &written, NULL) && written == len);
}

static double seconds(void)
{
    LARGE_INTEGER count, frequency;
    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&frequency);
    return (double)count.QuadPart / (double)frequency.QuadPart;
}

static bool same(float a, float b)
{
    return a - b < 0.0001f && b - a < 0.0001f;
}

/* The color of a pixel of the window's content, read back from its surface. */
static COLORREF shown(HWND hwnd, int x, int y)
{
    GdiFlush();
    HDC dc = GetDC(hwnd);
    COLORREF color = GetPixel(dc, x, y);
    ReleaseDC(hwnd, dc);
    return color;
}

static void present(void)
{
    size_t count = (size_t)t.width * (size_t)t.height;
    uint32_t *pixels = hud_realloc(NULL, count, sizeof *pixels);
    for (size_t i = 0; i < count; i++)
        pixels[i] = 0xFF336699;
    p->window_present(t.window, pixels, t.width, t.height);
    free(pixels);
}

static void on_input(const hal_event *e)
{
    t.inputs++;
    if (t.inputs == 1) {
        /* Three bytes, though the reader asks for more. */
        CHECK(e->bytes.len == 3 && memcmp(e->bytes.data, "abc", 3) == 0);
        t.window = p->window_open(node, HUD_STR("hud test_win32 \xC3\xA9"), 300, 200, true, false);
        CHECK(t.window);
        t.hwnd = FindWindowW(L"hud", L"hud test_win32 é");
        CHECK(t.hwnd && IsWindowVisible(t.hwnd));
        CHECK(t.resizes == 0); /* not inside the call */
        return;
    }
    /* Written while the reader was waiting, and handed over at once. */
    CHECK(t.inputs == 2 && e->bytes.len == 3 && memcmp(e->bytes.data, "def", 3) == 0);
    CHECK(GetTickCount64() - t.written_at < 1000);
    /* A press, and then the capture is taken away. */
    PostMessageW(t.hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(1, 1));
}

static void on_resized(const hal_event *e)
{
    t.resizes++;
    t.width = e->width;
    t.height = e->height;
    t.scale = e->scale;
    CHECK(e->scale >= 1 && e->scale <= 4);
    if (t.resizes == 1) {
        /* Before any paint, at the size asked for. */
        CHECK(t.paints == 0);
        CHECK(e->width == (int)(300 * e->scale + 0.5f) && e->height == (int)(200 * e->scale + 0.5f));
        RECT r = {0, 0, 400, 240};
        CHECK(AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(t.hwnd)));
        SetWindowPos(t.hwnd, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        CHECK(t.resizes == 1);
        return;
    }
    CHECK(t.resizes == 2 && e->width == 400 && e->height == 240);
}

static void on_paint(void)
{
    CHECK(t.resizes >= 1);
    t.paints++;
    present();
    CHECK(shown(t.hwnd, 5, 5) == RGB(0x33, 0x66, 0x99));
    if (t.paints > 1)
        return;
    /* The cursor asked for is shown over the client area only, and it is
       put back at once. */
    p->window_cursor(t.window, HAL_CURSOR_RESIZE_X);
    CHECK(SendMessageW(t.hwnd, WM_SETCURSOR, (WPARAM)t.hwnd, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE)) == TRUE);
    CHECK(GetCursor() == LoadCursorW(NULL, (const wchar_t *)IDC_SIZEWE));
    p->window_cursor(t.window, HAL_CURSOR_RESIZE_Y);
    CHECK(SendMessageW(t.hwnd, WM_SETCURSOR, (WPARAM)t.hwnd, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE)) == TRUE);
    CHECK(GetCursor() == LoadCursorW(NULL, (const wchar_t *)IDC_SIZENS));
    p->window_cursor(t.window, HAL_CURSOR_NOT_ALLOWED);
    CHECK(SendMessageW(t.hwnd, WM_SETCURSOR, (WPARAM)t.hwnd, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE)) == TRUE);
    CHECK(GetCursor() == LoadCursorW(NULL, (const wchar_t *)IDC_NO));
    /* Windows has no cursors of its own for a move or a copy. */
    p->window_cursor(t.window, HAL_CURSOR_COPY);
    CHECK(SendMessageW(t.hwnd, WM_SETCURSOR, (WPARAM)t.hwnd, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE)) == TRUE);
    CHECK(GetCursor() == LoadCursorW(NULL, (const wchar_t *)IDC_ARROW));
    p->window_cursor(t.window, HAL_CURSOR_MOVE);
    CHECK(SendMessageW(t.hwnd, WM_SETCURSOR, (WPARAM)t.hwnd, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE)) == TRUE);
    CHECK(GetCursor() == LoadCursorW(NULL, (const wchar_t *)IDC_ARROW));
    p->window_cursor(t.window, HAL_CURSOR_ARROW);
    CHECK(SendMessageW(t.hwnd, WM_SETCURSOR, (WPARAM)t.hwnd, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE)) == TRUE);
    CHECK(GetCursor() == LoadCursorW(NULL, (const wchar_t *)IDC_ARROW));
    /* The pointer, once the window is drawn, pressed with Ctrl held, then
       a key that is not reported, and Tab, which on_key follows with the
       other keys. */
    PostMessageW(t.hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(10, 20));
    PostMessageW(t.hwnd, WM_LBUTTONDOWN, MK_LBUTTON | MK_CONTROL, MAKELPARAM(10, 20));
    PostMessageW(t.hwnd, WM_LBUTTONUP, 0, MAKELPARAM(30, 40));
    PostMessageW(t.hwnd, WM_KEYDOWN, 'A', 0);
    PostMessageW(t.hwnd, WM_KEYDOWN, VK_TAB, 0);
}

/* Holds Shift down, or lets it go, in this thread's own key state, which
   is all GetKeyState reads: the real keyboard is not touched. */
static void hold_shift(bool down)
{
    BYTE keys[256];
    CHECK(GetKeyboardState(keys));
    keys[VK_SHIFT] = down ? 0x80 : 0;
    CHECK(SetKeyboardState(keys));
}

/* Tab, then Tab with Shift, Return, Space, the arrows, Home and End, and a
   middle press, then the window stops and starts being the one keys go to,
   and Escape and a close. */
static void on_key(const hal_event *e)
{
    static const hal_key expected[] = {HAL_KEY_TAB,  HAL_KEY_TAB,   HAL_KEY_ENTER, HAL_KEY_SPACE, HAL_KEY_LEFT,
                                       HAL_KEY_RIGHT, HAL_KEY_UP, HAL_KEY_DOWN,  HAL_KEY_HOME,  HAL_KEY_END};
    CHECK(t.released && t.keys < 10 && e->key == expected[t.keys] && e->shift == (t.keys == 1));
    t.keys++;
    if (t.keys == 1) {
        hold_shift(true);
        PostMessageW(t.hwnd, WM_KEYDOWN, VK_TAB, 0);
    } else if (t.keys == 2) {
        hold_shift(false);
        PostMessageW(t.hwnd, WM_KEYDOWN, VK_RETURN, 0);
        PostMessageW(t.hwnd, WM_KEYDOWN, VK_SPACE, 0);
        static const WPARAM more[] = {VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_HOME, VK_END};
        for (size_t i = 0; i < sizeof more / sizeof *more; i++)
            PostMessageW(t.hwnd, WM_KEYDOWN, more[i], 0);
        /* A release without a press is nothing, and one after a press over
           the window is a middle press. */
        PostMessageW(t.hwnd, WM_MBUTTONUP, 0, MAKELPARAM(40, 50));
        PostMessageW(t.hwnd, WM_MBUTTONDOWN, MK_MBUTTON, MAKELPARAM(40, 50));
        PostMessageW(t.hwnd, WM_MBUTTONUP, 0, MAKELPARAM(42, 52));
        PostMessageW(t.hwnd, WM_KILLFOCUS, 0, 0);
        PostMessageW(t.hwnd, WM_SETFOCUS, 0, 0);
        PostMessageW(t.hwnd, WM_KEYDOWN, VK_ESCAPE, 0);
        PostMessageW(t.hwnd, WM_CLOSE, 0, 0);
    }
}

static void handler(void *context, const hal_event *e)
{
    CHECK(context == &t);
    CHECK(e->type == HAL_INPUT || e->type == HAL_INPUT_ENDED ? hud_handle_equal(e->window, HUD_NO_HANDLE)
                                                             : hud_handle_equal(e->window, node));
    switch (e->type) {
    case HAL_INPUT:
        on_input(e);
        break;
    case HAL_RESIZED:
        on_resized(e);
        break;
    case HAL_PAINT:
        on_paint();
        break;
    case HAL_POINTER_MOVE:
        /* The real pointer may cross the window too. */
        if (same(e->x, 10.5f / t.scale) && same(e->y, 20.5f / t.scale)) {
            CHECK(!e->copy);
            t.moved = true;
        }
        break;
    case HAL_POINTER_LEAVE:
        break; /* the real pointer is elsewhere */
    case HAL_POINTER_DOWN:
        if (!t.pressed) {
            CHECK(t.moved && same(e->x, 10.5f / t.scale) && same(e->y, 20.5f / t.scale) && e->copy);
            CHECK(GetCapture() == t.hwnd);
            /* Seconds of the steady clock, a moment ago. */
            CHECK(e->time > 0 && e->time <= seconds() && seconds() - e->time < 1);
            t.pressed_at = e->time;
            t.pressed = true;
        } else {
            CHECK(t.close_requested && GetCapture() == t.hwnd);
            ReleaseCapture();
            CHECK(!t.lost); /* later, not inside the handler */
        }
        break;
    case HAL_POINTER_UP:
        CHECK(t.pressed && same(e->x, 30.5f / t.scale) && same(e->y, 40.5f / t.scale) && !e->copy);
        CHECK(e->time >= t.pressed_at && e->time - t.pressed_at < 1);
        t.released = true;
        break;
    case HAL_KEY:
        on_key(e);
        break;
    case HAL_POINTER_MIDDLE:
        CHECK(t.keys == 10 && same(e->x, 42.5f / t.scale) && same(e->y, 52.5f / t.scale));
        t.middles++;
        break;
    case HAL_ACTIVE:
        /* The system's own come too, as the window opens. */
        if (t.keys == 10 && t.middles == 1 && !e->active)
            t.inactive = true;
        else if (t.inactive && e->active)
            t.reactivated = true;
        break;
    case HAL_ESCAPE:
        CHECK(t.keys == 10 && t.middles == 1 && t.reactivated && !t.escaped);
        t.escaped = true;
        break;
    case HAL_CLOSE_REQUESTED:
        CHECK(t.escaped && GetCapture() != t.hwnd);
        CHECK(IsWindow(t.hwnd)); /* left to the host */
        t.close_requested = true;
        put(t.write, "def");
        t.written_at = GetTickCount64();
        break;
    case HAL_CAPTURE_LOST:
        CHECK(t.inputs == 2);
        t.lost = true;
        CloseHandle(t.write); /* the end of the input */
        break;
    case HAL_INPUT_ENDED:
        CHECK(!e->failed && t.lost);
        t.ended = true;
        p->stop();
        break;
    default:
        CHECK(false);
    }
}

static void test_window(void)
{
    FILE *in = pipe_input(&t.write);
    put(t.write, "abc");
    CHECK(p->run(in, handler, NULL, &t));
    CHECK(t.ended && t.close_requested && t.paints >= 1);

    /* The window outlives run: closing it is up to the caller. */
    CHECK(IsWindow(t.hwnd));
    p->window_close(t.window);
    CHECK(!IsWindow(t.hwnd));
    fclose(in);
}

static void stop_on_input(void *context, const hal_event *e)
{
    hal_window **window = context;
    /* Events already on their way may still arrive after stop. */
    if (*window)
        return;
    CHECK(e->type == HAL_INPUT);
    *window = p->window_open(node, HUD_STR("hud test_win32"), 300, 200, true, false);
    p->stop();
}

static void test_stop_while_reading(void)
{
    /* The pipe stays open, so the reader is blocked when run stops. */
    HANDLE write;
    FILE *in = pipe_input(&write);
    put(write, "x");
    hal_window *window = NULL;
    ULONGLONG start = GetTickCount64();
    CHECK(p->run(in, stop_on_input, NULL, &window));
    CHECK(window && GetTickCount64() - start < 2000);
    p->window_close(window);
    CloseHandle(write);
    fclose(in);
}

static void expect_failure(void *context, const hal_event *e)
{
    CHECK(e->type == HAL_INPUT_ENDED && e->failed);
    *(bool *)context = true;
    p->stop();
}

static void test_read_fails(void)
{
    /* The write end of a pipe cannot be read. */
    HANDLE read, write;
    CHECK(CreatePipe(&read, &write, NULL, 0));
    FILE *in = _fdopen(_open_osfhandle((intptr_t)write, _O_RDONLY | _O_BINARY), "rb");
    CHECK(in);
    bool failed = false;
    CHECK(p->run(in, expect_failure, NULL, &failed));
    CHECK(failed);
    fclose(in);
    CloseHandle(read);
}

/* A window without a title bar: its size, what Windows takes each part of it
   to be, the pointer over its maximize button, and its buttons' commands. */
static struct {
    HANDLE write;
    hal_window *window;
    HWND hwnd;
    float scale;
    int resizes, hits;
    RECT normal; /* the window, before it was maximized */
    bool moved, pressed, released, restored, ended;
} u;

/* The content, in logical units: a header 30 tall that moves the window, with
   a maximize button from 200 to 250. */
static hal_part hit(void *context, hud_handle window, float x, float y)
{
    CHECK(context == &u && hud_handle_equal(window, node));
    u.hits++;
    if (y >= 30)
        return HAL_PART_CONTENT;
    return x >= 200 && x < 250 ? HAL_PART_MAXIMIZE : x < 200 ? HAL_PART_DRAG : HAL_PART_CONTENT;
}

/* What Windows takes the point to be, given in pixels from the content's top left. */
static LRESULT hit_at(int x, int y)
{
    POINT at = {x, y};
    ClientToScreen(u.hwnd, &at);
    return SendMessageW(u.hwnd, WM_NCHITTEST, 0, MAKELPARAM(at.x, at.y));
}

static LPARAM screen_at(int x, int y)
{
    POINT at = {x, y};
    ClientToScreen(u.hwnd, &at);
    return MAKELPARAM(at.x, at.y);
}

static int px(float logical)
{
    return (int)(logical * u.scale);
}

/* Each runs from a timer, outside the handler, as Windows asks at any time. */
static void CALLBACK check_normal(HWND hwnd, UINT message, UINT_PTR id, DWORD time)
{
    (void)hwnd, (void)message, (void)time;
    KillTimer(NULL, id);
    RECT r;
    CHECK(GetClientRect(u.hwnd, &r) && r.right == px(300) && r.bottom == px(200));
    int band = GetSystemMetricsForDpi(SM_CYFRAME, GetDpiForWindow(u.hwnd)) +
               GetSystemMetricsForDpi(SM_CXPADDEDBORDER, GetDpiForWindow(u.hwnd));
    int hits = u.hits;
    /* The content's answers. */
    CHECK(hit_at(px(50), px(20)) == HTCAPTION);
    CHECK(hit_at(px(225), px(20)) == HTMAXBUTTON);
    CHECK(hit_at(px(270), px(20)) == HTCLIENT);
    CHECK(hit_at(px(100), px(100)) == HTCLIENT);
    CHECK(u.hits == hits + 4);
    /* The band along the top resizes, and so do the frame's sides and bottom,
       outside the content, without asking. */
    CHECK(hit_at(px(100), band - 1) == HTTOP && hit_at(1, 1) == HTTOPLEFT && hit_at(r.right - 2, 1) == HTTOPRIGHT);
    CHECK(hit_at(-2, px(100)) == HTLEFT && hit_at(r.right + 1, px(100)) == HTRIGHT);
    CHECK(hit_at(px(100), r.bottom + 1) == HTBOTTOM && hit_at(-2, r.bottom + 1) == HTBOTTOMLEFT &&
          hit_at(r.right + 1, r.bottom + 1) == HTBOTTOMRIGHT);
    CHECK(u.hits == hits + 4);

    /* Pressing the maximize button, which Windows takes to be outside the
       content, is pointer input like any other. */
    GetWindowRect(u.hwnd, &u.normal);
    PostMessageW(u.hwnd, WM_NCMOUSEMOVE, HTMAXBUTTON, screen_at(px(225), px(20)));
    PostMessageW(u.hwnd, WM_NCLBUTTONDOWN, HTMAXBUTTON, screen_at(px(225), px(20)));
    PostMessageW(u.hwnd, WM_LBUTTONUP, 0, MAKELPARAM(px(226), px(21)));
}

static void CALLBACK check_maximized(HWND hwnd, UINT message, UINT_PTR id, DWORD time)
{
    (void)hwnd, (void)message, (void)time;
    KillTimer(NULL, id);
    /* The content fills the work area, and its top moves the window. */
    MONITORINFO monitor = {.cbSize = sizeof monitor};
    CHECK(GetMonitorInfoW(MonitorFromWindow(u.hwnd, MONITOR_DEFAULTTONEAREST), &monitor));
    RECT r;
    POINT origin = {0, 0};
    CHECK(GetClientRect(u.hwnd, &r) && ClientToScreen(u.hwnd, &origin));
    RECT work = monitor.rcWork;
    APPBARDATA bar = {.cbSize = sizeof bar};
    if (!(SHAppBarMessage(ABM_GETSTATE, &bar) & ABS_AUTOHIDE))
        CHECK(origin.x == work.left && origin.y == work.top && r.right == work.right - work.left &&
              r.bottom == work.bottom - work.top);
    CHECK(hit_at(px(50), 1) == HTCAPTION);
    p->window_control(u.window, HAL_TOGGLE_MAXIMIZE);
}

static void CALLBACK check_minimized(HWND hwnd, UINT message, UINT_PTR id, DWORD time)
{
    (void)hwnd, (void)message, (void)time;
    KillTimer(NULL, id);
    CHECK(IsIconic(u.hwnd));
    CloseHandle(u.write); /* the end of the input */
}

static void bar_handler(void *context, const hal_event *e)
{
    CHECK(context == &u);
    switch (e->type) {
    case HAL_INPUT:
        u.window = p->window_open(node, HUD_STR("hud test_win32 bar"), 300, 200, false, false);
        CHECK(u.window);
        u.hwnd = FindWindowW(L"hud", L"hud test_win32 bar");
        CHECK(u.hwnd && IsWindowVisible(u.hwnd));
        break;
    case HAL_RESIZED:
        u.resizes++;
        u.scale = e->scale;
        if (u.resizes == 1) {
            /* The size asked for, and inside the handler hit is not asked. */
            CHECK(!e->maximized && e->width == (int)(300 * e->scale + 0.5f) && e->height == (int)(200 * e->scale + 0.5f));
            CHECK(hit_at(px(50), px(20)) == HTCLIENT && u.hits == 0);
            SetTimer(NULL, 0, 10, check_normal);
        } else if (e->maximized) {
            CHECK(u.released && !u.restored);
            SetTimer(NULL, 0, 10, check_maximized);
        } else if (!u.restored) {
            /* Back to where it was. */
            RECT r;
            CHECK(GetWindowRect(u.hwnd, &r) && EqualRect(&r, &u.normal));
            CHECK(e->width == (int)(300 * e->scale + 0.5f) && e->height == (int)(200 * e->scale + 0.5f));
            u.restored = true;
            p->window_control(u.window, HAL_MINIMIZE);
            SetTimer(NULL, 0, 500, check_minimized);
        }
        break;
    case HAL_POINTER_MOVE:
        /* The real pointer may cross the window too. */
        if (same(e->x, ((float)px(225) + 0.5f) / u.scale) && same(e->y, ((float)px(20) + 0.5f) / u.scale))
            u.moved = true;
        break;
    case HAL_POINTER_DOWN:
        CHECK(u.moved && GetCapture() == u.hwnd);
        u.pressed = true;
        break;
    case HAL_POINTER_UP:
        CHECK(u.pressed);
        u.released = true;
        p->window_control(u.window, HAL_TOGGLE_MAXIMIZE);
        break;
    case HAL_INPUT_ENDED:
        u.ended = true;
        p->stop();
        break;
    default:
        break;
    }
}

static void test_no_title_bar(void)
{
    FILE *in = pipe_input(&u.write);
    put(u.write, "x");
    CHECK(p->run(in, bar_handler, hit, &u));
    CHECK(u.ended && u.restored && u.hits >= 4);
    p->window_close(u.window);
    fclose(in);
}

/* Wakes: a later one replaces an earlier one, 0 is the display's next
   frame, and nothing comes once none is asked for. */
static struct {
    hal_window *window;
    int step;
    double asked_at;
} wake;

static void CALLBACK end_wake(HWND hwnd, UINT message, UINT_PTR id, DWORD time)
{
    (void)hwnd, (void)message, (void)time;
    KillTimer(NULL, id); /* or it would stop the tests after this one */
    p->stop();
}

static void wake_handler(void *context, const hal_event *e)
{
    (void)context;
    if (e->type == HAL_INPUT && !wake.window)
        wake.window = p->window_open(node, HUD_STR("hud test_win32"), 300, 200, true, false);
    if (e->type != HAL_PAINT)
        return;
    double now = seconds();
    CHECK(e->time <= now && now - e->time < 0.05);
    switch (wake.step) {
    case 0: /* the first paint */
        p->window_wake(wake.window, 5);
        p->window_wake(wake.window, 0.1);
        break;
    case 1:
        CHECK(now - wake.asked_at >= 0.09 && now - wake.asked_at < 1);
        p->window_wake(wake.window, 0);
        break;
    default:
        CHECK(now - wake.asked_at < 0.2);
        if (wake.step < 10) {
            p->window_wake(wake.window, 0);
            break;
        }
        /* No more: a timer ends the test after a while without paints. */
        SetTimer(NULL, 0, 300, end_wake);
        wake.step = -100;
        break;
    }
    wake.step++;
    wake.asked_at = now;
}

static void test_wake(void)
{
    HANDLE write;
    FILE *in = pipe_input(&write);
    put(write, "x");
    CHECK(p->run(in, wake_handler, NULL, NULL));
    CHECK(wake.window && wake.step == -99);
    p->window_close(wake.window);
    CloseHandle(write);
    fclose(in);

    BOOL animate = TRUE;
    CHECK(SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0));
    CHECK(p->reduce_motion() == !animate);
}

/* The system's theme: what dark answers, a change of it, which only the
   backend's own hidden window is told of, and a window's title bar. Nothing
   of the system's is changed. */
static struct {
    hal_window *window;
    int changes;
} th;

/* The backend's hidden window, of this thread: of its class, without a title. */
static BOOL CALLBACK find_hidden(HWND hwnd, LPARAM found)
{
    wchar_t name[8];
    if (GetClassNameW(hwnd, name, 8) && wcscmp(name, L"hud") == 0 && GetWindowTextLengthW(hwnd) == 0 &&
        !IsWindowVisible(hwnd))
        *(HWND *)found = hwnd;
    return TRUE;
}

static void theme_handler(void *context, const hal_event *e)
{
    (void)context;
    if (e->type == HAL_INPUT && !th.window) {
        th.window = p->window_open(node, HUD_STR("hud test_win32"), 300, 200, true, false);
        HWND hidden = NULL;
        EnumThreadWindows(GetCurrentThreadId(), find_hidden, (LPARAM)&hidden);
        CHECK(hidden);
        /* Another setting changes nothing, and a change of colours is
           delivered later, as this is inside the handler. */
        SendMessageW(hidden, WM_SETTINGCHANGE, 0, (LPARAM)L"intl");
        SendMessageW(hidden, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet");
        CHECK(th.changes == 0);
    } else if (e->type == HAL_THEME_CHANGED) {
        CHECK(hud_handle_equal(e->window, HUD_NO_HANDLE));
        th.changes++;
        p->stop();
    }
}

static void test_theme(void)
{
    HANDLE write;
    FILE *in = pipe_input(&write);
    put(write, "x");
    CHECK(p->run(in, theme_handler, NULL, NULL));
    CHECK(th.window && th.changes == 1);

    DWORD light = 1, size = sizeof light;
    LSTATUS status = RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                                  L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &light, &size);
    CHECK(p->dark() == (status == ERROR_SUCCESS && light == 0));

    /* The title bar, dark and light, whatever the system's. */
    HWND hwnd = FindWindowW(L"hud", L"hud test_win32");
    for (int dark = 1; dark >= 0; dark--) {
        p->window_dark(th.window, dark, false);
        BOOL value = !dark;
        CHECK(SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &value, sizeof value)));
        CHECK(value == dark);
    }
    p->window_close(th.window);
    CloseHandle(write);
    fclose(in);
}

/* Files dragged in from another program. The test calls the window's drop
   target as OLE would, from a timer outside the handler, with a data object
   of its own, so no real drag takes place. */
typedef struct {
    IDataObject object;
    const wchar_t *files; /* each ended by a NUL, and the list by another; NULL for text only */
    size_t size;          /* of files, in bytes */
    DWORD process;        /* if not 0, it is marked as a hud process's drag */
} data;

static HRESULT STDMETHODCALLTYPE data_query(IDataObject *object, REFIID id, void **out)
{
    if (!IsEqualIID(id, &IID_IUnknown) && !IsEqualIID(id, &IID_IDataObject)) {
        *out = NULL;
        return E_NOINTERFACE;
    }
    *out = object;
    return S_OK;
}

/* It lives on the test's stack. */
static ULONG STDMETHODCALLTYPE data_add_ref(IDataObject *object)
{
    (void)object;
    return 2;
}

static ULONG STDMETHODCALLTYPE data_release(IDataObject *object)
{
    (void)object;
    return 1;
}

/* The format of hud's mark. */
static CLIPFORMAT hud_format(void)
{
    return (CLIPFORMAT)RegisterClipboardFormatW(L"hud drag");
}

static bool offers(const data *d, const FORMATETC *format)
{
    return (format->tymed & TYMED_HGLOBAL) &&
           ((d->files && format->cfFormat == CF_HDROP) || (d->process && format->cfFormat == hud_format()));
}

/* A new DROPFILES, or mark, each time, as the caller releases it. */
static HRESULT STDMETHODCALLTYPE data_get(IDataObject *object, FORMATETC *format, STGMEDIUM *medium)
{
    const data *d = (const data *)object;
    if (!offers(d, format))
        return DV_E_FORMATETC;
    if (format->cfFormat == hud_format()) {
        HGLOBAL mark = GlobalAlloc(GHND, sizeof d->process);
        CHECK(mark);
        memcpy(GlobalLock(mark), &d->process, sizeof d->process);
        GlobalUnlock(mark);
        *medium = (STGMEDIUM){.tymed = TYMED_HGLOBAL, .hGlobal = mark};
        return S_OK;
    }
    HGLOBAL global = GlobalAlloc(GHND, sizeof(DROPFILES) + d->size);
    CHECK(global);
    DROPFILES *drop = GlobalLock(global);
    drop->pFiles = sizeof(DROPFILES);
    drop->fWide = TRUE;
    memcpy(drop + 1, d->files, d->size);
    GlobalUnlock(global);
    *medium = (STGMEDIUM){.tymed = TYMED_HGLOBAL, .hGlobal = global};
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE data_get_here(IDataObject *object, FORMATETC *format, STGMEDIUM *medium)
{
    (void)object, (void)format, (void)medium;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE data_query_get(IDataObject *object, FORMATETC *format)
{
    return offers((const data *)object, format) ? S_OK : DV_E_FORMATETC;
}

static HRESULT STDMETHODCALLTYPE data_canonical(IDataObject *object, FORMATETC *in, FORMATETC *out)
{
    (void)object, (void)in;
    out->ptd = NULL;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE data_set(IDataObject *object, FORMATETC *format, STGMEDIUM *medium, BOOL release)
{
    (void)object, (void)format, (void)medium, (void)release;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE data_enum(IDataObject *object, DWORD direction, IEnumFORMATETC **out)
{
    (void)object, (void)direction;
    *out = NULL;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE data_advise(IDataObject *object, FORMATETC *format, DWORD flags, IAdviseSink *sink,
                                             DWORD *connection)
{
    (void)object, (void)format, (void)flags, (void)sink, (void)connection;
    return OLE_E_ADVISENOTSUPPORTED;
}

static HRESULT STDMETHODCALLTYPE data_unadvise(IDataObject *object, DWORD connection)
{
    (void)object, (void)connection;
    return OLE_E_ADVISENOTSUPPORTED;
}

static HRESULT STDMETHODCALLTYPE data_enum_advise(IDataObject *object, IEnumSTATDATA **out)
{
    (void)object;
    *out = NULL;
    return OLE_E_ADVISENOTSUPPORTED;
}

static IDataObjectVtbl data_methods = {data_query,     data_add_ref,   data_release, data_get,
                                       data_get_here,  data_query_get, data_canonical, data_set,
                                       data_enum,      data_advise,    data_unadvise, data_enum_advise};

static struct {
    HANDLE write;
    hal_window *window;
    HWND hwnd;
    float scale;
    hal_cursor answer; /* what the handler asks for while files move */
    bool close_on_move;
    int moves, leaves, drops;
    float x, y;
    char paths[2048]; /* the last drop's, each followed by | */
    bool ended;
} f;

static data files_with(const wchar_t *files, size_t size)
{
    return (data){.object = {.lpVtbl = &data_methods}, .files = files, .size = size};
}

#define FILE_LIST(literal) files_with(literal, sizeof literal)

/* The screen point of the content's pixel. */
static POINTL screen_point(int x, int y)
{
    POINT at = {x, y};
    ClientToScreen(f.hwnd, &at);
    return (POINTL){at.x, at.y};
}

static DWORD enter_object(IDropTarget *target, IDataObject *object, DWORD allowed, DWORD keys, POINTL at)
{
    DWORD effect = allowed;
    CHECK(IDropTarget_DragEnter(target, object, keys, at, &effect) == S_OK);
    return effect;
}

static DWORD over_at(IDropTarget *target, DWORD keys, POINTL at)
{
    DWORD effect = DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK;
    CHECK(IDropTarget_DragOver(target, keys, at, &effect) == S_OK);
    return effect;
}

static DWORD drop_object(IDropTarget *target, IDataObject *object, DWORD keys, POINTL at)
{
    DWORD effect = DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK;
    CHECK(IDropTarget_Drop(target, object, keys, at, &effect) == S_OK);
    return effect;
}

static DWORD enter(IDropTarget *target, data *d, DWORD allowed, int x, int y)
{
    return enter_object(target, &d->object, allowed, MK_LBUTTON, screen_point(x, y));
}

static DWORD over(IDropTarget *target, int x, int y)
{
    return over_at(target, MK_LBUTTON, screen_point(x, y));
}

static DWORD drop(IDropTarget *target, data *d, int x, int y)
{
    return drop_object(target, &d->object, 0, screen_point(x, y));
}

static void CALLBACK check_files(HWND hwnd, UINT message, UINT_PTR id, DWORD time)
{
    (void)hwnd, (void)message, (void)time;
    KillTimer(NULL, id);
    const DWORD any = DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK;
    /* OLE keeps the window's target where it finds it in this process. */
    IDropTarget *target = GetPropW(f.hwnd, L"OleDropTargetInterface");
    CHECK(target);

    /* Text without files is refused, and the handler hears nothing of it. */
    data text = files_with(NULL, 0);
    CHECK(enter(target, &text, any, 10, 20) == DROPEFFECT_NONE);
    CHECK(over(target, 10, 20) == DROPEFFECT_NONE);
    CHECK(drop(target, &text, 10, 20) == DROPEFFECT_NONE);
    CHECK(IDropTarget_DragLeave(target) == S_OK);
    CHECK(f.moves == 0 && f.leaves == 0 && f.drops == 0);

    /* Files the source would only move are refused too. */
    data one = FILE_LIST(L"C:\\a.txt\0");
    CHECK(enter(target, &one, DROPEFFECT_MOVE, 10, 20) == DROPEFFECT_NONE);
    CHECK(over(target, 10, 20) == DROPEFFECT_NONE);
    CHECK(IDropTarget_DragLeave(target) == S_OK);
    CHECK(f.moves == 0 && f.leaves == 0);

    /* The cursor the handler asks for is the answer, and it is always a
       copy. Leaving is told. */
    f.answer = HAL_CURSOR_NOT_ALLOWED;
    CHECK(enter(target, &one, any, 10, 20) == DROPEFFECT_NONE);
    CHECK(f.moves == 1 && same(f.x, 10.5f / f.scale) && same(f.y, 20.5f / f.scale));
    f.answer = HAL_CURSOR_COPY;
    CHECK(over(target, 30, 40) == DROPEFFECT_COPY);
    CHECK(f.moves == 2 && same(f.x, 30.5f / f.scale) && same(f.y, 40.5f / f.scale));
    f.answer = HAL_CURSOR_MOVE;
    CHECK(over(target, 30, 40) == DROPEFFECT_COPY);
    CHECK(IDropTarget_DragLeave(target) == S_OK);
    CHECK(f.moves == 3 && f.leaves == 1);

    /* Several files and a folder, with spaces, accents, percent signs and a
       path longer than MAX_PATH. One that is not UTF-16 is left out. */
    static wchar_t list[1024];
    static char want[1024];
    wchar_t *at = list;
    char *want_at = want;
    static const wchar_t *const names[] = {L"C:\\My Files\\caf\u00e9 100%.txt", L"D:\\folder", L"C:\\bad\xD800x"};
    static const char *const wanted[] = {"C:\\My Files\\caf\xC3\xA9 100%.txt|", "D:\\folder|", ""};
    for (size_t i = 0; i < 3; i++) {
        size_t len = wcslen(names[i]) + 1;
        memcpy(at, names[i], len * sizeof *at);
        at += len;
        want_at += snprintf(want_at, sizeof want - (size_t)(want_at - want), "%s", wanted[i]);
    }
    /* \\?\ and 300 more characters. */
    memcpy(at, L"\\\\?\\C:\\", 7 * sizeof *at);
    memcpy(want_at, "\\\\?\\C:\\", 7);
    at += 7;
    want_at += 7;
    for (int i = 0; i < 300; i++) {
        *at++ = i % 50 == 49 ? L'\\' : L'x';
        *want_at++ = i % 50 == 49 ? '\\' : 'x';
    }
    *at++ = 0;
    *at++ = 0;
    *want_at++ = '|';
    data many = files_with(list, (size_t)(at - list) * sizeof *list);
    CHECK(enter(target, &many, any, 10, 20) == DROPEFFECT_COPY);
    CHECK(drop(target, &many, 50, 60) == DROPEFFECT_COPY);
    CHECK(f.moves == 4 && f.drops == 1 && f.leaves == 1 && same(f.x, 50.5f / f.scale) && same(f.y, 60.5f / f.scale));
    CHECK(strcmp(f.paths, want) == 0);

    /* Dropped where the handler said no: it hears of it, but OLE is told no. */
    f.answer = HAL_CURSOR_NOT_ALLOWED;
    CHECK(enter(target, &one, any, 10, 20) == DROPEFFECT_NONE);
    CHECK(drop(target, &one, 10, 20) == DROPEFFECT_NONE);
    CHECK(f.drops == 2 && strcmp(f.paths, "C:\\a.txt|") == 0);

    /* With no path left, it is a leave. */
    f.answer = HAL_CURSOR_COPY;
    data bad = FILE_LIST(L"C:\\\xDC00\0");
    CHECK(enter(target, &bad, any, 10, 20) == DROPEFFECT_COPY);
    CHECK(drop(target, &bad, 10, 20) == DROPEFFECT_NONE);
    CHECK(f.drops == 2 && f.leaves == 2);

    /* The handler closing the window, and OLE calling on after it closed. */
    IDropTarget_AddRef(target);
    f.close_on_move = true;
    CHECK(enter(target, &one, any, 10, 20) == DROPEFFECT_NONE);
    CHECK(!IsWindow(f.hwnd));
    CHECK(over(target, 10, 20) == DROPEFFECT_NONE);
    CHECK(drop(target, &one, 10, 20) == DROPEFFECT_NONE);
    CHECK(IDropTarget_DragLeave(target) == S_OK);
    CHECK(f.moves == 7 && f.drops == 2 && f.leaves == 2);
    IDropTarget_Release(target);
    CloseHandle(f.write); /* the end of the input */
}

static void files_handler(void *context, const hal_event *e)
{
    CHECK(context == &f);
    switch (e->type) {
    case HAL_INPUT:
        f.window = p->window_open(node, HUD_STR("hud test_win32 files"), 300, 200, true, false);
        CHECK(f.window);
        f.hwnd = FindWindowW(L"hud", L"hud test_win32 files");
        CHECK(f.hwnd);
        break;
    case HAL_RESIZED:
        if (f.scale == 0)
            SetTimer(NULL, 0, 10, check_files);
        f.scale = e->scale;
        break;
    case HAL_DRAG_MOVE:
        f.moves++;
        f.x = e->x;
        f.y = e->y;
        p->window_cursor(f.window, f.answer);
        if (f.close_on_move)
            p->window_close(f.window);
        break;
    case HAL_DRAG_LEAVE:
        f.leaves++;
        p->window_cursor(f.window, HAL_CURSOR_ARROW);
        break;
    case HAL_DRAG_DROP: {
        f.drops++;
        f.x = e->x;
        f.y = e->y;
        size_t len = 0;
        for (size_t i = 0; i < e->path_count; i++) {
            CHECK(len + e->paths[i].len + 1 < sizeof f.paths);
            memcpy(f.paths + len, e->paths[i].data, e->paths[i].len);
            len += e->paths[i].len;
            f.paths[len++] = '|';
        }
        f.paths[len] = 0;
        p->window_cursor(f.window, HAL_CURSOR_ARROW);
        break;
    }
    case HAL_INPUT_ENDED:
        f.ended = true;
        p->stop();
        break;
    default:
        break;
    }
}

static void test_files(void)
{
    FILE *in = pipe_input(&f.write);
    put(f.write, "x");
    CHECK(p->run(in, files_handler, NULL, &f));
    CHECK(f.ended && f.moves == 7);
    fclose(in);
}

/* Drags handed to the system. The test stands in for DoDragDrop: it drives
   the data and source that drag_start made, and the windows' drop targets,
   as OLE would, so no real drag takes place and nothing leaves the test's
   own windows. A drag from window a is dropped on b and on a itself, then
   one without files or picture is cancelled, one loses both windows on the
   way, and one is ended by stop. */
static struct {
    HANDLE write;
    hal_window *a, *b, *c;
    HWND a_hwnd, b_hwnd;
    float scale;
    int resized, step, ends;
    hal_cursor answer;
    int moves, leaves, drops, inputs;
    hud_handle window; /* of the last drag event */
    bool own, copy;
    float x, y;
    char paths[256];
} g;

static const hud_handle a_node = {7, 1}, b_node = {8, 1}, c_node = {9, 1};

/* A point of a window's content on the screen. */
static POINTL point_in(HWND hwnd, int x, int y)
{
    POINT at = {x, y};
    ClientToScreen(hwnd, &at);
    return (POINTL){at.x, at.y};
}

/* The visible picture of the drag, or NULL. */
static HWND find_picture(void)
{
    for (HWND hwnd = FindWindowExW(NULL, NULL, L"hud", NULL); hwnd; hwnd = FindWindowExW(NULL, hwnd, L"hud", NULL))
        if ((GetWindowLongW(hwnd, GWL_EXSTYLE) & WS_EX_TRANSPARENT) && GetWindowThreadProcessId(hwnd, NULL) ==
                                                                          GetCurrentThreadId())
            return hwnd;
    return NULL;
}

/* The files the data offers, each followed by |. */
static void offered_files(IDataObject *object, char *text, size_t size)
{
    FORMATETC format = {CF_HDROP, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM medium;
    text[0] = 0;
    if (IDataObject_GetData(object, &format, &medium) != S_OK)
        return;
    HDROP files = (HDROP)medium.hGlobal;
    size_t len = 0;
    for (UINT i = 0, count = DragQueryFileW(files, 0xFFFFFFFF, NULL, 0); i < count; i++) {
        wchar_t name[MAX_PATH];
        CHECK(DragQueryFileW(files, i, name, MAX_PATH) > 0);
        len += (size_t)WideCharToMultiByte(CP_UTF8, 0, name, -1, text + len, (int)(size - len - 1), NULL, NULL) - 1;
        text[len++] = '|';
        text[len] = 0;
    }
    ReleaseStgMedium(&medium);
}

static long fake_drag(void *object_pointer, void *source_pointer, unsigned long allowed, unsigned long *effect)
{
    IDataObject *object = object_pointer;
    IDropSource *source = source_pointer;
    CHECK(allowed == DROPEFFECT_COPY && effect);
    /* As OLE's loop, other messages are still handled, input among them. */
    int inputs = g.inputs;
    put(g.write, "y");
    MSG msg;
    while (g.inputs == inputs && GetMessageW(&msg, NULL, 0, 0) > 0)
        DispatchMessageW(&msg);
    IDropTarget *a = GetPropW(g.a_hwnd, L"OleDropTargetInterface"), *b = GetPropW(g.b_hwnd, L"OleDropTargetInterface");
    CHECK(a && b);
    char files[256];
    offered_files(object, files, sizeof files);

    if (g.step == 1) {
        /* Only files go to other programs, with the picture at the pointer. */
        CHECK(strcmp(files, "C:\\My Files\\caf\xC3\xA9 100%.txt|D:\\folder|\\\\server\\share\\x y|") == 0);
        CHECK(IDropSource_QueryContinueDrag(source, FALSE, MK_LBUTTON) == S_OK);
        CHECK(IDropSource_QueryContinueDrag(source, FALSE, MK_LBUTTON | MK_CONTROL) == S_OK);
        CHECK(IDropSource_QueryContinueDrag(source, FALSE, 0) == DRAGDROP_S_DROP);
        CHECK(IDropSource_QueryContinueDrag(source, TRUE, MK_LBUTTON) == DRAGDROP_S_CANCEL);
        HWND picture = find_picture();
        CHECK(picture && IsWindowVisible(picture));
        CHECK((GetWindowLongW(picture, GWL_EXSTYLE) & (WS_EX_LAYERED | WS_EX_TOPMOST)) == (WS_EX_LAYERED | WS_EX_TOPMOST));
        POINT before, after;
        RECT r;
        GetCursorPos(&before);
        CHECK(IDropSource_GiveFeedback(source, DROPEFFECT_NONE) == DRAGDROP_S_USEDEFAULTCURSORS);
        GetCursorPos(&after);
        CHECK(GetWindowRect(picture, &r) && r.right - r.left == 4 && r.bottom - r.top == 3);
        CHECK((r.left == before.x - 1 && r.top == before.y - 2) || (r.left == after.x - 1 && r.top == after.y - 2));

        /* Over b: its own kind of drag, whose cursor shows, moved or
           copied as the copy key says, and always offered as a copy. */
        g.answer = HAL_CURSOR_MOVE;
        CHECK(enter_object(b, object, DROPEFFECT_COPY, MK_LBUTTON, point_in(g.b_hwnd, 10, 20)) == DROPEFFECT_COPY);
        CHECK(g.moves == 1 && g.own && !g.copy && hud_handle_equal(g.window, b_node));
        CHECK(same(g.x, 10.5f / g.scale) && same(g.y, 20.5f / g.scale));
        CHECK(IDropSource_GiveFeedback(source, DROPEFFECT_COPY) == S_OK);
        CHECK(GetCursor() == LoadCursorW(NULL, (const wchar_t *)IDC_ARROW));
        g.answer = HAL_CURSOR_NOT_ALLOWED;
        CHECK(over_at(b, MK_LBUTTON | MK_CONTROL, point_in(g.b_hwnd, 30, 40)) == DROPEFFECT_NONE);
        CHECK(g.moves == 2 && g.own && g.copy);
        CHECK(IDropSource_GiveFeedback(source, DROPEFFECT_NONE) == S_OK);
        CHECK(GetCursor() == LoadCursorW(NULL, (const wchar_t *)IDC_NO));
        g.answer = HAL_CURSOR_COPY;
        CHECK(over_at(b, MK_LBUTTON, point_in(g.b_hwnd, 30, 40)) == DROPEFFECT_COPY);
        CHECK(IDropTarget_DragLeave(b) == S_OK);
        CHECK(g.leaves == 1 && IDropSource_GiveFeedback(source, DROPEFFECT_NONE) == DRAGDROP_S_USEDEFAULTCURSORS);
        CHECK(enter_object(b, object, DROPEFFECT_COPY, MK_LBUTTON, point_in(g.b_hwnd, 10, 20)) == DROPEFFECT_COPY);
        CHECK(drop_object(b, object, MK_CONTROL, point_in(g.b_hwnd, 50, 60)) == DROPEFFECT_COPY);
        CHECK(g.drops == 1 && g.own && g.copy && hud_handle_equal(g.window, b_node) && g.paths[0] == 0);
        CHECK(same(g.x, 50.5f / g.scale) && same(g.y, 60.5f / g.scale));

        /* Back over a, where it came from, and dropped where it was refused. */
        g.answer = HAL_CURSOR_MOVE;
        CHECK(enter_object(a, object, DROPEFFECT_COPY, MK_LBUTTON, point_in(g.a_hwnd, 10, 20)) == DROPEFFECT_COPY);
        CHECK(g.moves == 5 && g.own && hud_handle_equal(g.window, a_node));
        CHECK(drop_object(a, object, 0, point_in(g.a_hwnd, 10, 20)) == DROPEFFECT_COPY);
        CHECK(g.drops == 2 && g.own && !g.copy && hud_handle_equal(g.window, a_node));
        g.answer = HAL_CURSOR_NOT_ALLOWED;
        CHECK(enter_object(a, object, DROPEFFECT_COPY, MK_LBUTTON, point_in(g.a_hwnd, 10, 20)) == DROPEFFECT_NONE);
        CHECK(drop_object(a, object, 0, point_in(g.a_hwnd, 10, 20)) == DROPEFFECT_NONE);
        CHECK(g.drops == 3);

        /* Another hud process's drag counts only by its files. */
        g.answer = HAL_CURSOR_COPY;
        data other = FILE_LIST(L"C:\\a.txt\0");
        other.process = GetCurrentProcessId() + 1;
        CHECK(enter(b, &other, DROPEFFECT_COPY, 10, 20) == DROPEFFECT_COPY);
        CHECK(g.moves == 7 && !g.own);
        CHECK(drop_object(b, &other.object, MK_CONTROL, point_in(g.b_hwnd, 10, 20)) == DROPEFFECT_COPY);
        CHECK(g.drops == 4 && !g.own && !g.copy && strcmp(g.paths, "C:\\a.txt|") == 0);
        data mark_only = files_with(NULL, 0);
        mark_only.process = other.process;
        CHECK(enter(b, &mark_only, DROPEFFECT_COPY, 10, 20) == DROPEFFECT_NONE);
        CHECK(drop(b, &mark_only, 10, 20) == DROPEFFECT_NONE);
        CHECK(g.moves == 7 && g.drops == 4);
        return DRAGDROP_S_DROP;
    }
    if (g.step == 2) {
        /* Without files other programs are offered nothing, and without a
           picture none is shown. */
        CHECK(files[0] == 0 && !find_picture());
        CHECK(IDropSource_QueryContinueDrag(source, TRUE, MK_LBUTTON) == DRAGDROP_S_CANCEL);
        return DRAGDROP_S_CANCEL;
    }
    if (g.step == 3) {
        /* Both windows close on the way. */
        CHECK(strcmp(files, "C:\\x|") == 0);
        g.answer = HAL_CURSOR_COPY;
        CHECK(enter_object(b, object, DROPEFFECT_COPY, MK_LBUTTON, point_in(g.b_hwnd, 10, 20)) == DROPEFFECT_COPY);
        IDropTarget_AddRef(b);
        p->window_close(g.a);
        p->window_close(g.b);
        CHECK(IDropSource_GiveFeedback(source, DROPEFFECT_COPY) == DRAGDROP_S_USEDEFAULTCURSORS);
        int moves = g.moves, drops = g.drops;
        CHECK(over_at(b, MK_LBUTTON, (POINTL){0, 0}) == DROPEFFECT_NONE);
        CHECK(drop_object(b, object, 0, (POINTL){0, 0}) == DROPEFFECT_NONE);
        CHECK(g.moves == moves && g.drops == drops);
        IDropTarget_Release(b);
        return DRAGDROP_S_DROP;
    }
    /* stop ends it, and run. */
    CHECK(IDropSource_QueryContinueDrag(source, FALSE, MK_LBUTTON) == S_OK);
    p->stop();
    CHECK(IDropSource_QueryContinueDrag(source, FALSE, MK_LBUTTON) == DRAGDROP_S_CANCEL);
    return DRAGDROP_S_CANCEL;
}

static void drag_handler(void *context, const hal_event *e)
{
    static const uint32_t pixels[12] = {0x80800000, 0x80800000, 0x80800000, 0x80800000, 0x80800000, 0x80800000,
                                        0x80800000, 0x80800000, 0x80800000, 0x80800000, 0x80800000, 0x80800000};
    static const hud_str paths[] = {
        {"C:\\My Files\\caf\xC3\xA9 100%.txt", 26}, {"D:\\folder", 9}, {"\\\\server\\share\\x y", 18}};
    CHECK(context == &g);
    switch (e->type) {
    case HAL_INPUT:
        g.inputs++;
        if (g.inputs > 1)
            break;
        g.a = p->window_open(a_node, HUD_STR("hud test_win32 drag a"), 200, 100, true, false);
        g.b = p->window_open(b_node, HUD_STR("hud test_win32 drag b"), 200, 100, true, false);
        g.a_hwnd = FindWindowW(L"hud", L"hud test_win32 drag a");
        g.b_hwnd = FindWindowW(L"hud", L"hud test_win32 drag b");
        CHECK(g.a && g.b && g.a_hwnd && g.b_hwnd);
        break;
    case HAL_RESIZED:
        g.scale = e->scale;
        if (++g.resized == 2) {
            g.step = 1;
            p->drag_start(g.a, paths, 3, pixels, 4, 3, 1, 2);
            CHECK(g.ends == 0); /* not inside the call */
        }
        break;
    case HAL_DRAG_MOVE:
    case HAL_DRAG_LEAVE:
    case HAL_DRAG_DROP: {
        g.window = e->window;
        g.own = e->own;
        g.copy = e->copy;
        g.x = e->x;
        g.y = e->y;
        g.moves += e->type == HAL_DRAG_MOVE;
        g.leaves += e->type == HAL_DRAG_LEAVE;
        g.drops += e->type == HAL_DRAG_DROP;
        size_t len = 0;
        for (size_t i = 0; i < e->path_count; i++)
            len += (size_t)snprintf(g.paths + len, sizeof g.paths - len, "%.*s|", (int)e->paths[i].len, e->paths[i].data);
        g.paths[len] = 0;
        p->window_cursor(hud_handle_equal(e->window, a_node) ? g.a : g.b,
                         e->type == HAL_DRAG_MOVE ? g.answer : HAL_CURSOR_ARROW);
        break;
    }
    case HAL_DRAG_ENDED:
        g.ends++;
        CHECK(g.ends == g.step && hud_handle_equal(e->window, g.step == 4 ? c_node : a_node));
        CHECK(!find_picture());
        g.step++;
        if (g.step == 2) {
            p->drag_start(g.a, NULL, 0, NULL, 0, 0, 0, 0);
        } else if (g.step == 3) {
            static const hud_str one = {"C:\\x", 4};
            p->drag_start(g.a, &one, 1, pixels, 4, 3, 0, 0);
        } else if (g.step == 4) {
            /* From a window that has not been shown yet. */
            g.c = p->window_open(c_node, HUD_STR("hud test_win32 drag c"), 200, 100, true, false);
            g.a_hwnd = g.b_hwnd = FindWindowW(L"hud", L"hud test_win32 drag c");
            CHECK(g.c && g.a_hwnd);
            p->drag_start(g.c, NULL, 0, pixels, 4, 3, 0, 0);
        }
        break;
    default:
        break;
    }
}

static void test_drag(void)
{
    win32_drag_loop = fake_drag;
    FILE *in = pipe_input(&g.write);
    put(g.write, "x");
    CHECK(p->run(in, drag_handler, NULL, &g));
    CHECK(g.ends == 4 && g.step == 5 && g.inputs == 5);
    p->window_close(g.c);
    CloseHandle(g.write);
    fclose(in);
}

/* A transparent window, over a black window of the test's own just beneath
   it, both above other windows, so that what the screen shows there is only
   theirs: it is layered without a frame, shows its pixels' alpha over what
   is beneath, takes clicks only where it is not clear, cannot be resized at
   its edges, and is moved, maximized and minimized as others are. */
static struct {
    HANDLE write;
    hal_window *window;
    HWND hwnd, below;
    int width, height, resizes, paints;
    RECT normal; /* the window before it was maximized */
    bool maximized, ended;
} c;

/* What the screen shows at a point of the window's content, after the
   system has composed it. */
static COLORREF on_screen(int x, int y)
{
    DwmFlush();
    POINT at = {x, y};
    ClientToScreen(c.hwnd, &at);
    HDC dc = GetDC(NULL);
    COLORREF color = GetPixel(dc, at.x, at.y);
    ReleaseDC(NULL, dc);
    return color;
}

static bool close_to(COLORREF color, int red, int green, int blue)
{
    return abs(GetRValue(color) - red) <= 2 && abs(GetGValue(color) - green) <= 2 && abs(GetBValue(color) - blue) <= 2;
}

static HWND window_at(int x, int y)
{
    POINT at = {x, y};
    ClientToScreen(c.hwnd, &at);
    return WindowFromPoint(at);
}

/* The left half red at half, and the right half clear. */
static void present_halves(int width, int height)
{
    size_t count = (size_t)width * (size_t)height;
    uint32_t *pixels = hud_realloc(NULL, count, sizeof *pixels);
    for (size_t i = 0; i < count; i++)
        pixels[i] = (int)(i % (size_t)width) < width / 2 ? 0x80800000 : 0;
    p->window_present(c.window, pixels, width, height);
    free(pixels);
}

/* Covers the window with the black one, and more, just beneath it. Both
   are topmost, the window explicitly above, so no other order is possible. */
static void cover_below(void)
{
    SetWindowPos(c.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    RECT r;
    GetWindowRect(c.hwnd, &r);
    SetWindowPos(c.below, c.hwnd, r.left - 20, r.top - 20, r.right - r.left + 40, r.bottom - r.top + 40,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    UpdateWindow(c.below);
}

/* The top 30 logical units move the window. */
static hal_part clear_hit(void *context, hud_handle window, float x, float y)
{
    (void)context, (void)window, (void)x;
    return y < 30 ? HAL_PART_DRAG : HAL_PART_CONTENT;
}

static void CALLBACK check_minimized_clear(HWND hwnd, UINT message, UINT_PTR id, DWORD time)
{
    (void)hwnd, (void)message, (void)time;
    KillTimer(NULL, id);
    CHECK(IsIconic(c.hwnd));
    CloseHandle(c.write); /* the end of the input */
}

static void CALLBACK check_clear(HWND hwnd, UINT message, UINT_PTR id, DWORD time)
{
    (void)hwnd, (void)message, (void)time;
    KillTimer(NULL, id);
    /* Two repaints asked for gave one paint, without WM_PAINT. */
    CHECK(c.paints == 1);
    /* Red at half over black, and black where it is clear, which also
       takes the clicks. */
    int y = c.height / 2;
    CHECK(close_to(on_screen(c.width / 4, y), 128, 0, 0));
    CHECK(close_to(on_screen(c.width * 3 / 4, y), 0, 0, 0));
    CHECK(window_at(c.width / 4, y) == c.hwnd && window_at(c.width * 3 / 4, y) == c.below);
    /* There is no edge to resize it by: the top is the content's. */
    POINT top = {c.width / 4, 1};
    ClientToScreen(c.hwnd, &top);
    CHECK(SendMessageW(c.hwnd, WM_NCHITTEST, 0, MAKELPARAM(top.x, top.y)) == HTCAPTION);

    /* Moved, it keeps its size and what it shows, without a resize. */
    RECT r;
    GetWindowRect(c.hwnd, &r);
    SetWindowPos(c.hwnd, NULL, r.left + 30, r.top + 20, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    cover_below();
    RECT moved;
    GetWindowRect(c.hwnd, &moved);
    CHECK(moved.left == r.left + 30 && moved.top == r.top + 20 && moved.right - moved.left == r.right - r.left);
    CHECK(c.resizes == 1);
    CHECK(close_to(on_screen(c.width / 4, y), 128, 0, 0) && close_to(on_screen(c.width * 3 / 4, y), 0, 0, 0));

    /* Pixels of another size are not shown, and do not resize it. */
    present_halves(c.width / 2, c.height / 2);
    RECT client;
    CHECK(GetClientRect(c.hwnd, &client) && client.right == c.width && client.bottom == c.height);

    GetWindowRect(c.hwnd, &c.normal);
    p->window_control(c.window, HAL_TOGGLE_MAXIMIZE);
}

static void clear_handler(void *context, const hal_event *e)
{
    CHECK(context == &c);
    switch (e->type) {
    case HAL_INPUT: {
        c.window = p->window_open(node, HUD_STR("hud test_win32 clear"), 300, 200, false, true);
        CHECK(c.window);
        c.hwnd = FindWindowW(L"hud", L"hud test_win32 clear");
        CHECK(c.hwnd && IsWindowVisible(c.hwnd));
        LONG_PTR style = GetWindowLongPtrW(c.hwnd, GWL_STYLE), ex = GetWindowLongPtrW(c.hwnd, GWL_EXSTYLE);
        CHECK((ex & WS_EX_LAYERED) && !(style & (WS_CAPTION | WS_THICKFRAME | WS_BORDER)));
        CHECK(style & WS_MINIMIZEBOX && style & WS_MAXIMIZEBOX && style & WS_SYSMENU);
        WNDCLASSW below = {.lpfnWndProc = DefWindowProcW,
                           .hInstance = GetModuleHandleW(NULL),
                           .hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH),
                           .lpszClassName = L"hud test below"};
        CHECK(RegisterClassW(&below));
        c.below = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"hud test below", L"", WS_POPUP, 0, 0, 1, 1,
                                  NULL, NULL, GetModuleHandleW(NULL), NULL);
        CHECK(c.below);
        /* Windows puts a window above the others when it goes just beneath
           one that is. */
        SetWindowPos(c.below, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        cover_below();
        break;
    }
    case HAL_RESIZED:
        c.resizes++;
        c.width = e->width;
        c.height = e->height;
        if (c.resizes == 1) {
            /* The size asked for, with no frame around it. */
            CHECK(!e->maximized && e->width == (int)(300 * e->scale + 0.5f) && e->height == (int)(200 * e->scale + 0.5f));
            RECT r, client;
            CHECK(GetWindowRect(c.hwnd, &r) && GetClientRect(c.hwnd, &client));
            CHECK(r.right - r.left == client.right && r.bottom - r.top == client.bottom);
            p->window_repaint(c.window);
            p->window_repaint(c.window);
        } else if (e->maximized) {
            /* The work area, not the whole screen. */
            MONITORINFO monitor = {.cbSize = sizeof monitor};
            CHECK(GetMonitorInfoW(MonitorFromWindow(c.hwnd, MONITOR_DEFAULTTONEAREST), &monitor));
            RECT r;
            CHECK(GetWindowRect(c.hwnd, &r) && EqualRect(&r, &monitor.rcWork));
            c.maximized = true;
            p->window_control(c.window, HAL_TOGGLE_MAXIMIZE);
        } else {
            RECT r;
            CHECK(c.maximized && GetWindowRect(c.hwnd, &r) && EqualRect(&r, &c.normal));
            p->window_control(c.window, HAL_MINIMIZE);
            SetTimer(NULL, 0, 500, check_minimized_clear);
        }
        break;
    case HAL_PAINT:
        c.paints++;
        present_halves(c.width, c.height);
        if (c.paints == 1)
            SetTimer(NULL, 0, 200, check_clear);
        break;
    case HAL_INPUT_ENDED:
        c.ended = true;
        p->stop();
        break;
    default:
        break;
    }
}

static void test_transparent(void)
{
    FILE *in = pipe_input(&c.write);
    put(c.write, "x");
    CHECK(p->run(in, clear_handler, clear_hit, &c));
    CHECK(c.ended && c.maximized);
    p->window_close(c.window);
    CHECK(!IsWindow(c.hwnd));
    DestroyWindow(c.below);
    fclose(in);
}

static DWORD WINAPI watchdog(void *unused)
{
    (void)unused;
    Sleep(20000);
    fputs("test_win32: timed out\n", stderr);
    ExitProcess(1);
}

/* The wheel, posted to the window as Windows would send it, with the point
   on the screen: a step down, half a step up with Shift held, which moves
   along x, and a tilt to the right. One posted inside the handler is not
   delivered inside it. */
static struct {
    hal_window *window;
    HWND hwnd;
    float scale;
    int wheels;
} wh;

static LPARAM wheel_point(HWND hwnd, int x, int y)
{
    POINT at = {x, y};
    ClientToScreen(hwnd, &at);
    return MAKELPARAM(at.x, at.y);
}

static void wheel_handler(void *context, const hal_event *e)
{
    (void)context;
    if (e->type == HAL_INPUT && !wh.window) {
        wh.window = p->window_open(node, HUD_STR("hud test_win32 wheel"), 300, 200, true, false);
        wh.hwnd = FindWindowW(L"hud", L"hud test_win32 wheel");
        CHECK(wh.hwnd);
        wh.scale = (float)GetDpiForWindow(wh.hwnd) / 96;
        LPARAM at = wheel_point(wh.hwnd, 10, 20);
        PostMessageW(wh.hwnd, WM_MOUSEWHEEL, MAKEWPARAM(0, (WORD)(short)-WHEEL_DELTA), at);
        PostMessageW(wh.hwnd, WM_MOUSEWHEEL, MAKEWPARAM(MK_SHIFT, WHEEL_DELTA / 2), at);
        PostMessageW(wh.hwnd, WM_MOUSEHWHEEL, MAKEWPARAM(0, WHEEL_DELTA), at);
        return;
    }
    if (e->type != HAL_SCROLL)
        return;
    CHECK(hud_handle_equal(e->window, node));
    CHECK(same(e->x, 10.5f / wh.scale) && same(e->y, 20.5f / wh.scale) && e->time > 0);
    wh.wheels++;
    if (wh.wheels == 1)
        CHECK(e->dx == 0 && e->dy == HUD_WHEEL_STEP);
    else if (wh.wheels == 2)
        CHECK(e->dx == -HUD_WHEEL_STEP / 2 && e->dy == 0);
    else {
        CHECK(e->dx == HUD_WHEEL_STEP && e->dy == 0);
        p->stop();
    }
}

static void test_wheel(void)
{
    HANDLE write;
    FILE *in = pipe_input(&write);
    put(write, "x");
    CHECK(p->run(in, wheel_handler, NULL, NULL));
    CHECK(wh.wheels == 3);
    p->window_close(wh.window);
    CloseHandle(write);
    fclose(in);
}

int main(void)
{
    CloseHandle(CreateThread(NULL, 0, watchdog, NULL, 0, NULL));
    test_window();
    test_stop_while_reading();
    test_read_fails();
    test_no_title_bar();
    test_wake();
    test_wheel();
    test_theme();
    test_files();
    test_drag();
    test_transparent();
    return 0;
}
