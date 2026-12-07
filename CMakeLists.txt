cmake_minimum_required(VERSION 3.16)
project(CoGemPro VERSION 1.1.0 LANGUAGES CXX)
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
