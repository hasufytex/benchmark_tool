cmake_minimum_required(VERSION 3.25)
project(benchmark_tool LANGUAGES CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Use a 64-bit (x64) compiler environment")
endif()

add_executable(benchmark_tool
    src/main.cpp
    src/stats.cpp
    src/stress.cpp
    src/timer.cpp
)

target_compile_features(benchmark_tool PRIVATE cxx_std_17)
target_link_libraries(benchmark_tool PRIVATE winmm ws2_32)

if(MSVC)
    # Sources are UTF-8 and contain Cyrillic string literals
    target_compile_options(benchmark_tool PRIVATE /utf-8 /W4)
    # fopen is standard C; the suggested fopen_s is Microsoft-only
    target_compile_definitions(benchmark_tool PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()