cmake_minimum_required(VERSION 3.12)
project(bbr18_vision)
SET(CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

#set(CMAKE_CXX_FLAGS "-D_GLIBCXX_USE_CXX11_ABI=0")

set(CMAKE_CXX_FLAGS "-fopenmp ${CMAKE_CXX_FLAGS}")

include_directories(include lib xiAPi)

FIND_PACKAGE(OpenCL REQUIRED)
INCLUDE_DIRECTORIES(${OPENCL_INCLUDE})
add_compile_definitions(CL_TARGET_OPENCL_VERSION=220)

link_directories(xiApi)

file(GLOB SOURCE_FILES
        main.cpp
        stdafx.h
        src/*.cpp
        include/*.h
        lib/*.hpp
        )

configure_file(xiApi/xiapi64.dll xiapi64.dll COPYONLY)

# The thread library of the MinGW bundled with CLion can't be linked statically, the rest of the runtime is part of the exe
get_filename_component(COMPILER_DIR ${CMAKE_CXX_COMPILER} DIRECTORY)
configure_file(${COMPILER_DIR}/libwinpthread-1.dll libwinpthread-1.dll COPYONLY)

add_executable(bbr18_vision ${SOURCE_FILES})

target_link_libraries(bbr18_vision -static-libgcc -static-libstdc++)

target_link_libraries(bbr18_vision winmm.lib)
target_link_libraries(bbr18_vision xiapi64.lib)
target_link_libraries(bbr18_vision ws2_32)
target_link_libraries(bbr18_vision ${OPENCL_LIBRARY})
