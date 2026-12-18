#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L /* for stat */
#endif

#include "app_private.h"
#include "input.h"
#include "primitives.h"
#include "software.h"
#include "state.h"
#include "widgets.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

/* How a dragged source is drawn: in its place, and its copy at the pointer. */
#define DRAGGED_OPACITY 0.4f
#define COPY_OPACITY 0.7f

app_window *app_find(app *a, hud_handle node)
{
    for (size_t i = 0; i < a->window_count; i++)
        if (hud_handle_equal(a->windows[i].node, node))
            return &a->windows[i];
    return NULL;
}

/* The node's index in the placed list, or count. */
static size_t index_of(const hud_placed *placed, size_t count, hud_handle node)
{
    size_t i = 0;
    while (i < count && !hud_handle_equal(placed[i].node, node))
        i++;
    return i;
}

/* The source of what is dragged in the window: none for files from
   another program. */
static hud_handle drag_source(const app *a, const app_window *w)
{
    if (w->over == OVER_OWN)
        return a->handed ? a->handed_source : HUD_NO_HANDLE;
    return w->over == OVER_FILES ? HUD_NO_HANDLE : w->source;
}

hud_str app_drag_kind(app *a, const app_window *w)
{
    if (w->over == OVER_FILES)
        return HUD_STR(HUD_KIND_FILES);
    const hud_value *kind = store_get(a->store, drag_source(a, w), HUD_KEY_DRAG);
    return kind && kind->type == HUD_VALUE_STRING ? kind->as.string : (hud_str){"", 0};
}

app_drop app_drop_at(app *a, const app_window *w, const hud_placed *placed, size_t count)
{
    hud_handle source = drag_source(a, w);
    app_drop d = {.target = input_drop_target(a->store, placed, count, w->x, w->y, app_drag_kind(a, w), source)};
    d.index = index_of(placed, count, d.target);
    const hud_value *between = store_get(a->store, d.target, HUD_KEY_DROP_BETWEEN);
    d.between = between && between->type == HUD_VALUE_BOOL && between->as.boolean;
    if (!d.between)
        return d;
    d.before = layout_drop_before(a->layout, d.index, w->x, w->y, &d.line);
    if (store_exists(a->store, source) && hud_handle_equal(store_parent(a->store, source), d.target) &&
        (hud_handle_equal(d.before, source) || hud_handle_equal(d.before, store_next_sibling(a->store, source)))) {
        d.target = HUD_NO_HANDLE;
        d.index = count;
    }
    return d;
}

/* Paints nodes from to to of the placed list, fading node `faded` and
   everything in it by the opacity. Returns false if the text atlas filled
   up. */
static bool paint_nodes(app *a, const hud_placed *placed, size_t from, size_t to, size_t faded, float opacity)
{
    /* Each node is offered to every module, and only its owner draws it. */
    bool complete = true;
    for (size_t i = from; i < to; i++) {
        paint_node(a->paint, placed, i);
        if (i == faded)
            paint_fade(a->paint, opacity, layout_end(a->layout, i));
        layout_draw(a->layout, a->store, a->style, a->paint, i);
        if (!widgets_draw(a->store, a->style, a->paint, a->text, a->images, placed[i], layout_line(a->layout)))
            complete = false;
        if (!primitives_draw(a->store, a->style, a->paint, a->text, a->images, placed[i]))
            complete = false;
        layout_draw_after(a->layout, a->paint, i);
    }
    return complete;
}

/* Paints above everything the source's copy, or its label, for the pointer
   at x, y. Returns false if the text atlas filled up. */
static bool paint_dragged(app *a, const app_window *w, const hud_placed *placed, size_t count, size_t source, float x,
                          float y)
{
    const hud_value *label = store_get(a->store, w->source, HUD_KEY_DRAG_LABEL);
    if (label && label->type == HUD_VALUE_STRING) {
        paint_lift(a->paint, count, 0, 0);
        return primitives_draw_drag_label(a->paint, a->text, x, y, label->as.string);
    }
    paint_lift(a->paint, source, x - w->press_x, y - w->press_y);
    return paint_nodes(a, placed, source, layout_end(a->layout, source), source, COPY_OPACITY);
}

/* Paints the window, with its drag if one is under way: the source faded in
   its place, the mark of where it would be dropped, and above everything
   its copy, or its label, at the pointer. A drag from the system over the
   window gets only the mark, as the system draws what is dragged, and the
   source of the drag handed over stays faded. Returns false if the text
   atlas filled up. */
