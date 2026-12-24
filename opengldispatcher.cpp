#include "opengldispatcher.h"

#include "scenegeometry.h"

#include <QFile>

#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

namespace GerbLens {

static ArcGPU toGPU(const ArcPOD &arc) {
    constexpr double pi = std::numbers::pi;
    const double sweep = std::abs(arc.sweepAngle);

    double start = arc.startAngle;
    double end = start + arc.sweepAngle;

    if (arc.sweepAngle < 0.0) {
        std::swap(start, end);
    }

    ArcSweep type;

    if (sweep == 0.0) {
        type = ArcSweep::Zero;
    }
    else if (sweep >= 2.0 * pi) {
        type = ArcSweep::Full;
    }
    else if (sweep > pi) {
        type = ArcSweep::Major;
    }
    else {
        type = ArcSweep::Minor;
    }

    return {
        .center = {arc.center[0], arc.center[1]},
        .startDirection = {
            static_cast<float>(std::cos(start)),
            static_cast<float>(std::sin(start))
        },
        .endDirection = {
            static_cast<float>(std::cos(end)),
            static_cast<float>(std::sin(end))
        },
        .radius = arc.radius,
        .width = arc.width,
        .capStyle = arc.capStyle,
        .order = arc.order,
        .polarity = arc.polarity,
        .sweepType = static_cast<std::uint32_t>(type)
    };
}

static QByteArray loadShader(const QString &path) {
    QFile file(path);

    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "Failed to open shader:" << path;
        return {};
    }

    return file.readAll();
}

bool OpenGLDispatcher::initialize() {
    release();

    const auto primitives = loadShader(":/shaders/primitives.glsl");

    const auto roundRectVertex = loadShader(":/shaders/roundrect.vert");
    const auto roundRectAA = loadShader(":/shaders/roundrect-aa.glsl");
    const auto roundRectFragment = loadShader(":/shaders/roundrect.frag");

    const auto arcVertex = loadShader(":/shaders/arc.vert");
    const auto arcAA = loadShader(":/shaders/arc-aa.glsl");
    const auto arcFragment = loadShader(":/shaders/arc.frag");

    if (primitives.isEmpty() ||
        roundRectVertex.isEmpty() || roundRectAA.isEmpty() ||
        roundRectFragment.isEmpty() ||
        arcVertex.isEmpty() || arcAA.isEmpty() ||
        arcFragment.isEmpty()) {
        return false;
    }

    const QByteArray version = "#version 450 core\n";
    const QByteArray common = version + primitives + '\n';

    if (!roundRects.initialize(common + roundRectVertex,
                               version + roundRectAA + '\n' + roundRectFragment)) {
        release();
        return false;
    }

    if (!arcs.initialize(common + arcVertex,
                         common + arcAA + '\n' + arcFragment)) {
        release();
        return false;
    }

    gl.glCreateVertexArrays(1, &vao);

    if (vao == 0) {
        release();
        return false;
    }

    return true;
}

void OpenGLDispatcher::release() {
    roundRects.release();
    arcs.release();

    if (vao != 0) {
        gl.glDeleteVertexArrays(1, &vao);
        vao = 0;
    }
}

void OpenGLDispatcher::submit(const SceneGeometry &geometry) {
    if (!roundRects.upload(geometry.roundRects.shapes())) {
        qWarning("Failed to upload round rectangles.");
    }

    const auto &source = geometry.arcs.shapes();

    std::vector<ArcGPU> converted;
    converted.reserve(source.size());

    for (const auto &arc : source) {
        converted.push_back(toGPU(arc));
    }

    if (!arcs.upload(converted)) {
        qWarning("Failed to upload arcs.");
    }
}

void OpenGLDispatcher::draw(const RenderParams &params) {
    if (vao == 0) {
        return;
    }

    gl.glBindVertexArray(vao);

    roundRects.draw(params);
    arcs.draw(params);

    gl.glBindVertexArray(0);
}

} // namespace GerbLens
