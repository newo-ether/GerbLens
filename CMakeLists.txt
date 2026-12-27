cmake_minimum_required(VERSION 3.16)

project(GerbLens VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 REQUIRED COMPONENTS Widgets OpenGLWidgets)
find_package(QWindowKit CONFIG REQUIRED COMPONENTS Widgets)
if(MINGW AND NOT ZLIB_ROOT)
    # Qt's MinGW kit ships zlib inside the compiler's target directory.
    find_path(ZLIB_INCLUDE_DIR zlib.h PATHS ${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES})
    find_library(ZLIB_LIBRARY_RELEASE NAMES z zlib PATHS ${CMAKE_CXX_IMPLICIT_LINK_DIRECTORIES})
endif()
find_package(ZLIB REQUIRED)
get_target_property(qwk_type QWindowKit::Widgets TYPE)
if(qwk_type STREQUAL "STATIC_LIBRARY")
    find_package(Qt6 REQUIRED COMPONENTS CorePrivate GuiPrivate WidgetsPrivate)
endif()

qt_standard_project_setup()

qt_add_executable(GerbLens
    main.cpp
    loadcancel.h
    cpucanvas.h
    cpucanvas.cpp
    cpurenderer.cpp
    cpurenderer.h
    rasterisa.h
    rastersimd.inl
    gpuculling.h
    gpuculling.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui
    exportdialog.h
    exportdialog.cpp
    imageexport.h
    imageexport.cpp
    pngwriter.h
    pngwriter.cpp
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
    inspection.h
    inspection.cpp
    layerpanel.h
    layerpanel.cpp
    aperturemacro.h
    aperturemacro.cpp
    tessellation.h
    tessellation.cpp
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
    visibility.h
    visibility.cpp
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

set(gerblens_shaders
        shaders/visibility.comp
        shaders/triangle.vert
        shaders/triangle.frag
        shaders/primitives.glsl
        shaders/roundrect-aa.glsl
        shaders/roundrect.vert
        shaders/roundrect.frag
        shaders/arc-aa.glsl
        shaders/arc.vert
        shaders/arc.frag
)

qt_add_resources(GerbLens "shaders" PREFIX "/" FILES ${gerblens_shaders})
# Keep the inner raster loop optimized even in interactive Debug builds.
if(MINGW)
    set_source_files_properties(cpurenderer.cpp imageexport.cpp PROPERTIES COMPILE_OPTIONS "-O3")
endif()

target_include_directories(GerbLens PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(GerbLens PRIVATE
    Qt6::Widgets
    Qt6::OpenGLWidgets
    ZLIB::ZLIB
    QWindowKit::Widgets
)

if(WIN32)
    target_sources(GerbLens PRIVATE gerblens.rc)
    set_source_files_properties(gerblens.rc PROPERTIES
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/icons/gerblens.ico"
    )
    target_link_libraries(GerbLens PRIVATE dwmapi glu32)
endif()

set_target_properties(GerbLens PROPERTIES
    WIN32_EXECUTABLE TRUE
)

# Opt-in console benchmark. Build the same engine sources with optimizations
# even when the GUI build directory uses the Debug configuration.
add_executable(GerbLensBench EXCLUDE_FROM_ALL
    benchmark.cpp
    gerbercommandreader.cpp gerberdocument.cpp gerberparser.cpp aperturemacro.cpp
    geometrybuilder.cpp tessellation.cpp shape.cpp arc.cpp roundrect.cpp
    scenegeometry.cpp bvh.cpp visibility.cpp
    cpurenderer.cpp gpuculling.cpp openglrenderer.cpp opengldispatcher.cpp
    imageexport.cpp pngwriter.cpp
)
qt_add_resources(GerbLensBench "bench_shaders" PREFIX "/" FILES ${gerblens_shaders})
target_link_libraries(GerbLensBench PRIVATE Qt6::Widgets Qt6::OpenGLWidgets ZLIB::ZLIB)
if(WIN32)
    target_link_libraries(GerbLensBench PRIVATE glu32)
endif()
if(MINGW)
    target_compile_options(GerbLensBench PRIVATE -O3)
endif()
