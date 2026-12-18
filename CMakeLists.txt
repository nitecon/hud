cmake_minimum_required(VERSION 3.25)

# These must be set before project() to take effect.
set(CMAKE_OSX_DEPLOYMENT_TARGET 26.0)
set(CMAKE_OSX_ARCHITECTURES arm64)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# HarfBuzz is C++. It is compiled by the same clang driver as the C code, which
# links no C++ runtime library, so hud needs none.
set(CMAKE_CXX_COMPILER "${CMAKE_C_COMPILER}")

project(hud VERSION 0.1.0 LANGUAGES C CXX)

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
hud_module(style store)

# stb_image_write is vendored and unmodified, from
# https://github.com/nothings/stb at commit 6b5799bae8a1fe3792691ef4b72ae26434c3e799
# (v1.19). It is a single header, compiled into image.c and private to image. As
# a system header, our warnings do not apply to it.
#
# PlutoSVG and PlutoVG are vendored, private to image, and keep only the files
# used here. As system headers, our warnings do not apply to them.
#   PlutoSVG 0.0.8, from https://github.com/sammycage/plutosvg/archive/refs/tags/v0.0.8.tar.gz
#     (commit fd8a080b3d0bccc41f1ae708d3785e7f08398a58,
#     sha256 49d5cfe772d3aa10cd4879f2f6e189f5083c08e4c8ea01bf3d5b87c97dfca7d2).
#   PlutoVG 1.3.3, from https://github.com/sammycage/plutovg/archive/refs/tags/v1.3.3.tar.gz
#     (commit bbd91f0d06a71491691b36330f29dffa4af87ccf,
#     sha256 2b0d17a6e016f47b86f9c00e2cb82600041b1ea1f7d2a00c2d46ae542cbfed3c).
# PlutoSVG draws an <image> only from PNG or JPEG data in the SVG. stb_image,
# inside PlutoVG, is built here with every format turned off, so it decodes
# none and such images are left out. PlutoVG's text is not used by PlutoSVG,
# and is built without its search of font folders.
#
# Both are patched so that a hostile file ends in a bounded time and memory,
# and converts no float out of range. Each change is marked "hud:":
#   plutosvg.c: one count of the work of a load or a drawing, of up to
#     100,000,000 steps: an element drawn, an attribute, parent or child
#     passed, a byte of a value read, a collision in the table of ids, 256
#     pixels of a shape's bounds, or a piece of a dashed line. Past it a load
#     fails and a drawing leaves out the rest. A <use> of itself or of an
#     element above it is left out, as the parent it gives that element would
#     make the parents a loop, and a <use> counts as a level of the 256 of
#     nesting drawn. The current colour is found in one walk up the parents.
#   plutovg-path.c and plutovg.h: a dashed path is cut into at most 100,000
#     pieces, and is solid from there, or from a dash too short to move on.
#     A path is flattened into about 1,000,000 lines at most; past that each
#     curve left is one line. An arc whose size gives NaN or a division by
#     zero is a line.
#   plutovg-rasterize.c: points are kept within 2^20 pixels either way, NaN is
#     0, a stroke is at most 16,384 pixels wide, and its miter limit from 1 to
#     64, so the stroker and rasterizer stay within their integer ranges.
#   plutovg-ft-raster.c: its coordinates and areas are 64-bit on every
#     platform, where long has 32 bits on Windows.
#   plutovg-blend.c: gradient positions are converted to int within range,
#     and so are colours between stops too close to tell apart.
#   plutovg-ft-stroker.c: no memcpy from NULL when there are no points.
add_library(plutovg STATIC
  third_party/plutovg/source/plutovg-blend.c
  third_party/plutovg/source/plutovg-canvas.c
  third_party/plutovg/source/plutovg-font.c
  third_party/plutovg/source/plutovg-matrix.c
  third_party/plutovg/source/plutovg-paint.c
  third_party/plutovg/source/plutovg-path.c
  third_party/plutovg/source/plutovg-rasterize.c
  third_party/plutovg/source/plutovg-surface.c
  third_party/plutovg/source/plutovg-ft-math.c
  third_party/plutovg/source/plutovg-ft-raster.c
  third_party/plutovg/source/plutovg-ft-stroker.c)
target_include_directories(plutovg SYSTEM PUBLIC third_party/plutovg/include)
target_compile_definitions(plutovg PUBLIC PLUTOVG_BUILD_STATIC PRIVATE PLUTOVG_BUILD
  PLUTOVG_DISABLE_FONT_FACE_CACHE_LOAD
  STBI_NO_JPEG STBI_NO_PNG STBI_NO_BMP STBI_NO_PSD STBI_NO_TGA STBI_NO_GIF
  STBI_NO_HDR STBI_NO_PIC STBI_NO_PNM)
target_compile_options(plutovg PRIVATE -w)

