cmake_minimum_required(VERSION 3.16)
project(CoGemPro VERSION 1.5.0.1 LANGUAGES CXX)
if(APPLE)
  enable_language(OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
endif()
if(APPLE)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
endif()

# Path to a checkout of https://github.com/AcademySoftwareFoundation/openfx
set(OFX_SDK_DIR "" CACHE PATH "OpenFX SDK checkout")
if(NOT EXISTS "${OFX_SDK_DIR}/include/ofxCore.h")
  message(FATAL_ERROR "Set -DOFX_SDK_DIR=<openfx checkout> (needs include/ofxCore.h)")
endif()

file(GLOB SUPPORT_SRC "${OFX_SDK_DIR}/Support/Library/*.cpp")
list(FILTER SUPPORT_SRC EXCLUDE REGEX "OGL|Fonts|Misc|Util")

# ---- embed the OpenCL kernels (as a byte array: no string-literal size limits on MSVC)
set(KERNEL_IDX "${CMAKE_SOURCE_DIR}/src/gpu/film_idx.h")
set(KERNEL_CL  "${CMAKE_SOURCE_DIR}/src/gpu/film_kernels.cl")
file(READ "${KERNEL_IDX}" _idx HEX)
file(READ "${KERNEL_CL}" _cl HEX)
set(_all "${_idx}0a${_cl}00")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _arr "${_all}")
file(WRITE "${CMAKE_BINARY_DIR}/gen/film_kernels_data.h" "static const char kFilmKernelsSrc[] = {${_arr}};\n")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${KERNEL_IDX}" "${KERNEL_CL}")

# ---- precompiled CUDA kernels (PTX). With them CUDA works on any NVIDIA GPU with just the display driver: the driver
# JIT-compiles the PTX for the installed GPU. Without them the plug-in compiles the kernels at run time with NVRTC, which is
# part of the CUDA Toolkit and missing on most PCs (OpenCL is used there). Not used on macOS.
# The PTX is made with NVRTC (tools/gen_ptx.cpp), not nvcc: nvcc also reads the host compiler's headers and refuses a Visual
# Studio newer than itself (e.g. CUDA 12.0 with MSVC 14.5x: "STL1002 ... expected CUDA 13.4 or newer"); NVRTC needs no host compiler.
option(OPENFILM_CUDA_PTX "Precompile the CUDA kernels to PTX with NVRTC (needs the CUDA Toolkit's nvrtc at build time)" ON)
option(OPENFILM_REQUIRE_CUDA_PTX "Fail the configure step if the PTX cannot be built (release builds)" OFF)
set(OPENFILM_PTX_ARCH "" CACHE STRING "Override compute_XX for the precompiled PTX (empty: lowest the NVRTC supports)")
set(_ptx_ok FALSE)
if(OPENFILM_CUDA_PTX AND NOT APPLE)
  # CUDA Toolkit root, only a hint for finding the NVRTC library (CUDA_PATH and the system's usual places are tried as well)
  set(_cudaroot "")
  find_program(NVCC_EXE nvcc HINTS "$ENV{CUDA_PATH}/bin" "/usr/local/cuda/bin")
  if(NVCC_EXE)
    get_filename_component(_nvbin "${NVCC_EXE}" DIRECTORY)
    get_filename_component(_cudaroot "${_nvbin}" DIRECTORY)
  elseif(DEFINED ENV{CUDA_PATH})
    set(_cudaroot "$ENV{CUDA_PATH}")
  endif()
  set(_ptxarch "${OPENFILM_PTX_ARCH}")
  if(NOT _ptxarch)
    set(_ptxarch 0)                         # 0: the lowest architecture the NVRTC supports
  endif()
  if(NOT _cudaroot)
    set(_cudaroot ".")                      # not empty: an empty ARGS entry could be dropped
  endif()
  set(_gen "${CMAKE_BINARY_DIR}/gen")
  file(MAKE_DIRECTORY "${_gen}")
  file(REMOVE "${_gen}/film_kernels.ptx")
  try_run(_gen_run _gen_compile "${CMAKE_BINARY_DIR}/gen_ptx_build" "${CMAKE_SOURCE_DIR}/tools/gen_ptx.cpp"
          CMAKE_FLAGS "-DINCLUDE_DIRECTORIES=${CMAKE_SOURCE_DIR}/src"
          LINK_LIBRARIES ${CMAKE_DL_LIBS}
          COMPILE_OUTPUT_VARIABLE _gen_log
          RUN_OUTPUT_VARIABLE _gen_out
          ARGS "${KERNEL_IDX}" "${KERNEL_CL}" "${_gen}/film_kernels.ptx" "${_ptxarch}" "${_cudaroot}")
  if(_gen_compile AND "${_gen_run}" STREQUAL "0" AND EXISTS "${_gen}/film_kernels.ptx")
    file(READ "${_gen}/film_kernels.ptx" _ptx HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _parr "${_ptx}")
    file(WRITE "${_gen}/film_kernels_ptx.h" "static const char kFilmKernelsPtx[] = {${_parr}0x00};\n")
    set(_ptx_ok TRUE)
    string(STRIP "${_gen_out}" _gen_out)
    message(STATUS "CUDA kernels precompiled to PTX (${_gen_out})")
  elseif(NOT _gen_compile)
    message(WARNING "Could not build tools/gen_ptx.cpp; CUDA will need NVRTC at run time.\n${_gen_log}")
  else()
    message(WARNING "NVRTC could not compile the CUDA kernels (exit ${_gen_run}); CUDA will need NVRTC at run time.\n${_gen_out}")
  endif()
