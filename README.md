# hud
Fully isolated multi platform user interface to reduce the need for bindings on different languages.


See [docs/Architecture.md](docs/Architecture.md) for the design.

See [docs/Icons.md](docs/Icons.md) for the built-in icons and how to use them.

## Building

Requires Clang, CMake 3.25+, Ninja and Python 3 (for one test).

```
cmake --preset release
cmake --build --preset release
ctest --preset release
```

Use the `debug` preset for development, or `sanitize` on Linux and macOS to add memory and undefined-behaviour checks.

On Windows, Visual Studio 2022 includes Clang, CMake and Ninja if the "C++ Clang Compiler for Windows" component is installed. Make sure its `Llvm\x64\bin`, `CMake\bin` and `Ninja` folders are on your `PATH`.

## Try it

`hud` reads one JSON-RPC message per line from stdin and writes one reply per line to stdout. It keeps the windows and views you describe, and answers questions about them. Pipe a few messages in:

```
printf '%s\n' \
  '{"jsonrpc":"2.0","id":1,"method":"hud.initialize","params":{"protocol":1,"app":{"id":"a","name":"A"}}}' \
  '{"jsonrpc":"2.0","id":2,"method":"window.open","params":{"window":"main","title":"M","width":480,"height":320}}' \
  '{"jsonrpc":"2.0","id":3,"method":"state.get","params":{"window":"main"}}' | build/release/hud
```

The replies:

```
{"jsonrpc":"2.0","id":1,"result":{"protocol":1,"version":"0.1.0"}}
{"jsonrpc":"2.0","id":2,"result":{"revision":4}}
{"jsonrpc":"2.0","id":3,"result":{"revision":4,"window":{"width":480,"height":320}}}
```

Or run `hud` with no arguments and paste lines in by hand. It stops when its input ends.

`window.open` opens a real window that follows the display's scale. Linux uses X11, which Wayland desktops also run through XWayland. Clicking a button that lists `"on":["click"]` sends `{"jsonrpc":"2.0","method":"event","params":{"window":"main","revision":14,"node":"save","type":"click"}}`, and closing a window sends a `close_requested` event: hud leaves it open, and the host decides. Run `hud --headless` to open no windows on any platform, as the tests do.

`window.snapshot` returns a picture of a window, with or without a display. The reply holds a PNG in base64, drawn at a scale from 0.5 to 4 (1 if not given), and its size in pixels:

```
printf '%s\n' \
  '{"jsonrpc":"2.0","id":1,"method":"hud.initialize","params":{"protocol":1,"app":{"id":"a","name":"A"}}}' \
  '{"jsonrpc":"2.0","id":2,"method":"window.open","params":{"window":"main","title":"M","width":320,"height":200}}' \
  '{"jsonrpc":"2.0","id":3,"method":"view.set","params":{"window":"main","root":{"type":"panel","background":"#CBD5E1","radius":8,"children":[{"type":"button","background":"#2563EB","radius":6,"children":[{"type":"text","text":"Save","color":"#FFFFFF"}]}]}}}' \
  '{"jsonrpc":"2.0","id":4,"method":"window.snapshot","params":{"window":"main","scale":2}}' | build/release/hud --headless
```

The last reply is `{"jsonrpc":"2.0","id":4,"result":{"revision":13,"width":640,"height":400,"png":"iVBORw0KGgo..."}}`.

The image tests in `tests/images` work the same way. After a change that is meant to alter them, look at the new images and save them with `python tests/image_test.py --update build/release/hud`.

## Third-party code

hud includes the following, each under its own licence in `third_party/`:

- **FreeType**, under the FreeType License (`third_party/freetype/docs/FTL.TXT`). Portions of this software are copyright © 2026 The FreeType Project (https://freetype.org). All rights reserved.
- **HarfBuzz**, under the "Old MIT" licence (`third_party/harfbuzz/COPYING`).
- **Inter**, the default font, under the SIL Open Font License 1.1 (`third_party/inter/LICENSE.txt`). Copyright © 2016 The Inter Project Authors.
- **JetBrains Mono**, the fixed-width font, under the SIL Open Font License 1.1 (`third_party/jetbrains-mono/OFL.txt`). Copyright 2020 The JetBrains Mono Project Authors.
