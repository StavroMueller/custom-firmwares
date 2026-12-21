cmake_minimum_required(VERSION 3.20)
project(nib LANGUAGES CXX)

# Desktop:  cmake -B build && cmake --build build && ctest --test-dir build
# Device:   scripts/build-device.sh  (ferrari SDK; turns NIB_DEVICE on)
option(NIB_DEVICE "Build the Paper Pro display backend and nib-scribble (needs the ferrari SDK)" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
add_compile_options(-Wall -Wextra -Wpedantic -Wshadow)

# --- core: portable, no I/O beyond files --------------------------------------
add_library(nib_core STATIC
  src/gfx/canvas.cpp
  src/gfx/png.cpp
  src/hal/display.cpp
  src/hal/evdev_decoder.cpp
  src/trace/trace.cpp
  src/ink/pen.cpp
  src/ink/compositor.cpp
  src/ink/ink_session.cpp
)
target_include_directories(nib_core PUBLIC src ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(nib-replay apps/nib_replay.cpp)
target_link_libraries(nib-replay PRIVATE nib_core)

# --- Linux evdev: the tablet, or any Linux machine ----------------------------
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_library(nib_evdev STATIC src/hal/evdev_input.cpp)
  target_link_libraries(nib_evdev PUBLIC nib_core)

  add_executable(nib-record apps/nib_record.cpp)
  target_link_libraries(nib-record PRIVATE nib_evdev)
endif()

# --- desktop window -----------------------------------------------------------
if(NOT NIB_DEVICE)
  find_package(SDL2 QUIET)
  if(SDL2_FOUND)
    add_library(nib_sdl STATIC src/hal/sdl_display.cpp)
    target_link_libraries(nib_sdl PUBLIC nib_core SDL2::SDL2)

    add_executable(nib-draw apps/nib_draw.cpp)
    target_link_libraries(nib-draw PRIVATE nib_sdl)

    target_link_libraries(nib-replay PRIVATE nib_sdl)
    target_compile_definitions(nib-replay PRIVATE NIB_HAVE_SDL)
  else()
    message(STATUS "SDL2 not found: building without nib-draw and nib-replay --window")
  endif()
endif()

# --- the tablet's panel ---------------------------------------------------------
if(NIB_DEVICE)
  find_package(Qt6 REQUIRED COMPONENTS Core Gui)

  # reMarkable's display engine. Linked only to sit in DT_NEEDED (its entry points
  # are found with dlsym); at run time the device's own copy is used via RPATH.
  set(NIB_EPAPER_DIR "/usr/lib/plugins/scenegraph")
  find_library(QSGEPAPER qsgepaper PATHS "${CMAKE_SYSROOT}${NIB_EPAPER_DIR}" NO_DEFAULT_PATH REQUIRED)

  add_library(nib_epfb STATIC src/hal/epfb_display.cpp)
  target_link_libraries(nib_epfb PUBLIC nib_core Qt6::Core Qt6::Gui ${CMAKE_DL_LIBS})

  add_executable(nib-scribble apps/nib_scribble.cpp)
  target_link_libraries(nib-scribble PRIVATE nib_epfb nib_evdev
    # Keep libqsgepaper loaded even though nothing references it at link time
    # (quill PR #5 found --as-needed silently drops it).
    -Wl,--no-as-needed ${QSGEPAPER} -Wl,--as-needed)
  # The engine must bind its QImage constructor calls to our observers.
  target_link_options(nib-scribble PRIVATE
    "LINKER:--export-dynamic-symbol=_ZN6QImageC1EPhiixNS_6FormatEPFvPvES2_"
    "LINKER:--export-dynamic-symbol=_ZN6QImageC2EPhiixNS_6FormatEPFvPvES2_")
  set_target_properties(nib-scribble PROPERTIES
    BUILD_RPATH "${NIB_EPAPER_DIR}"
    INSTALL_RPATH "${NIB_EPAPER_DIR}"
    SKIP_BUILD_RPATH OFF
    BUILD_WITH_INSTALL_RPATH ON)
endif()

# --- tests ------------------------------------------------------------------------
if(NOT NIB_DEVICE)
  enable_testing()

  find_path(DOCTEST_INCLUDE_DIR doctest/doctest.h)
  if(DOCTEST_INCLUDE_DIR)
    add_executable(nib-tests
      tests/main.cpp
      tests/test_geometry.cpp
      tests/test_evdev_decoder.cpp
      tests/test_trace.cpp
      tests/test_ink.cpp
      tests/test_png.cpp)
    target_include_directories(nib-tests PRIVATE ${DOCTEST_INCLUDE_DIR})
    target_link_libraries(nib-tests PRIVATE nib_core)
    add_test(NAME nib-tests COMMAND nib-tests)
  else()
    message(STATUS "doctest not found: unit tests not built (apt install doctest-dev / brew install doctest)")
  endif()

  # End to end: a trace written by the Python generator (an independent
  # implementation of the format) through the C++ reader, decoder and ink path.
  add_test(NAME replay-demo-trace
    COMMAND nib-replay ${CMAKE_CURRENT_SOURCE_DIR}/traces/demo.nibtrace --png ${CMAKE_CURRENT_BINARY_DIR}/demo.png)
  set_tests_properties(replay-demo-trace PROPERTIES PASS_REGULAR_EXPRESSION "strokes 10,")
endif()
