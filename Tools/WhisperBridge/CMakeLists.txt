cmake_minimum_required(VERSION 3.18)
project(ScrubbyWhisperBridge LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(SCRUBBY_ENABLE_VULKAN "Enable Vulkan GPU backend" OFF)

# Build shared whisper/ggml libraries with AVX2 CPU optimization and no extra tools.
set(BUILD_SHARED_LIBS ON CACHE BOOL "" FORCE)
set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
set(GGML_OPENMP OFF CACHE BOOL "" FORCE)
set(GGML_AVX2 ON CACHE BOOL "" FORCE)

if(SCRUBBY_ENABLE_VULKAN)
    set(GGML_VULKAN ON CACHE BOOL "" FORCE)
else()
    set(GGML_VULKAN OFF CACHE BOOL "" FORCE)
endif()

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/whisper.cpp/CMakeLists.txt")
    message(FATAL_ERROR "whisper.cpp submodule/source not found at ${CMAKE_CURRENT_SOURCE_DIR}/whisper.cpp. Run Tools/SetupWhisper.ps1 first.")
endif()

add_subdirectory(whisper.cpp)

add_library(ScrubbyWhisperBridge SHARED
    ScrubbyWhisperBridge.cpp
)

if(SCRUBBY_ENABLE_VULKAN)
    target_compile_definitions(ScrubbyWhisperBridge PRIVATE SCRUBBY_HAS_VULKAN_GPU=1)
endif()

target_link_libraries(ScrubbyWhisperBridge PRIVATE whisper)
set_target_properties(ScrubbyWhisperBridge PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin/Release"
)
