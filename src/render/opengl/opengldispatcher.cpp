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
    const QByteArray inspection = R"(
        layout(std430, binding = 6) readonly buffer Operations { uvec2 features[]; };
        layout(std430, binding = 7) readonly buffer Groups { uint shown[]; };
        uniform uint highlight;
        uniform bool filterGroups;
        bool excluded(uint order) {
            if (!filterGroups && highlight == 0u) return false;
            uvec2 feature = features[order];
            if (filterGroups && shown[feature.y] == 0u) return true;
            return highlight != 0u && feature.x != highlight;
        }
    )";

    if (!roundRects.initialize(common + inspection + roundRectVertex,
                               version + roundRectAA + '\n' + roundRectFragment)) {
        release();
        return false;
    }

    if (!arcs.initialize(common + inspection + arcVertex,
                         common + arcAA + '\n' + arcFragment)) {
        release();
        return false;
    }

    if (!triangles.initialize(version + inspection + loadShader(":/shaders/triangle.vert"),
                              version + loadShader(":/shaders/triangle.frag"))) {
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
    compute.reset();
    computeFailed = false;
    roundRects.release();
    arcs.release();
    triangles.release();

    if (vao != 0) {
        gl.glDeleteVertexArrays(1, &vao);
        vao = 0;
    }
}

bool OpenGLDispatcher::submit(const SceneGeometry &geometry) {
    if (!roundRects.upload(geometry.roundRects.shapes())) {
        return false;
    }

    const auto &source = geometry.arcs.shapes();

    std::vector<ArcGPU> converted;
    converted.reserve(source.size());

    for (const auto &arc : source) {
        converted.push_back(toGPU(arc));
    }

    return arcs.upload(converted) && triangles.upload(geometry.triangles.shapes());
}

bool OpenGLDispatcher::enableCompute() {
    if (!compute && !computeFailed) {
        compute = std::make_unique<QOpenGLShaderProgram>();
        if (!compute->addShaderFromSourceCode(QOpenGLShader::Compute, loadShader(":/shaders/visibility.comp")) ||
            !compute->link()) {
            qWarning() << compute->log();
            compute.reset();
            computeFailed = true;
        }
    }
    return compute != nullptr;
}

bool OpenGLDispatcher::drawIndirect(const RenderParams &params, const SceneGeometry &scene,
                                    AABB area, bool reuse) {
    gl.glBindVertexArray(vao);
    const auto run = [&](auto &batch, const auto &source) {
        return batch.draw(params, nullptr, reuse, compute.get(), source.bvh().bounds(), area);
    };
    const bool ok = run(roundRects, scene.roundRects) && run(arcs, scene.arcs) && run(triangles, scene.triangles);
    gl.glBindVertexArray(0);
    return ok;
}

bool OpenGLDispatcher::draw(const RenderParams &params, const SceneCandidates *subset,
                            bool reuseIndices) {
    if (vao == 0) {
        return false;
    }
    gl.glBindVertexArray(vao);
    const bool ok = roundRects.draw(params, subset ? &subset->roundRects : nullptr, reuseIndices) &&
                    arcs.draw(params, subset ? &subset->arcs : nullptr, reuseIndices) &&
                    triangles.draw(params, subset ? &subset->triangles : nullptr, reuseIndices);
    gl.glBindVertexArray(0);
    return ok;
}

} // namespace GerbLens
