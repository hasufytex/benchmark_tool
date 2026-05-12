cmake_minimum_required(VERSION 3.20)
project(benchamark_tool)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_executable(benchamark_tool
    main.cpp
    stats.cpp
    stress.cpp
    timer.cpp
)

target_link_libraries(benchamark_tool winmm)  # for mmsystem.h
