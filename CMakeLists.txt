cmake_minimum_required(VERSION 3.20)

project(Chessy
    VERSION 0.2.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_executable(chessy
    src/main.cpp
    src/board.cpp
    src/engine.cpp
)

target_include_directories(chessy PRIVATE include)
