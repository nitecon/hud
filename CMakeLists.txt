cmake_minimum_required(VERSION 3.25)

# These must be set before project() to take effect.
set(CMAKE_OSX_DEPLOYMENT_TARGET 26.0)
set(CMAKE_OSX_ARCHITECTURES arm64)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(hud VERSION 0.1.0 LANGUAGES C)

# AppKit is used from Objective-C, in src/hal/macos only.
if(APPLE)
  enable_language(OBJC)
endif()

if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
  message(FATAL_ERROR "hud is built with Clang only. Use one of the CMake presets.")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Module boundaries: see docs/Architecture.md section 5.5.
set_property(GLOBAL PROPERTY GLOBAL_DEPENDS_NO_CYCLES ON)

option(HUD_SANITIZE "Build with the address and undefined-behaviour sanitizers" OFF)

# -ffp-contract=off keeps arm64 from fusing multiply-adds, so the software
# renderer gives the same pixels everywhere.
add_compile_options(-Wall -Wextra -Wshadow -Wconversion -ffp-contract=off)
if(HUD_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
  add_link_options(-fsanitize=address,undefined)
endif()

if(APPLE)
  add_link_options(-Wl,-no_warn_duplicate_libraries)
endif()

enable_testing()

# Declares the module in src/<path> and its test, tests/test_<name>.c, where
# the name is the last part of the path, as in hal/software. Every module may
# use base. Any other module it uses must be listed, and is linked PRIVATE so
# that its header does not become visible to others.
function(hud_module path)
  get_filename_component(name ${path} NAME)
  file(GLOB sources CONFIGURE_DEPENDS src/${path}/*.c src/${path}/*.m)
  add_library(${name} STATIC ${sources})
  target_include_directories(${name} PUBLIC src/${path})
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

# stb_image_write is vendored and unmodified, from
# https://github.com/nothings/stb at commit 6b5799bae8a1fe3792691ef4b72ae26434c3e799
# (v1.19). It is a single header, compiled into image.c and private to image. As
# a system header, our warnings do not apply to it.
hud_module(image)
target_include_directories(image SYSTEM PRIVATE third_party/stb)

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

hud_module(input store state)

hud_module(hal/software)
# sqrt is in the maths library there.
if(UNIX AND NOT APPLE)
  target_link_libraries(software PRIVATE m)
endif()

# The platform function table is a header only.
add_library(hal INTERFACE)
target_include_directories(hal INTERFACE src/hal)
target_link_libraries(hal INTERFACE base)

if(WIN32)
  hud_module(hal/win32 hal)
  target_link_libraries(win32 PRIVATE user32 gdi32)
  target_link_libraries(test_win32 PRIVATE user32 gdi32)
endif()

# libX11 is loaded at run time, so the build needs neither it nor its headers.
# The test skips when there is no display.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  hud_module(hal/linux hal)
  target_link_libraries(linux PRIVATE ${CMAKE_DL_LIBS})
  target_link_libraries(test_linux PRIVATE ${CMAKE_DL_LIBS})
  set_tests_properties(linux PROPERTIES SKIP_RETURN_CODE 77)
endif()

# The test drives the window as AppKit would, so it is Objective-C too. It is
# skipped where there is no window server.
if(APPLE)
  set_source_files_properties(tests/test_macos.c PROPERTIES LANGUAGE OBJC)
  hud_module(hal/macos hal)
  target_compile_options(macos PRIVATE -fobjc-arc)
  target_compile_options(test_macos PRIVATE -fobjc-arc)
  target_link_libraries(macos PRIVATE "-framework AppKit")
  target_link_libraries(test_macos PRIVATE "-framework AppKit")
  set_tests_properties(macos PROPERTIES SKIP_RETURN_CODE 77)
endif()

hud_module(app session protocol store layout widgets primitives paint software image input hal)

add_executable(hud src/main.c)
target_link_libraries(hud PRIVATE app hal)
if(WIN32)
  target_link_libraries(hud PRIVATE win32)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_libraries(hud PRIVATE linux)
elseif(APPLE)
  target_link_libraries(hud PRIVATE macos)
endif()
# The session and app tests compare the version in replies, so they need it too.
set_property(TARGET hud session test_session test_app APPEND PROPERTY
  COMPILE_DEFINITIONS HUD_VERSION="${PROJECT_VERSION}")
add_test(NAME version COMMAND hud --version)
set_tests_properties(version PROPERTIES
  PASS_REGULAR_EXPRESSION "^hud ${PROJECT_VERSION}[\r\n]+$")

# Wrong arguments are a usage error.
add_test(NAME usage COMMAND hud --frob)
set_tests_properties(usage PROPERTIES PASS_REGULAR_EXPRESSION "^usage: hud ")

# Runs the real executable over real pipes.
find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_test(NAME pipe COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tests/pipe_test.py $<TARGET_FILE:hud>)

# Draws recorded sessions and compares them with the saved images.
file(GLOB image_sessions CONFIGURE_DEPENDS tests/images/*.jsonl)
foreach(session_file ${image_sessions})
  get_filename_component(session ${session_file} NAME_WE)
  foreach(scale 1 1.25 1.5 2)
    add_test(NAME image_${session}@${scale}
      COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tests/image_test.py
              $<TARGET_FILE:hud> ${session} ${scale} ${CMAKE_BINARY_DIR}/images)
  endforeach()
endforeach()
