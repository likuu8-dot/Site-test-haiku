cmake_minimum_required(VERSION 3.16)
project(BrickEngine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Threads REQUIRED)

add_executable(brick_engine
  src/main.cpp
  src/world.cpp
  src/raycast.cpp
  src/renderer.cpp
)

target_link_libraries(brick_engine PRIVATE Threads::Threads)

if(MSVC)
  target_compile_options(brick_engine PRIVATE /W4 /permissive-)
else()
  target_compile_options(brick_engine PRIVATE -Wall -Wextra -Wpedantic)
endif()
