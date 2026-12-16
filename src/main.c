#include "app.h"

#ifdef _WIN32
#include "win32.h"
#define PLATFORM (&win32_platform)
#elif defined(__APPLE__)
#include "macos.h"
#define PLATFORM (&macos_platform)
#else
#include "linux.h"
#define PLATFORM (&linux_platform)
#endif

#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc == 1)
        return app_run(stdin, stdout, PLATFORM);

    if (argc == 2 && strcmp(argv[1], "--headless") == 0)
        return app_run(stdin, stdout, NULL);

    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        puts("hud " HUD_VERSION);
        return 0;
    }

    fputs("usage: hud [--version | --headless]\n", stderr);
    return 2;
}
