#include "app.h"
#include "app_image.h"
#include "layout.h"
#include "paint.h"
#include "primitives.h"
#include "protocol.h"
#include "session.h"
#include "software.h"
#include "store.h"
#include "widgets.h"

#include <stdlib.h>

/* Reads and answers lines until the input ends. Returns NULL, or a description
   of what went wrong. */
static const char *serve(FILE *in, FILE *out, hud_session *session, protocol_input *input)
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
        if (!protocol_feed(input, (hud_str){chunk, len}))
            return "message from the host is too long";
        len = 0;

        hud_str line;
        while (protocol_next_line(input, &line)) {
            hud_str reply = session_receive(session, line);
            if (reply.len && (fwrite(reply.data, 1, reply.len, out) != reply.len || fflush(out) != 0))
                return "cannot write to the host";
        }
    }
}

/* The most pixels on a side of an image. */
enum { MAX_IMAGE_SIDE = 16384 };

/* The window's size along one side in pixels, rounded, at least 1. Above
   MAX_IMAGE_SIDE if it is too big. */
static int image_side(const hud_store *store, hud_handle window, uint16_t key, float scale)
{
    const hud_value *value = store_get(store, window, key);
    double side = (value && value->type == HUD_VALUE_NUMBER ? value->as.number : 0) * scale + 0.5;
    if (!(side < MAX_IMAGE_SIDE + 1))
        return MAX_IMAGE_SIDE + 1;
    return side < 1 ? 1 : (int)side;
}

/* Draws the one open window to an image file. Returns NULL, or a description
   of what went wrong. */
static const char *write_image(const hud_store *store, const char *path, float scale)
{
    hud_handle window = store_next_root(store, HUD_NO_HANDLE);
    if (!store_exists(store, window))
        return "cannot draw an image: no window is open";
    if (store_exists(store, store_next_root(store, window)))
        return "cannot draw an image: more than one window is open";
    int width = image_side(store, window, HUD_KEY_WIDTH, scale);
    int height = image_side(store, window, HUD_KEY_HEIGHT, scale);
    if (width > MAX_IMAGE_SIDE || height > MAX_IMAGE_SIDE)
        return "cannot draw an image: it would be over 16384 pixels on a side";

    /* Each node is offered to every module, and only its owner draws it. */
    hud_layout *layout = layout_new();
    hud_paint *paint = paint_new();
    size_t count;
    const hud_placed *placed = layout_arrange(layout, store, window, &count);
    paint_begin(paint, scale);
    for (size_t i = 0; i < count; i++) {
        layout_draw(store, paint, placed[i]);
        widgets_draw(store, paint, placed[i]);
        primitives_draw(store, paint, placed[i]);
    }
    const hud_draw *list = paint_list(paint, &count);

    size_t pixel_count = (size_t)width * (size_t)height;
    uint32_t *pixels = hud_realloc(NULL, pixel_count, sizeof *pixels);
    for (size_t i = 0; i < pixel_count; i++)
        pixels[i] = 0xFFFFFFFF;
    software_draw(pixels, width, height, list, count);
    bool ok = app_image_write(path, pixels, width, height);

    free(pixels);
    paint_free(paint);
    layout_free(layout);
    return ok ? NULL : "cannot write the image file";
}

int app_run(FILE *in, FILE *out, const char *image_path, float image_scale)
{
    hud_store *store = store_new();
    hud_session *session = session_new(store);
    protocol_input *input = protocol_input_new();

    const char *error = serve(in, out, session, input);
    if (!error && image_path)
        error = write_image(store, image_path, image_scale);
    if (error)
        fprintf(stderr, "hud: %s\n", error);

    protocol_input_free(input);
    session_free(session);
    store_free(store);
    return error != NULL;
}
