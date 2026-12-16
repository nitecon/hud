cmake_minimum_required(VERSION 3.25)

# These must be set before project() to take effect.
set(CMAKE_OSX_DEPLOYMENT_TARGET 26.0)
set(CMAKE_OSX_ARCHITECTURES arm64)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(hud VERSION 0.1.0 LANGUAGES C)

if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
  message(FATAL_ERROR "hud is built with Clang only. Use one of the CMake presets.")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Module boundaries: see docs/Architecture.md section 5.5.
set_property(GLOBAL PROPERTY GLOBAL_DEPENDS_NO_CYCLES ON)

option(HUD_SANITIZE "Build with the address and undefined-behaviour sanitizers" OFF)

add_compile_options(-Wall -Wextra -Wshadow -Wconversion)
if(HUD_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
  add_link_options(-fsanitize=address,undefined)
endif()

if(APPLE)
  add_link_options(-Wl,-no_warn_duplicate_libraries)
endif()

enable_testing()

# Declares the module in src/<name> and its test, tests/test_<name>.c. Every
# module may use base. Any other module it uses must be listed, and is linked
# PRIVATE so that its header does not become visible to others.
function(hud_module name)
  file(GLOB sources CONFIGURE_DEPENDS src/${name}/*.c)
  add_library(${name} STATIC ${sources})
  target_include_directories(${name} PUBLIC src/${name})
  if(NOT name STREQUAL "base")
    target_link_libraries(${name} PUBLIC base)
  endif()
  target_link_libraries(${name} PRIVATE ${ARGN})

  add_executable(test_${name} tests/test_${name}.c)
  target_link_libraries(test_${name} PRIVATE ${name} ${ARGN})
  add_test(NAME ${name} COMMAND test_${name})
endfunction()

# yyjson is vendored and unmodified, so our warnings do not apply to it. Only
# the reader and writer are used. The depth limit makes the reader reject
# nesting deeper than 256 levels.
add_library(yyjson STATIC third_party/yyjson/yyjson.c)
target_include_directories(yyjson SYSTEM PUBLIC third_party/yyjson)
target_compile_definitions(yyjson PUBLIC
  YYJSON_DISABLE_INCR_READER=1
  YYJSON_DISABLE_FILE=1
  YYJSON_DISABLE_UTILS=1
  YYJSON_DISABLE_NON_STANDARD=1
  YYJSON_READER_DEPTH_LIMIT=256)
target_compile_options(yyjson PRIVATE -w)

hud_module(base)
hud_module(state)
hud_module(store)

# yyjson is private to protocol, so it is not passed to hud_module.
hud_module(protocol)
target_link_libraries(protocol PRIVATE yyjson)

hud_module(paint)
hud_module(primitives paint store)
hud_module(widgets primitives store)
hud_module(layout primitives store)
# These tests read the draw list that their module fills through primitives.
target_link_libraries(test_widgets PRIVATE paint)
target_link_libraries(test_layout PRIVATE paint)
hud_module(session layout widgets primitives protocol store state)

hud_module(app session protocol store)

add_executable(hud src/main.c)
target_link_libraries(hud PRIVATE app)
# The session and app tests compare the version in replies, so they need it too.
set_property(TARGET hud session test_session test_app APPEND PROPERTY
  COMPILE_DEFINITIONS HUD_VERSION="${PROJECT_VERSION}")
add_test(NAME version COMMAND hud --version)
set_tests_properties(version PROPERTIES
  PASS_REGULAR_EXPRESSION "^hud ${PROJECT_VERSION}[\r\n]+$")

# Runs the real executable over real pipes.
find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_test(NAME pipe COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tests/pipe_test.py $<TARGET_FILE:hud>)
