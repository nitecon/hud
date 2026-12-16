#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Reads a scale from 0.5 to 4. Returns 0 if the text is not one. */
static float read_scale(const char *text)
{
    char *end;
    double scale = strtod(text, &end);
    return end != text && *end == 0 && scale >= 0.5 && scale <= 4 ? (float)scale : 0;
}

int main(int argc, char **argv)
{
    if (argc == 1)
        return app_run(stdin, stdout, NULL, 1);

    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        puts("hud " HUD_VERSION);
        return 0;
    }

    if ((argc == 3 || argc == 5) && strcmp(argv[1], "--image") == 0) {
        float scale = argc == 3 ? 1 : strcmp(argv[3], "--scale") == 0 ? read_scale(argv[4]) : 0;
        if (scale > 0)
            return app_run(stdin, stdout, argv[2], scale);
    }

    fputs("usage: hud [--version | --image FILE [--scale N]]\n", stderr);
    return 2;
}
