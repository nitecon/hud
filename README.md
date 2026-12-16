# hud
Fully isolated multi platform user interface to reduce the need for bindings on different languages.


See [docs/Architecture.md](docs/Architecture.md) for the design.

## Building

Requires Clang, CMake 3.25+ and Ninja.

```
cmake --preset release
cmake --build --preset release
ctest --preset release
```

Use the `debug` preset for development, or `sanitize` on Linux and macOS to add memory and undefined-behaviour checks.

On Windows, Visual Studio 2022 includes all three tools if the "C++ Clang Compiler for Windows" component is installed. Make sure its `Llvm\x64\bin`, `CMake\bin` and `Ninja` folders are on your `PATH`.