add_library(plutosvg STATIC third_party/plutosvg/source/plutosvg.c)
target_include_directories(plutosvg SYSTEM PUBLIC third_party/plutosvg/source)
target_compile_definitions(plutosvg PUBLIC PLUTOSVG_BUILD_STATIC PRIVATE PLUTOSVG_BUILD)
target_compile_options(plutosvg PRIVATE -w)
target_link_libraries(plutosvg PUBLIC plutovg)
if(UNIX AND NOT APPLE)
  target_link_libraries(plutovg PRIVATE m)
  target_link_libraries(plutosvg PRIVATE m)
endif()

hud_module(image)
target_include_directories(image SYSTEM PRIVATE third_party/stb)
target_link_libraries(image PRIVATE plutosvg)

# The built-in icons: tools/icons.py turns the list and the Tabler files into
# the data that icons.c includes. Tabler Icons 3.59.0 (MIT), the selected files
# unmodified, from https://github.com/tabler/tabler-icons/archive/refs/tags/v3.59.0.tar.gz
# (sha256 b417fdb9b4b3dd75625a208138c8f240be1e83dd336ffb40e608dc6592193f4a).
find_package(Python3 COMPONENTS Interpreter REQUIRED)
file(GLOB tabler_icons CONFIGURE_DEPENDS third_party/tabler/outline/*.svg third_party/tabler/filled/*.svg)
set(icons_data ${CMAKE_BINARY_DIR}/icons/icons_data.h)
add_custom_command(OUTPUT ${icons_data}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/icons
  COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/icons.py c ${icons_data}
  DEPENDS ${CMAKE_SOURCE_DIR}/tools/icons.py ${CMAKE_SOURCE_DIR}/src/image/icons.txt ${tabler_icons}
  COMMENT "Embedding the built-in icons")
add_custom_target(icons_data DEPENDS ${icons_data})
add_dependencies(image icons_data)
target_include_directories(image PRIVATE ${CMAKE_BINARY_DIR}/icons)
# The image test draws every icon in the table, by name, and hostile SVGs up
# to the bound on their work, which takes seconds with the sanitizers.
set_tests_properties(image PROPERTIES TIMEOUT 300)
add_dependencies(test_image icons_data)
target_include_directories(test_image PRIVATE ${CMAKE_BINARY_DIR}/icons)
# The test includes icons.c, to reach its table, and so links only base.
add_executable(test_icons tests/test_icons.c)
target_include_directories(test_icons PRIVATE src/image ${CMAKE_BINARY_DIR}/icons)
target_link_libraries(test_icons PRIVATE base)
add_dependencies(test_icons icons_data)
add_test(NAME icons COMMAND test_icons)
add_test(NAME icons_docs COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/icons.py check)

# yyjson is private to protocol, so it is not passed to hud_module.
hud_module(protocol)
target_link_libraries(protocol PRIVATE yyjson)

# FreeType, HarfBuzz and the fonts are vendored and unmodified, private to
# text, and keep only the files used here. As system headers, our warnings do
# not apply to them.
#   FreeType 2.15.0, from https://download.savannah.gnu.org/releases/freetype/freetype-2.15.0.tar.xz
#     (sha256 93cd47eb719c325107f2d3cf087d06299e944c3b48a40b55537302304dea1dd5,
#     signed by key E3067470 7856409F F1948010 BE6C3AAC 63AD8E3F).
#   HarfBuzz 15.2.0, from https://github.com/harfbuzz/harfbuzz/releases/download/15.2.0/harfbuzz-15.2.0.tar.xz
#     (sha256 e2ec49090744383cdbe7df808c1cedaafba06a97be8dc4211fe546ba585f12cb).
#   Inter 4.1, extras/ttf/Inter-Regular.ttf and LICENSE.txt from
#     https://github.com/rsms/inter/releases/download/v4.1/Inter-4.1.zip
#     (sha256 9883fdd4a49d4fb66bd8177ba6625ef9a64aa45899767dde3d36aa425756b11e).
#   JetBrains Mono 2.304, fonts/ttf/JetBrainsMono-Regular.ttf and OFL.txt from
#     https://github.com/JetBrains/JetBrainsMono/releases/download/v2.304/JetBrainsMono-2.304.zip
#     (sha256 6f6376c6ed2960ea8a963cd7387ec9d76e3f629125bc33d1fdcd7eb7012f7bbf).
# FreeType loads TrueType outlines and draws them in greyscale, and nothing
# else: src/text/ft_options.h and ft_modules.h turn the rest off.
add_library(freetype STATIC
  third_party/freetype/src/base/ftbase.c
  third_party/freetype/src/base/ftdebug.c
  third_party/freetype/src/base/ftinit.c
  third_party/freetype/src/base/ftsystem.c
  third_party/freetype/src/sfnt/sfnt.c
  third_party/freetype/src/smooth/smooth.c
  third_party/freetype/src/truetype/truetype.c)
target_include_directories(freetype SYSTEM PUBLIC third_party/freetype/include)
target_include_directories(freetype PRIVATE src/text)
target_compile_definitions(freetype
  PUBLIC "FT_CONFIG_OPTIONS_H=<ft_options.h>" "FT_CONFIG_MODULES_H=<ft_modules.h>"
  PRIVATE FT2_BUILD_LIBRARY)
target_compile_options(freetype PRIVATE -w)

# HarfBuzz is built from its single combined source, with its own font
# functions, so it does not use FreeType. It needs no C++ runtime without
# exceptions, RTTI and thread-safe statics. Like FreeType, it reads no settings
# from the environment.
add_library(harfbuzz STATIC third_party/harfbuzz/src/harfbuzz.cc)
target_include_directories(harfbuzz SYSTEM PUBLIC third_party/harfbuzz/src)
set_target_properties(harfbuzz PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_compile_options(harfbuzz PRIVATE -w -fno-exceptions -fno-rtti -fno-threadsafe-statics)
target_compile_definitions(harfbuzz PRIVATE HB_NO_GETENV)
if(WIN32)
  # Microsoft's C++ headers refuse any Clang older than the one they ship with.
  # HarfBuzz needs only their basic parts, which work with older ones.
  target_compile_definitions(harfbuzz PRIVATE _ALLOW_COMPILER_AND_STL_VERSION_MISMATCH)
else()
  target_compile_definitions(harfbuzz PRIVATE HAVE_PTHREAD)
endif()

hud_module(text)
target_link_libraries(text PRIVATE freetype harfbuzz)
# Both use the maths library, which is separate there.
if(UNIX AND NOT APPLE)
  target_link_libraries(harfbuzz PRIVATE m)
  target_link_libraries(text PRIVATE m)
endif()
# The fonts are copied in by the assembler, so the build must be told about them.
set(inter_font ${CMAKE_SOURCE_DIR}/third_party/inter/Inter-Regular.ttf)
set(mono_font ${CMAKE_SOURCE_DIR}/third_party/jetbrains-mono/JetBrainsMono-Regular.ttf)
set_source_files_properties(src/text/font.c PROPERTIES
  COMPILE_DEFINITIONS "TEXT_INTER_PATH=\"${inter_font}\";TEXT_MONO_PATH=\"${mono_font}\""
  OBJECT_DEPENDS "${inter_font};${mono_font}")

hud_module(paint text image)
hud_module(primitives paint store style text image)
hud_module(widgets primitives store state style)
hud_module(layout widgets primitives store style)
# These tests read the draw list that their module fills through primitives,
# and the layout test measures text with an engine of its own.
target_link_libraries(test_widgets PRIVATE paint text image)
target_link_libraries(test_layout PRIVATE paint text image)
hud_module(session layout widgets primitives protocol store state style)
# The distances of context.near use the maths library.
if(UNIX AND NOT APPLE)
  target_link_libraries(session PRIVATE m)
endif()
# hud's own style sheet is copied in by the assembler, as the font is.
set(hud_sheet ${CMAKE_SOURCE_DIR}/assets/hud.json)
set_source_files_properties(src/session/session_sheet.c PROPERTIES
  COMPILE_DEFINITIONS SESSION_SHEET_PATH="${hud_sheet}"
  OBJECT_DEPENDS ${hud_sheet})
# Its text must be readable on what it is drawn on, in both themes.
add_test(NAME hud_sheet COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tests/sheet_test.py)

hud_module(input store state)
hud_module(animation)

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
  target_link_libraries(win32 PRIVATE user32 gdi32 shell32 dwmapi ole32 uuid)
  target_link_libraries(test_win32 PRIVATE user32 gdi32 shell32 dwmapi ole32 uuid)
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
  target_link_libraries(macos PRIVATE "-framework AppKit" "-framework QuartzCore")
  target_link_libraries(test_macos PRIVATE "-framework AppKit" "-framework QuartzCore")
  set_tests_properties(macos PROPERTIES SKIP_RETURN_CODE 77)
endif()

hud_module(app session protocol store state style layout widgets primitives paint text software image input animation hal)

add_executable(hud src/main.c)
target_link_libraries(hud PRIVATE app hal)
if(WIN32)
  target_link_libraries(hud PRIVATE win32)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_libraries(hud PRIVATE linux)
elseif(APPLE)
  target_link_libraries(hud PRIVATE macos)
endif()
# The app test writes the files it loads in the build folder.
target_compile_definitions(test_app PRIVATE HUD_TEST_DIR="${CMAKE_BINARY_DIR}")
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
add_test(NAME pipe COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tests/pipe_test.py $<TARGET_FILE:hud>)

# Runs the examples' hosts against the real executable.
add_test(NAME examples COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tests/example_test.py $<TARGET_FILE:hud>)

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
