cmake_minimum_required(VERSION 3.15)

project(termi-rex VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)

find_package(SQLite3 REQUIRED)
find_package(CURL QUIET)
find_package(Threads REQUIRED)

add_subdirectory(vendors)
add_subdirectory(src)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
