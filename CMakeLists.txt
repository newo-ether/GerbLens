cmake_minimum_required(VERSION 3.16)

project(GerbLens VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

qt_standard_project_setup()

qt_add_executable(GerbLens
    main.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui
    viewport.h
    viewport.cpp
    camera2d.h
    camera2d.cpp
    spring.h
)

target_include_directories(GerbLens PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(GerbLens PRIVATE
    Qt6::Widgets
)

set_target_properties(GerbLens PROPERTIES
    WIN32_EXECUTABLE TRUE
)
