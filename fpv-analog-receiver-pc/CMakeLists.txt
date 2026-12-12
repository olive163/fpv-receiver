# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.25)
project(fpv_analog_receiver VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(FPV_ENABLE_SDR     "Build the RTL-SDR I/Q source (needs the vcpkg 'sdr' feature)" OFF)
option(FPV_ENABLE_TESTS   "Build unit tests" ON)
option(FPV_USE_GTEST      "Prefer GoogleTest when available (else bundled mini-harness)" ON)
option(FPV_HEADLESS       "Build a console/mock-only binary even on Windows" OFF)

if(WIN32)
  # Static CRT: the portable zip needs no vcredist and no installer.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "" FORCE)
endif()

if(MSVC)
  add_compile_options(/W4 /permissive- /utf-8 /EHsc /MP /Zc:__cplusplus /GL)
  add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE
                          _CRT_SECURE_NO_WARNINGS _WINSOCK_DEPRECATED_NO_WARNINGS)
  add_link_options(/LTCG /OPT:REF /OPT:ICF)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(Threads REQUIRED)

# ---------------------------------------------------------------------------
# Sources that compile on every OS. This is the part CI unit-tests on Linux too.
# ---------------------------------------------------------------------------
set(FPV_CORE_SRC
  src/core/types.cpp
  src/core/frame_format.cpp
  src/core/frame_converter.cpp
  src/core/frame_queue.cpp
  src/core/settings.cpp
  src/core/i18n.cpp
  src/core/log.cpp
  src/core/source_selector.cpp
  src/core/hotkeys.cpp
  src/core/cli.cpp
  src/core/paths.cpp
  src/capture/mock_source.cpp
  src/video/screenshot.cpp
  src/video/recorder_null.cpp
  src/video/decoder_null.cpp
  src/render/renderer_null.cpp
  src/platform/mock_window.cpp
  src/platform/services_mock.cpp
  src/ui/ui_console.cpp
  src/sdr/demod/fft.cpp
  src/sdr/demod/demod_pipeline.cpp
  src/app/application.cpp
)

# ---------------------------------------------------------------------------
# Windows-only: Media Foundation, DirectShow, D3D11, WIC, WASAPI, SetupAPI.
# ---------------------------------------------------------------------------
set(FPV_WIN_SRC
  src/platform/services_win.cpp
  src/platform/win32_window.cpp
  src/capture/capture_util_win.cpp
  src/capture/enumerator_win.cpp
  src/capture/mf_source.cpp
  src/capture/dshow_source.cpp
  src/video/decoder_wic.cpp
  src/video/recorder_mf.cpp
  src/video/audio_wasapi.cpp
  src/render/renderer_d3d11.cpp
  src/ui/ui_imgui.cpp
  src/sdr/sdr_enumerator_win.cpp
  src/sdr/rtl_sdr_source.cpp
)

add_library(fpv_lib STATIC ${FPV_CORE_SRC})
target_include_directories(fpv_lib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
                                  PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
                                          "${CMAKE_CURRENT_SOURCE_DIR}/native")
target_link_libraries(fpv_lib PUBLIC Threads::Threads)

if(FPV_HEADLESS)
  target_compile_definitions(fpv_lib PUBLIC FPV_HEADLESS=1)
endif()

if(WIN32)
  # OS import libraries only: nothing here ships as a DLL in the portable zip.
  target_link_libraries(fpv_lib PUBLIC
    mfplat mf mfuuid mfreadwrite strmiids quartz d3d11 dxgi
    ole32 oleaut32 uuid windowscodecs setupapi shell32 shlwapi
    comctl32 advapi32 user32 gdi32 propsys mmdevapi comdlg32
    dwmapi d3dcompiler)
endif()

if(WIN32 AND NOT FPV_HEADLESS)
  target_sources(fpv_lib PRIVATE ${FPV_WIN_SRC})

  find_package(imgui CONFIG REQUIRED)
  target_link_libraries(fpv_lib PUBLIC imgui::imgui)

  if(FPV_ENABLE_SDR)
    find_package(rtlsdr CONFIG QUIET)
    if(TARGET rtlsdr::rtlsdr_static)
      target_link_libraries(fpv_lib PRIVATE rtlsdr::rtlsdr_static)
      set(FPV_RTLSDR_FOUND TRUE)
    elseif(TARGET rtlsdr::rtlsdr)
      target_link_libraries(fpv_lib PRIVATE rtlsdr::rtlsdr)
      set(FPV_RTLSDR_FOUND TRUE)
    else()
      find_library(FPV_RTLSDR_LIB NAMES rtlsdr rtlsdr_static)
      find_path(FPV_RTLSDR_INC NAMES rtl-sdr.h)
      if(FPV_RTLSDR_LIB AND FPV_RTLSDR_INC)
        target_include_directories(fpv_lib PRIVATE "${FPV_RTLSDR_INC}")
        target_link_libraries(fpv_lib PRIVATE "${FPV_RTLSDR_LIB}")
        set(FPV_RTLSDR_FOUND TRUE)
      endif()
    endif()

    if(FPV_RTLSDR_FOUND)
      target_compile_definitions(fpv_lib PRIVATE FPV_HAVE_RTLSDR=1 FPV_SDR_BUILD=1)
      message(STATUS "FPV: RTL-SDR streaming ENABLED (librtlsdr 2.0.2)")
    else()
      target_compile_definitions(fpv_lib PRIVATE FPV_SDR_BUILD=1)
      message(WARNING "FPV: librtlsdr not found - device detection only, no I/Q streaming")
    endif()
  endif()
endif()

if(WIN32 AND NOT FPV_HEADLESS)
  add_executable(fpv-analog-receiver WIN32 src/main.cpp)
else()
  add_executable(fpv-analog-receiver src/main.cpp)
endif()
target_link_libraries(fpv-analog-receiver PRIVATE fpv_lib)
set_target_properties(fpv-analog-receiver PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
  OUTPUT_NAME "fpv-analog-receiver")

# ---------------------------------------------------------------------------
# Tests: GoogleTest on Windows (vcpkg), bundled 80-line harness otherwise.
# ---------------------------------------------------------------------------
if(FPV_ENABLE_TESTS)
  enable_testing()
  file(GLOB FPV_TEST_SRC "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_*.cpp")
  add_executable(fpv_tests ${FPV_TEST_SRC})
  target_include_directories(fpv_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests")
  target_link_libraries(fpv_tests PRIVATE fpv_lib)

  set(FPV_HAVE_GTEST FALSE)
  if(FPV_USE_GTEST)
    find_package(GTest CONFIG QUIET)
    if(GTest_FOUND)
      set(FPV_HAVE_GTEST TRUE)
      target_compile_definitions(fpv_tests PRIVATE FPV_HAVE_GTEST=1)
      target_link_libraries(fpv_tests PRIVATE GTest::gtest_main)
    endif()
  endif()
  if(NOT FPV_HAVE_GTEST)
    target_sources(fpv_tests PRIVATE tests/test_main.cpp)
  endif()

  add_test(NAME fpv_unit_tests COMMAND fpv_tests)
  set_tests_properties(fpv_unit_tests PROPERTIES TIMEOUT 60)
endif()

message(STATUS "FPV: platform=${CMAKE_SYSTEM_NAME} sdr=${FPV_ENABLE_SDR} tests=${FPV_ENABLE_TESTS}")
