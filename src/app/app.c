#include "app_private.h"
#include "image.h"
#include "input.h"
#include "primitives.h"
#include "software.h"
#include "state.h"
#include "widgets.h"

#include <stdlib.h>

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

hud_str app_drag_kind(app *a, const app_window *w)
{
    if (w->files)
        return HUD_STR(HUD_KIND_FILES);
    const hud_value *kind = store_get(a->store, w->source, HUD_KEY_DRAG);
    return kind && kind->type == HUD_VALUE_STRING ? kind->as.string : (hud_str){"", 0};
}

app_drop app_drop_at(app *a, const app_window *w, const hud_placed *placed, size_t count)
{
    /* Files have no source here. */
    hud_handle source = w->files ? HUD_NO_HANDLE : w->source;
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
        layout_draw(a->layout, a->store, a->paint, i);
        if (!widgets_draw(a->store, a->paint, a->text, placed[i], layout_line(a->layout)))
            complete = false;
        if (!primitives_draw(a->store, a->paint, a->text, placed[i]))
            complete = false;
        layout_draw_after(a->layout, a->paint, i);
    }
    return complete;
}

/* Paints the window, with its drag if one is under way: the source faded in
   its place, the mark of where it would be dropped, and above everything
   its copy, or its label, at the pointer. Files from another program get
   only the mark, as the system draws them. Returns false if the text atlas
   filled up. */
static bool paint_window(app *a, const app_window *w, const hud_placed *placed, size_t count, float scale)
{
    paint_begin(a->paint, scale);
    bool files = w && w->files;
    size_t source = w && w->drag == DRAG_DRAGGING && !files ? index_of(placed, count, w->source) : count;
    bool complete = paint_nodes(a, placed, 0, count, source, DRAGGED_OPACITY);
    if (source == count && !files)
        return complete;

    app_drop drop = app_drop_at(a, w, placed, count);
    if (drop.index < count && drop.between)
        primitives_draw_drop_line(a->paint, placed, drop.index, drop.line);
    else if (drop.index < count)
        primitives_draw_drop_target(a->store, a->paint, placed, drop.index);
    if (files)
        return complete;

    const hud_value *label = store_get(a->store, w->source, HUD_KEY_DRAG_LABEL);
    if (label && label->type == HUD_VALUE_STRING) {
        paint_lift(a->paint, count, 0, 0);
        return primitives_draw_drag_label(a->paint, a->text, w->x, w->y, label->as.string) && complete;
    }
    paint_lift(a->paint, source, w->x - w->press_x, w->y - w->press_y);
    return paint_nodes(a, placed, source, layout_end(a->layout, source), source, COPY_OPACITY) && complete;
}

uint32_t *app_draw(app *a, hud_handle window, float scale, int width, int height, bool final,
                   const hud_placed **placed, size_t *node_count)
{
    *placed = layout_arrange(a->layout, a->store, a->text, scale, window, final, node_count);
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
    size_t clip_count;
    const hud_clip *clips = paint_clips(a->paint, &clip_count);
    text_atlas atlas = text_get_atlas(a->text);

    /* A transparent window has nothing behind its content. */
    uint32_t background = store_get(a->store, window, HUD_KEY_TRANSPARENT) ? 0 : 0xFFFFFFFF;
    size_t pixel_count = (size_t)width * (size_t)height;
    uint32_t *pixels = hud_realloc(NULL, pixel_count, sizeof *pixels);
    for (size_t i = 0; i < pixel_count; i++)
        pixels[i] = background;
    software_draw(pixels, width, height, list, count, clips, atlas.pixels, atlas.width);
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

const char *app_send(app *a, hud_str line)
{
    if (line.len && (fwrite(line.data, 1, line.len, a->out) != line.len || fflush(a->out) != 0))
        return "cannot write to the host";
    return NULL;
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
        const char *error = app_send(a, reply);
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
        .input = protocol_input_new(),
        .layout = layout_new(),
        .paint = paint_new(),
        .text = text_new(),
    };
    a.session = session_new(a.store);

    const char *error = platform ? app_run_platform(&a, in) : serve(&a, in);
    if (error)
        fprintf(stderr, "hud: %s\n", error);

    text_free(a.text);
    paint_free(a.paint);
    layout_free(a.layout);
    protocol_input_free(a.input);
    session_free(a.session);
    store_free(a.store);
    return error != NULL;
}
