/* Runs the Windows backend with a real window and real pipe input. Pointer
   input is posted to the window, so the real mouse is never used. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fcntl.h>
#include <io.h>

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
    bool moved, pressed, released, close_requested, lost, ended;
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
        t.window = p->window_open(node, HUD_STR("hud test_win32 \xC3\xA9"), 300, 200);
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
    /* The pointer, once the window is drawn. */
    PostMessageW(t.hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(10, 20));
    PostMessageW(t.hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(10, 20));
    PostMessageW(t.hwnd, WM_LBUTTONUP, 0, MAKELPARAM(30, 40));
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
        CHECK(!t.moved && same(e->x, 10.5f / t.scale) && same(e->y, 20.5f / t.scale));
        t.moved = true;
        break;
    case HAL_POINTER_LEAVE:
        break; /* the real pointer is elsewhere */
    case HAL_POINTER_DOWN:
        if (!t.pressed) {
            CHECK(t.moved && same(e->x, 10.5f / t.scale) && same(e->y, 20.5f / t.scale));
            CHECK(GetCapture() == t.hwnd);
            t.pressed = true;
        } else {
            CHECK(t.close_requested && GetCapture() == t.hwnd);
            ReleaseCapture();
            CHECK(!t.lost); /* later, not inside the handler */
        }
        break;
    case HAL_POINTER_UP:
        CHECK(t.pressed && same(e->x, 30.5f / t.scale) && same(e->y, 40.5f / t.scale));
        t.released = true;
        break;
    case HAL_CLOSE_REQUESTED:
        CHECK(t.released && GetCapture() != t.hwnd);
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
    CHECK(p->run(in, handler, &t));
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
    *window = p->window_open(node, HUD_STR("hud test_win32"), 300, 200);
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
    CHECK(p->run(in, stop_on_input, &window));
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
    CHECK(p->run(in, expect_failure, &failed));
    CHECK(failed);
    fclose(in);
    CloseHandle(read);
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
    return 0;
}
