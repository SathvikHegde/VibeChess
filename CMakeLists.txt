cmake_minimum_required(VERSION 3.10)
project(VibeChess CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Default to Release when no build type is specified on single-config generators.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  message(STATUS "Setting build type to 'Release' as none was specified.")
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Choose the type of build." FORCE)
  set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "MinSizeRel" "RelWithDebInfo")
endif()

find_package(Threads REQUIRED)

add_executable(engine
    src/main.cpp
    src/board.cpp
    src/movegen.cpp
    src/evaluate.cpp
    src/search.cpp
    src/uci.cpp
    src/tt.cpp
    src/magic.cpp
    src/kpk.cpp
)

if(MSVC)
    target_compile_options(engine PRIVATE /W4 $<$<CONFIG:Release>:/O2 /GL>)
    target_link_options(engine PRIVATE $<$<CONFIG:Release>:/LTCG>)
else()
    target_compile_options(engine PRIVATE -Wall -Wextra -Wpedantic $<$<CONFIG:Release>:-O3 -march=native -flto>)
    target_link_options(engine PRIVATE $<$<CONFIG:Release>:-flto>)
endif()

target_link_libraries(engine PRIVATE Threads::Threads)
