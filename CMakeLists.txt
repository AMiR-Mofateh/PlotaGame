cmake_minimum_required(VERSION 3.21)

project(PlotaGame
    VERSION 2.3.0
    DESCRIPTION "Plota - a hub of classic board games with AI opponents and LAN multiplayer"
    HOMEPAGE_URL "https://github.com/AMiR-Mofateh/PlotaGame"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(PLOTA_BUILD_TESTS "Build the unit tests" ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Network LinguistTools)
qt_standard_project_setup(REQUIRES 6.5)

if(MSVC)
    add_compile_options(/utf-8 /W3 /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wno-unused-parameter)
endif()

if(WIN32)
    # The computer players search deep: give every thread (they use the default size) a roomy stack.
    if(MSVC)
        add_link_options(/STACK:8388608)
    else()
        add_link_options(-Wl,--stack,8388608)
    endif()
endif()

set(PLOTA_VERSION ${PROJECT_VERSION})

add_subdirectory(src/core)
add_subdirectory(src/server)
add_subdirectory(src/app)

if(PLOTA_BUILD_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    add_subdirectory(tests)
endif()
