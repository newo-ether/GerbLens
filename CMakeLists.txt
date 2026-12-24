cmake_minimum_required(VERSION 3.16)

project(GerbLens VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 REQUIRED COMPONENTS Widgets OpenGLWidgets)

qt_standard_project_setup()

qt_add_executable(GerbLens
    main.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui
    workbenchmenu.h
    workbenchmenu.cpp
    examplescene.h
    examplescene.cpp
    tooloverlay.h
    tooloverlay.cpp
    viewport.h
    viewport.cpp
    openglcanvas.h
    openglcanvas.cpp
    toolpalette.h
    toolpalette.cpp
    camera2d.h
    camera2d.cpp
    spring.h
    vector2d.h
    primitives.h
    shape.h
    shape.cpp
    roundrect.h
    roundrect.cpp
    renderer.h
    renderparams.h
    openglrenderer.h
    openglrenderer.cpp
    opengldispatcher.h
    opengldispatcher.cpp
    openglbatch.h
)

qt_add_resources(GerbLens "tool_icons"
    PREFIX "/"
    FILES
        icons/cursor.svg
        icons/hand.svg
        icons/zoom.svg
        icons/measure.svg
)

qt_add_resources(GerbLens "shaders"
    PREFIX "/"
    FILES
        shaders/primitives.glsl
        shaders/roundrect-aa.glsl
        shaders/roundrect.vert
        shaders/roundrect.frag
)

target_include_directories(GerbLens PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(GerbLens PRIVATE
    Qt6::Widgets
    Qt6::OpenGLWidgets
)

set_target_properties(GerbLens PROPERTIES
    WIN32_EXECUTABLE TRUE
)
