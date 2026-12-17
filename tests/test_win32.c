/* Runs the Windows backend with a real window and real pipe input. Pointer
   input is posted to the window, so the real mouse is never used. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <shellapi.h>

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
    bool moved, pressed, released, escaped, close_requested, lost, ended;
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
        t.window = p->window_open(node, HUD_STR("hud test_win32 \xC3\xA9"), 300, 200, true);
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
       other keys and Escape. */
    PostMessageW(t.hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(10, 20));
    PostMessageW(t.hwnd, WM_LBUTTONDOWN, MK_LBUTTON | MK_CONTROL, MAKELPARAM(10, 20));
    PostMessageW(t.hwnd, WM_LBUTTONUP, 0, MAKELPARAM(30, 40));
    PostMessageW(t.hwnd, WM_KEYDOWN, 'A', 0);
    PostMessageW(t.hwnd, WM_KEYDOWN, VK_ESCAPE, 0);
    PostMessageW(t.hwnd, WM_CLOSE, 0, 0);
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
    case HAL_ESCAPE:
        CHECK(t.released && !t.escaped);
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
    *window = p->window_open(node, HUD_STR("hud test_win32"), 300, 200, true);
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
        u.window = p->window_open(node, HUD_STR("hud test_win32 bar"), 300, 200, false);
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
    (void)hwnd, (void)message, (void)id, (void)time;
    p->stop();
}

static void wake_handler(void *context, const hal_event *e)
{
    (void)context;
    if (e->type == HAL_INPUT && !wake.window)
        wake.window = p->window_open(node, HUD_STR("hud test_win32"), 300, 200, true);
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

static DWORD WINAPI watchdog(void *unused)
{
    (void)unused;
    Sleep(20000);
    fputs("test_win32: timed out\n", stderr);
    ExitProcess(1);
}

int main(void)
{
    CloseHandle(CreateThread(NULL, 0, watchdog, NULL, 0, NULL));
    test_window();
    test_stop_while_reading();
    test_read_fails();
    test_no_title_bar();
    test_wake();
    return 0;
}
