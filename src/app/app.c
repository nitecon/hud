#include "app.h"
#include "image.h"
#include "layout.h"
#include "paint.h"
#include "primitives.h"
#include "protocol.h"
#include "session.h"
#include "software.h"
#include "store.h"
#include "widgets.h"

#include <stdlib.h>

/* Draws the window for the waiting snapshot request and returns the reply
   line, or an empty string if the picture cannot be encoded. */
static hud_str snapshot_reply(const hud_store *store, hud_session *session, session_snapshot snapshot)
{
    /* Each node is offered to every module, and only its owner draws it. */
    hud_layout *layout = layout_new();
    hud_paint *paint = paint_new();
    size_t count;
    const hud_placed *placed = layout_arrange(layout, store, snapshot.window, &count);
    paint_begin(paint, snapshot.scale);
    for (size_t i = 0; i < count; i++) {
        layout_draw(store, paint, placed[i]);
        widgets_draw(store, paint, placed[i]);
        primitives_draw(store, paint, placed[i]);
    }
    const hud_draw *list = paint_list(paint, &count);

    size_t pixel_count = (size_t)snapshot.width * (size_t)snapshot.height;
    uint32_t *pixels = hud_realloc(NULL, pixel_count, sizeof *pixels);
    for (size_t i = 0; i < pixel_count; i++)
        pixels[i] = 0xFFFFFFFF;
    software_draw(pixels, snapshot.width, snapshot.height, list, count);
    size_t size;
    uint8_t *png = image_png(pixels, snapshot.width, snapshot.height, &size);
    hud_str reply = png ? session_snapshot_reply(session, png, size) : (hud_str){"", 0};

    free(png);
    free(pixels);
    paint_free(paint);
    layout_free(layout);
    return reply;
}

/* Reads and answers lines until the input ends. Returns NULL, or a description
   of what went wrong. */
static const char *serve(FILE *in, FILE *out, const hud_store *store, hud_session *session,
                         protocol_input *input)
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
            session_snapshot snapshot;
            if (session_snapshot_pending(session, &snapshot)) {
                reply = snapshot_reply(store, session, snapshot);
                if (!reply.len)
                    return "cannot encode a snapshot";
            }
            if (reply.len && (fwrite(reply.data, 1, reply.len, out) != reply.len || fflush(out) != 0))
                return "cannot write to the host";
        }
    }
}

int app_run(FILE *in, FILE *out)
{
    hud_store *store = store_new();
    hud_session *session = session_new(store);
    protocol_input *input = protocol_input_new();

    const char *error = serve(in, out, store, session, input);
    if (error)
        fprintf(stderr, "hud: %s\n", error);

    protocol_input_free(input);
    session_free(session);
    store_free(store);
    return error != NULL;
}
