cmake_minimum_required(VERSION 3.28)
project(bbr18_vision)
SET(CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# SDL (window and drawing) and Dear ImGui (buttons and sliders) are downloaded once and become part of the exe.
# To update one of them, change the version in its URL and its checksum.
include(FetchContent)

set(SDL_SHARED OFF)
set(SDL_STATIC ON)
set(SDL_TEST_LIBRARY OFF)

foreach (UNUSED_PART AUDIO CAMERA DIALOG GPU HAPTIC HIDAPI JOYSTICK POWER SENSOR TRAY)
    set(SDL_${UNUSED_PART} OFF)
endforeach ()

FetchContent_Declare(SDL3
        URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
        URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
        DOWNLOAD_DIR ${PROJECT_SOURCE_DIR}/downloads
        EXCLUDE_FROM_ALL
        )
FetchContent_Declare(imgui
        URL https://github.com/ocornut/imgui/archive/refs/tags/v1.93.1.tar.gz
        URL_HASH SHA256=ab054563b427b32d3096a1bd975813d355aaabecfeb537f13cfda9d1dedfe2af
        DOWNLOAD_DIR ${PROJECT_SOURCE_DIR}/downloads
        DOWNLOAD_NAME imgui-1.93.1.tar.gz
        )
FetchContent_MakeAvailable(SDL3 imgui)

add_library(imgui STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp
        )
target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC SDL3::SDL3-static)

# The font of the GUI becomes part of the exe too
file(READ ${imgui_SOURCE_DIR}/misc/fonts/Roboto-Medium.ttf FONT_BYTES HEX)
string(REGEX REPLACE "(..)" "0x\\1," FONT_BYTES "${FONT_BYTES}")
file(CONFIGURE OUTPUT generated/GuiFont.h CONTENT "static const unsigned char guiFont[] = {${FONT_BYTES}};\n")

#set(CMAKE_CXX_FLAGS "-D_GLIBCXX_USE_CXX11_ABI=0")

set(CMAKE_CXX_FLAGS "-fopenmp ${CMAKE_CXX_FLAGS}")

include_directories(include lib ${PROJECT_BINARY_DIR}/generated)

FIND_PACKAGE(OpenCL REQUIRED)
INCLUDE_DIRECTORIES(${OPENCL_INCLUDE})
add_compile_definitions(CL_TARGET_OPENCL_VERSION=220)

if (WIN32)
    set(XIAPI_INCLUDE ${PROJECT_SOURCE_DIR}/xiApi)
    set(XIAPI_LIBRARY ${PROJECT_SOURCE_DIR}/xiApi/xiapi64.lib)
else ()
    # Installed with the XIMEA Linux Software Package
    find_path(XIAPI_INCLUDE xiApi.h PATHS /opt/XIMEA/include PATH_SUFFIXES m3api REQUIRED)
    find_library(XIAPI_LIBRARY m3api PATHS /opt/XIMEA/lib REQUIRED)
    find_package(Threads REQUIRED)
endif ()

include_directories(${XIAPI_INCLUDE})

file(GLOB SOURCE_FILES
        main.cpp
        stdafx.h
        src/*.cpp
        include/*.h
        lib/*.hpp
        )

add_executable(bbr18_vision ${SOURCE_FILES})

target_link_libraries(bbr18_vision ${XIAPI_LIBRARY})
target_link_libraries(bbr18_vision ${OPENCL_LIBRARY})
target_link_libraries(bbr18_vision imgui)

if (WIN32)
    configure_file(xiApi/xiapi64.dll xiapi64.dll COPYONLY)

    # The thread library of the MinGW bundled with CLion can't be linked statically, the rest of the runtime is part of the exe
    get_filename_component(COMPILER_DIR ${CMAKE_CXX_COMPILER} DIRECTORY)
    configure_file(${COMPILER_DIR}/libwinpthread-1.dll libwinpthread-1.dll COPYONLY)

    target_link_libraries(bbr18_vision -static-libgcc -static-libstdc++)
    target_link_libraries(bbr18_vision ws2_32)
else ()
    target_link_libraries(bbr18_vision Threads::Threads)
endif ()
