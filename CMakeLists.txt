cmake_minimum_required(VERSION 3.16)
project(comp_graphs_maze)

set(CMAKE_CXX_STANDARD 17)

find_package(PkgConfig REQUIRED)
pkg_search_module(GLFW REQUIRED glfw3)

include_directories(
    ${GLFW_INCLUDE_DIRS}
    ${CMAKE_SOURCE_DIR}/include
    /opt/homebrew/opt/glfw/include
    /opt/homebrew/include
)

link_directories(
    ${GLFW_LIBRARY_DIRS}
    /opt/homebrew/opt/glfw/lib
)

add_executable(comp_graphs_maze
    src/main.cpp
    src/glad.c
)

target_link_libraries(comp_graphs_maze
    ${GLFW_LIBRARIES}
    "-framework Cocoa"
    "-framework IOKit"
    "-framework CoreVideo"
)
