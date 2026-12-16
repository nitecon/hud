# hud
Fully isolated multi platform user interface to reduce the need for bindings on different languages.


See [docs/Architecture.md](docs/Architecture.md) for the design.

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

Windows are not shown on screen yet, but `hud` can draw one to an image file. With `--image FILE`, it serves the host as usual and, when the input ends, draws the open window to FILE as a BMP. `--scale N` draws it at a scale from 0.5 to 4, such as 1.5 for 150%:

```
printf '%s\n' \
  '{"jsonrpc":"2.0","id":1,"method":"hud.initialize","params":{"protocol":1,"app":{"id":"a","name":"A"}}}' \
  '{"jsonrpc":"2.0","id":2,"method":"window.open","params":{"window":"main","title":"M","width":320,"height":200}}' \
  '{"jsonrpc":"2.0","id":3,"method":"view.set","params":{"window":"main","root":{"type":"panel","background":"#CBD5E1","radius":8,"children":[{"type":"button","background":"#2563EB","radius":6}]}}}' \
  | build/release/hud --image window.bmp --scale 2
```

The image tests in `tests/images` work the same way. After a change that is meant to alter them, look at the new images and save them with `python tests/image_test.py --update build/release/hud`.