endif()
if(NOT _ptx_ok)
  if(OPENFILM_REQUIRE_CUDA_PTX AND NOT APPLE)
    message(FATAL_ERROR "OPENFILM_REQUIRE_CUDA_PTX is ON but the CUDA kernels could not be precompiled (see above)")
  endif()
  file(WRITE "${CMAKE_BINARY_DIR}/gen/film_kernels_ptx.h" "static const char kFilmKernelsPtx[] = {0x00};\n")
endif()

find_package(Threads REQUIRED)

# Zero-copy rendering on the host application's GPU frames (CUDA / OpenCL / Metal). Turn OFF if the hook does not build:
# the plug-in then still uses the GPU (own device, data copied) and the CPU.
option(OPENFILM_HOST_GPU "Use the host's GPU frames directly (needs the entry-point hook)" ON)

set(PLUGIN_SRC src/CoGemPro.cpp)
if(APPLE)
  list(APPEND PLUGIN_SRC src/MetalDevice.mm)
  set_source_files_properties(src/MetalDevice.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
endif()
if(OPENFILM_HOST_GPU)
  list(APPEND PLUGIN_SRC src/GpuHook.cpp)
  # the Support library's OfxGetPlugin is renamed so that our hook can wrap the plug-in entry point
  foreach(f IN LISTS SUPPORT_SRC)
    if(f MATCHES "ofxsImageEffect\\.cpp$")
      set_source_files_properties("${f}" PROPERTIES COMPILE_DEFINITIONS "OfxGetPlugin=SupportOfxGetPlugin")
    endif()
  endforeach()
endif()
add_library(CoGemPro MODULE ${PLUGIN_SRC} ${SUPPORT_SRC})
if(OPENFILM_HOST_GPU)
  target_compile_definitions(CoGemPro PRIVATE OPENFILM_HOST_GPU=1)
endif()
if(APPLE)
  target_link_libraries(CoGemPro PRIVATE "-framework Metal" "-framework Foundation")
endif()
target_include_directories(CoGemPro PRIVATE
  src "${CMAKE_BINARY_DIR}/gen" "${OFX_SDK_DIR}/include" "${OFX_SDK_DIR}/Support/include")
target_link_libraries(CoGemPro PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
set_target_properties(CoGemPro PROPERTIES PREFIX "" SUFFIX ".ofx")

if(APPLE)
  set(ARCH_DIR "MacOS")
elseif(WIN32)
  set(ARCH_DIR "Win64")
else()
  set(ARCH_DIR "Linux-x86-64")
  target_link_options(CoGemPro PRIVATE -static-libstdc++ -static-libgcc)
endif()

# Assemble the .ofx.bundle next to the build output
set(BUNDLE "${CMAKE_BINARY_DIR}/CoGemPro.ofx.bundle")
add_custom_command(TARGET CoGemPro POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "${BUNDLE}/Contents/${ARCH_DIR}"
  COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:CoGemPro>" "${BUNDLE}/Contents/${ARCH_DIR}/CoGemPro.ofx")
if(APPLE)
  add_custom_command(TARGET CoGemPro POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/resources/Info.plist" "${BUNDLE}/Contents/Info.plist")
endif()
