cmake_minimum_required(VERSION 3.16)

project(GerbLens VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 REQUIRED COMPONENTS Widgets OpenGLWidgets)
find_package(QWindowKit CONFIG REQUIRED COMPONENTS Widgets)
get_target_property(qwk_type QWindowKit::Widgets TYPE)
if(qwk_type STREQUAL "STATIC_LIBRARY")
    find_package(Qt6 REQUIRED COMPONENTS CorePrivate GuiPrivate WidgetsPrivate)
endif()

qt_standard_project_setup()

qt_add_executable(GerbLens
    main.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui
    workbenchmenu.h
    workbenchmenu.cpp
    roundedsurface.h
    windowcontrols.cpp
    windowcontrols.h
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
    aabb.h
    bvh.h
    bvh.cpp
    primitives.h
    polarity.h
    gerberdocument.h
    gerberdocument.cpp
    gerbercommand.h
    gerbercommandreader.h
    gerbercommandreader.cpp
    gerberstate.h
    gerberparser.h
    gerberparser.cpp
    geometrybuilder.h
    geometrybuilder.cpp
    shape.h
    shape.cpp
    capstyle.h
    roundrect.h
    roundrect.cpp
    arc.h
    arc.cpp
    geometrybatch.h
    scenegeometry.h
    scenegeometry.cpp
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
        icons/gerblens.ico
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
        shaders/arc-aa.glsl
        shaders/arc.vert
        shaders/arc.frag
)

target_include_directories(GerbLens PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(GerbLens PRIVATE
    Qt6::Widgets
    Qt6::OpenGLWidgets
    QWindowKit::Widgets
)

if(WIN32)
    target_sources(GerbLens PRIVATE gerblens.rc)
    set_source_files_properties(gerblens.rc PROPERTIES
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/icons/gerblens.ico"
    )
    target_link_libraries(GerbLens PRIVATE dwmapi)
endif()

set_target_properties(GerbLens PROPERTIES
    WIN32_EXECUTABLE TRUE
)
