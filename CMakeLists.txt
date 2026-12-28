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

# The benchmark compiles the same engine with its own optimization settings.
set(gerblens_engine
    src/core/aabb.h
    src/core/loadcancel.h
    src/core/polarity.h
    src/core/vector2d.h

    src/gerber/aperturemacro.cpp src/gerber/aperturemacro.h
    src/gerber/gerbercommand.h
    src/gerber/gerbercommandreader.cpp src/gerber/gerbercommandreader.h
    src/gerber/gerberdocument.cpp src/gerber/gerberdocument.h
    src/gerber/gerberparser.cpp src/gerber/gerberparser.h
    src/gerber/gerberstate.h

    src/geometry/arc.cpp src/geometry/arc.h
    src/geometry/capstyle.h
    src/geometry/geometrybuilder.cpp src/geometry/geometrybuilder.h
    src/geometry/primitives.h
    src/geometry/roundrect.cpp src/geometry/roundrect.h
    src/geometry/shape.cpp src/geometry/shape.h
    src/geometry/tessellation.cpp src/geometry/tessellation.h

    src/scene/bvh.cpp src/scene/bvh.h
    src/scene/geometrybatch.h
    src/scene/scenegeometry.cpp src/scene/scenegeometry.h

    src/render/renderer.h
    src/render/renderparams.h
    src/render/visibility.cpp src/render/visibility.h
    src/render/cpu/cpurenderer.cpp src/render/cpu/cpurenderer.h
    src/render/cpu/rasterisa.h
    src/render/cpu/rastersimd.inl
    src/render/opengl/gpuculling.cpp src/render/opengl/gpuculling.h
    src/render/opengl/openglbatch.h
    src/render/opengl/opengldispatcher.cpp src/render/opengl/opengldispatcher.h
    src/render/opengl/openglrenderer.cpp src/render/opengl/openglrenderer.h

    src/export/imageexport.cpp src/export/imageexport.h
    src/export/pngwriter.cpp src/export/pngwriter.h
)

set(gerblens_shaders
    src/render/opengl/shaders/visibility.comp
    src/render/opengl/shaders/triangle.vert
    src/render/opengl/shaders/triangle.frag
    src/render/opengl/shaders/primitives.glsl
    src/render/opengl/shaders/roundrect-aa.glsl
    src/render/opengl/shaders/roundrect.vert
    src/render/opengl/shaders/roundrect.frag
    src/render/opengl/shaders/arc-aa.glsl
    src/render/opengl/shaders/arc.vert
    src/render/opengl/shaders/arc.frag
)

function(gerblens_configure_engine target resource_name)
    target_sources(${target} PRIVATE ${gerblens_engine})
    target_include_directories(${target} PRIVATE
        src/core src/gerber src/geometry src/scene src/export
        src/render src/render/cpu src/render/opengl
    )
    target_link_libraries(${target} PRIVATE Qt6::Widgets Qt6::OpenGLWidgets ZLIB::ZLIB)
    if(WIN32)
        target_link_libraries(${target} PRIVATE glu32)
    endif()
    qt_add_resources(${target} ${resource_name}
        PREFIX "/" BASE "${CMAKE_CURRENT_SOURCE_DIR}/src/render/opengl"
        FILES ${gerblens_shaders}
    )
endfunction()

# Keep the inner raster loop optimized even in interactive Debug builds.
if(MINGW)
    set_source_files_properties(src/render/cpu/cpurenderer.cpp src/export/imageexport.cpp
        PROPERTIES COMPILE_OPTIONS "-O3")
endif()

qt_add_executable(GerbLens
    src/app/main.cpp
    src/core/spring.h
    src/scene/examplescene.cpp src/scene/examplescene.h
    src/scene/inspection.cpp src/scene/inspection.h

    src/view/camera2d.cpp src/view/camera2d.h
    src/view/cpucanvas.cpp src/view/cpucanvas.h
    src/view/openglcanvas.cpp src/view/openglcanvas.h
    src/view/tooloverlay.cpp src/view/tooloverlay.h
    src/view/viewport.cpp src/view/viewport.h

    src/ui/exportdialog.cpp src/ui/exportdialog.h
    src/ui/layerpanel.cpp src/ui/layerpanel.h
    src/ui/mainwindow.cpp src/ui/mainwindow.h src/ui/mainwindow.ui
    src/ui/roundedsurface.h
    src/ui/toolpalette.cpp src/ui/toolpalette.h
    src/ui/windowcontrols.cpp src/ui/windowcontrols.h
    src/ui/workbenchmenu.cpp src/ui/workbenchmenu.h
)
gerblens_configure_engine(GerbLens shaders)
target_include_directories(GerbLens PRIVATE src/app src/view src/ui)
target_link_libraries(GerbLens PRIVATE QWindowKit::Widgets)
qt_add_resources(GerbLens tool_icons
    PREFIX "/" BASE "${CMAKE_CURRENT_SOURCE_DIR}/src/app"
    FILES
        src/app/icons/gerblens.ico
        src/app/icons/cursor.svg
        src/app/icons/hand.svg
        src/app/icons/zoom.svg
        src/app/icons/measure.svg
)
if(WIN32)
    target_sources(GerbLens PRIVATE src/app/gerblens.rc)
    set_source_files_properties(src/app/gerblens.rc PROPERTIES
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/app/icons/gerblens.ico"
    )
    target_link_libraries(GerbLens PRIVATE dwmapi)
endif()
set_target_properties(GerbLens PROPERTIES WIN32_EXECUTABLE TRUE)

add_executable(GerbLensBench EXCLUDE_FROM_ALL src/bench/benchmark.cpp)
gerblens_configure_engine(GerbLensBench bench_shaders)
if(MINGW)
    target_compile_options(GerbLensBench PRIVATE -O3)
endif()