static bool paint_window(app *a, const app_window *w, const hud_placed *placed, size_t count, float scale)
{
    paint_begin(a->paint, scale);
    bool dragging = w && w->drag == DRAG_DRAGGING;
    size_t source = dragging ? index_of(placed, count, w->source)
                    : w && a->handed ? index_of(placed, count, a->handed_source)
                                     : count;
    bool complete = paint_nodes(a, placed, 0, count, source, DRAGGED_OPACITY);
    bool over = w && w->over != OVER_NOTHING;
    if (!over && !(dragging && source < count))
        return complete;

    app_drop drop = app_drop_at(a, w, placed, count);
    if (drop.index < count && drop.between)
        primitives_draw_drop_line(a->paint, placed, drop.index, drop.line);
    else if (drop.index < count)
        primitives_draw_drop_target(a->paint, placed, drop.index);
    if (over)
        return complete;
    return paint_dragged(a, w, placed, count, source, w->x, w->y) && complete;
}

uint32_t *app_draw(app *a, hud_handle window, float scale, int width, int height, bool final,
                   const hud_placed **placed, size_t *node_count)
{
    *placed = layout_arrange(a->layout, a->store, a->style, a->text, a->images, scale, window, final, node_count);
    const app_window *w = app_find(a, window);
    /* With the atlas full, the glyphs in the list may be from before the
       clear, so the whole list is painted again into an empty atlas. Then
       what fits is shown. */
    if (!paint_window(a, w, *placed, *node_count, scale)) {
        text_clear_atlas(a->text);
        paint_window(a, w, *placed, *node_count, scale);
    }
    size_t count;
    const hud_draw *list = paint_list(a->paint, &count);
    size_t clip_count, image_count;
    const hud_clip *clips = paint_clips(a->paint, &clip_count);
    const hud_image *images = paint_images(a->paint, &image_count);
    text_atlas atlas = text_get_atlas(a->text);

    /* A transparent window has nothing behind its content, and another the
       background its style gives it, or white, whose alpha is left out, as
       nothing is behind it. Pixels are 0xAARRGGBB. */
    hud_value color = style_get(a->style, a->store, &style_window_type, window, HUD_KEY_BACKGROUND);
    uint32_t rgba = color.type == HUD_VALUE_NUMBER ? (uint32_t)color.as.number : 0xFFFFFFFF;
    uint32_t background = rgba >> 8 | 0xFF000000;
    if (store_get(a->store, window, HUD_KEY_TRANSPARENT))
        background = 0;
    size_t pixel_count = (size_t)width * (size_t)height;
    uint32_t *pixels = hud_realloc(NULL, pixel_count, sizeof *pixels);
    for (size_t i = 0; i < pixel_count; i++)
        pixels[i] = background;
    software_draw(pixels, width, height, list, count, clips, atlas.pixels, atlas.width, images);
    /* Nothing uses the list's pixels from here on. */
    image_trim(a->images);
    return pixels;
}

uint32_t *app_drag_picture(app *a, const app_window *w, int *width, int *height, int *x, int *y)
{
    size_t count;
    const hud_placed *placed =
        layout_arrange(a->layout, a->store, a->style, a->text, a->images, w->scale, w->node, false, &count);
    size_t source = index_of(placed, count, w->source);
    int full_width = source < count ? w->width : 0, full_height = source < count ? w->height : 0;
    /* As app_draw does when the atlas fills up. */
    for (int tries = 0; tries < 2 && full_width > 0; tries++) {
        paint_begin(a->paint, w->scale);
        if (paint_dragged(a, w, placed, count, source, w->press_x, w->press_y))
            break;
        text_clear_atlas(a->text);
    }
    size_t list_count, clip_count, image_count;
    const hud_draw *list = paint_list(a->paint, &list_count);
    const hud_clip *clips = paint_clips(a->paint, &clip_count);
    const hud_image *images = paint_images(a->paint, &image_count);
    text_atlas atlas = text_get_atlas(a->text);
    size_t pixel_count = (size_t)full_width * (size_t)full_height;
    uint32_t *pixels = hud_realloc(NULL, pixel_count ? pixel_count : 1, sizeof *pixels);
    for (size_t i = 0; i < pixel_count; i++)
        pixels[i] = 0;
    if (pixel_count)
        software_draw(pixels, full_width, full_height, list, list_count, clips, atlas.pixels, atlas.width, images);
    image_trim(a->images);

    /* Cut to the pixels that show. */
    int left = full_width, top = full_height, right = 0, bottom = 0;
    for (int py = 0; py < full_height; py++)
        for (int px = 0; px < full_width; px++)
            if (pixels[(size_t)py * (size_t)full_width + (size_t)px] >> 24) {
                left = px < left ? px : left;
                right = px + 1 > right ? px + 1 : right;
                top = py < top ? py : top;
                bottom = py + 1;
            }
    *width = right > left ? right - left : 0;
    *height = right > left ? bottom - top : 0;
    for (int py = 0; py < *height; py++)
        memmove(pixels + (size_t)py * (size_t)*width, pixels + (size_t)(top + py) * (size_t)full_width + (size_t)left,
                (size_t)*width * sizeof *pixels);
    *x = (int)(w->press_x * w->scale) - left;
    *y = (int)(w->press_y * w->scale) - top;
    return pixels;
}

