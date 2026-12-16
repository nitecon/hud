#include "app.h"
#include "protocol.h"
#include "session.h"
#include "store.h"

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

int app_run(FILE *in, FILE *out)
{
    hud_store *store = store_new();
    hud_session *session = session_new(store);
    protocol_input *input = protocol_input_new();

    const char *error = serve(in, out, session, input);
    if (error)
        fprintf(stderr, "hud: %s\n", error);

    protocol_input_free(input);
    session_free(session);
    store_free(store);
    return error != NULL;
}
