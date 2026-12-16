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

`hud` reads one JSON-RPC message per line from stdin and writes one reply per line to stdout. Nothing is drawn yet: it keeps the windows and views you describe, and answers questions about them. Pipe a few messages in:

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