/* Draws the window for the waiting snapshot request, with sections that
   open or close as they end, and returns the reply line, or an empty string
   if the picture cannot be encoded. */
static hud_str snapshot_reply(app *a, session_snapshot snapshot)
{
    const hud_placed *placed;
    size_t count;
    uint32_t *pixels =
        app_draw(a, snapshot.window, snapshot.scale, snapshot.width, snapshot.height, true, &placed, &count);
    size_t size;
    bool alpha = store_get(a->store, snapshot.window, HUD_KEY_TRANSPARENT) != NULL;
    uint8_t *png = image_png(pixels, snapshot.width, snapshot.height, alpha, &size);
    hud_str reply = png ? session_snapshot_reply(a->session, png, size) : (hud_str){"", 0};
    free(png);
    free(pixels);
    return reply;
}

/* The most bytes of a file asset.load reads. */
#define MAX_FILE (4 * 1024 * 1024)

/* Reads the whole file at the path, absolute and in UTF-8, of at most
   MAX_FILE bytes, into *bytes, to be released with free(). Returns NULL, or
   what is wrong. */
static const char *read_file(hud_str path, uint8_t **bytes, size_t *len)
{
    *bytes = NULL;
    *len = 0;
    char *name = hud_realloc(NULL, path.len + 1, 1);
    memcpy(name, path.data, path.len);
    name[path.len] = 0;
#ifdef _WIN32
    /* The narrow calls would take the path in the system's code page. */
    int wide_len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, -1, NULL, 0);
    wchar_t *wide = wide_len > 0 ? hud_realloc(NULL, (size_t)wide_len, sizeof *wide) : NULL;
    if (wide)
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, -1, wide, wide_len);
    struct _stat64 info;
    bool found = wide && _wstat64(wide, &info) == 0;
    bool regular = found && (info.st_mode & _S_IFMT) == _S_IFREG;
    FILE *file = NULL;
    if (regular && _wfopen_s(&file, wide, L"rb") != 0)
        file = NULL;
    free(wide);
#else
    struct stat info;
    bool found = stat(name, &info) == 0;
    bool regular = found && S_ISREG(info.st_mode); /* a pipe could wait for ever */
    FILE *file = regular ? fopen(name, "rb") : NULL;
#endif
    free(name);
    if (!found)
        return "the file cannot be found";
    if (!regular)
        return "the path is not a file";
    if (!file)
        return "the file cannot be opened";

    /* One byte more than allowed tells a file that is too large. */
    uint8_t *data = hud_realloc(NULL, MAX_FILE + 1, 1);
    size_t read = fread(data, 1, MAX_FILE + 1, file);
    bool failed = ferror(file) != 0;
    fclose(file);
    if (failed || read > MAX_FILE) {
        free(data);
        return failed ? "the file cannot be read" : "the file is larger than 4 MB";
    }
    *bytes = data;
    *len = read;
    return NULL;
}

/* Does the waiting asset request: loads the image from its file, setting
   its size, or unloads it. Returns NULL, or what is wrong. */
static const char *change_asset(app *a, session_asset asset, float *width, float *height)
{
    if (!asset.load)
        return image_unload(a->images, asset.name) ? NULL : "no image of this name is loaded";
    uint8_t *bytes;
    size_t len;
    const char *error = read_file(asset.path, &bytes, &len);
    if (!error)
        error = image_load(a->images, asset.name, bytes, len);
    free(bytes);
    if (!error)
        image_size(a->images, asset.name, width, height);
    return error;
}

