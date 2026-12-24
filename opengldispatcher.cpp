#include "opengldispatcher.h"

#include <QFile>

namespace GerbLens {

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
    const auto vertex = loadShader(":/shaders/roundrect.vert");
    const auto aa = loadShader(":/shaders/roundrect-aa.glsl");
    const auto fragment = loadShader(":/shaders/roundrect.frag");

    if (primitives.isEmpty() || vertex.isEmpty() ||
        aa.isEmpty() || fragment.isEmpty()) {
        return false;
    }

    const QByteArray version = "#version 450 core\n";

    if (!roundRects.initialize(version + primitives + '\n' + vertex,
                               version + aa + '\n' + fragment)) {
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

    if (vao != 0) {
        gl.glDeleteVertexArrays(1, &vao);
        vao = 0;
    }
}

void OpenGLDispatcher::submit(const ShapeList &shapes) {
    std::vector<RoundRectPOD> roundRectData;
    roundRectData.reserve(shapes.size());

    for (const auto &shape : shapes) {
        if (!shape) {
            continue;
        }

        std::visit([&](const RoundRectPOD &pod) {
            roundRectData.push_back(pod);
        }, shape->serialize());
    }

    if (!roundRects.upload(roundRectData)) {
        qWarning("Failed to upload round rectangles.");
    }
}

void OpenGLDispatcher::draw(const RenderParams &params) {
    if (vao == 0) {
        return;
    }

    gl.glBindVertexArray(vao);

    roundRects.draw(params);

    gl.glBindVertexArray(0);
}

} // namespace GerbLens
