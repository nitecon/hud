#include "app_private.h"
#include "image.h"
#include "primitives.h"
#include "software.h"
#include "widgets.h"

#include <stdlib.h>

/* Paints the placed nodes. Returns false if the text atlas filled up. */
static bool paint_nodes(app *a, const hud_placed *placed, size_t count, float scale)
{
    /* Each node is offered to every module, and only its owner draws it. */
    bool complete = true;
    paint_begin(a->paint, scale);
    for (size_t i = 0; i < count; i++) {
        paint_node(a->paint, placed, i);
        layout_draw(a->layout, a->store, a->paint, i);
        if (!widgets_draw(a->store, a->paint, a->text, placed[i], layout_line(a->layout)))
            complete = false;
        if (!primitives_draw(a->store, a->paint, a->text, placed[i]))
            complete = false;
        layout_draw_after(a->layout, a->paint, i);
    }
    return complete;
}

uint32_t *app_draw(app *a, hud_handle window, float scale, int width, int height, const hud_placed **placed,
                   size_t *node_count)
{
    *placed = layout_arrange(a->layout, a->store, a->text, scale, window, node_count);
    /* With the atlas full, the glyphs in the list may be from before the
       clear, so the whole list is painted again into an empty atlas. Then
       what fits is shown. */
    if (!paint_nodes(a, *placed, *node_count, scale)) {
        text_clear_atlas(a->text);
        paint_nodes(a, *placed, *node_count, scale);
    }
    size_t count;
    const hud_draw *list = paint_list(a->paint, &count);
    size_t clip_count;
    const hud_clip *clips = paint_clips(a->paint, &clip_count);
    text_atlas atlas = text_get_atlas(a->text);

    size_t pixel_count = (size_t)width * (size_t)height;
    uint32_t *pixels = hud_realloc(NULL, pixel_count, sizeof *pixels);
    for (size_t i = 0; i < pixel_count; i++)
        pixels[i] = 0xFFFFFFFF;
    software_draw(pixels, width, height, list, count, clips, atlas.pixels, atlas.width);
    return pixels;
}

/* Draws the window for the waiting snapshot request and returns the reply
   line, or an empty string if the picture cannot be encoded. */
static hud_str snapshot_reply(app *a, session_snapshot snapshot)
{
    const hud_placed *placed;
    size_t count;
    uint32_t *pixels = app_draw(a, snapshot.window, snapshot.scale, snapshot.width, snapshot.height, &placed, &count);
    size_t size;
    uint8_t *png = image_png(pixels, snapshot.width, snapshot.height, &size);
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