void app_restyle(app *a)
{
    if (style_revision(a->style) == a->style_revision)
        return;
    a->style_revision = style_revision(a->style);
    for (size_t i = 0; a->platform && i < a->window_count; i++) {
        a->platform->window_repaint(a->windows[i].hal);
        app_window_dark(a, a->windows[i].hal);
    }
}

void app_window_dark(app *a, hal_window *window)
{
    a->platform->window_dark(window, style_get_theme(a->style) == STYLE_DARK, session_follows_system(a->session));
}

const char *app_send(app *a, hud_str line)
{
    if (line.len && (fwrite(line.data, 1, line.len, a->out) != line.len || fflush(a->out) != 0))
        return "cannot write to the host";
    return NULL;
}

const char *app_send_contexts(app *a)
{
    const char *error = NULL;
    for (hud_handle node = store_next_root(a->store, HUD_NO_HANDLE); !error && store_exists(a->store, node);
         node = store_next_root(a->store, node))
        error = app_send(a, session_context(a->session, node));
    return error;
}

/* Answers the waiting context.near request from the window's arrangement. */
static hud_str near_reply(app *a, hud_handle window)
{
    const app_window *w = app_find(a, window);
    size_t count;
    const hud_placed *placed = layout_arrange(a->layout, a->store, a->style, a->text, a->images,
                                              w && w->scale > 0 ? w->scale : 1, window, false, &count);
    return session_near_reply(a->session, placed, count);
}

const char *app_receive(app *a, hud_str bytes)
{
    if (!protocol_feed(a->input, bytes))
        return "message from the host is too long";

    hud_str line;
    while (protocol_next_line(a->input, &line)) {
        hud_str reply = session_receive(a->session, line);
        session_snapshot snapshot;
        if (session_snapshot_pending(a->session, &snapshot)) {
            reply = snapshot_reply(a, snapshot);
            if (!reply.len)
                return "cannot encode a snapshot";
        }
        hud_handle near_window;
        if (session_near_pending(a->session, &near_window))
            reply = near_reply(a, near_window);
        session_asset asset;
        if (session_asset_pending(a->session, &asset)) {
            float width = 0, height = 0;
            const char *problem = change_asset(a, asset, &width, &height);
            reply = session_asset_reply(a->session, problem, width, height);
            /* Every window may show the image. */
            for (size_t i = 0; !problem && a->platform && i < a->window_count; i++)
                a->platform->window_repaint(a->windows[i].hal);
        }
        app_restyle(a);
        const char *error = app_send(a, reply);
        if (!error)
            error = app_send_contexts(a);
        if (error)
            return error;
    }
    return NULL;
}

/* Reads and answers lines until the input ends, without a platform. */
static const char *serve(app *a, FILE *in)
{
    char chunk[4096];
    size_t len = 0;

    for (;;) {
        int c = getc(in);
        if (c == EOF)
            /* Whatever is left is an unfinished line, which is not a message. */
            return ferror(in) ? "cannot read from the host" : NULL;
        chunk[len++] = (char)c;

        /* A line is handled as soon as its newline arrives. fread would wait
           for the whole chunk, and a host waiting for a reply would hang. */
        if (len < sizeof chunk && c != '\n')
            continue;
        const char *error = app_receive(a, (hud_str){chunk, len});
        if (error)
            return error;
        len = 0;
    }
}

int app_run(FILE *in, FILE *out, const hal_platform *platform)
{
    app a = {
        .out = out,
        .platform = platform,
        .store = store_new(),
        .style = style_new(),
        .input = protocol_input_new(),
        .layout = layout_new(),
        .paint = paint_new(),
        .text = text_new(),
        .images = image_library_new(),
    };
    a.session = session_new(a.store, a.style);
    a.style_revision = style_revision(a.style);

    const char *error = platform ? app_run_platform(&a, in) : serve(&a, in);
    if (error)
        fprintf(stderr, "hud: %s\n", error);

    image_library_free(a.images);
    text_free(a.text);
    paint_free(a.paint);
    layout_free(a.layout);
    protocol_input_free(a.input);
    session_free(a.session);
    style_free(a.style);
    store_free(a.store);
    return error != NULL;
}
