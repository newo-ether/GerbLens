#ifndef OPENGLBATCH_H
#define OPENGLBATCH_H

#include "renderparams.h"

#include <QByteArray>
#include <QDebug>
#include <QOpenGLFunctions_4_5_Core>
#include <QOpenGLShaderProgram>

#include <memory>
#include <span>
#include <type_traits>
#include <utility>

namespace GerbLens {

template<typename T>
class OpenGLBatch {
    static_assert(std::is_trivially_copyable_v<T>);

public:
    explicit OpenGLBatch(QOpenGLFunctions_4_5_Core &gl):
        gl(gl) {}

    OpenGLBatch(const OpenGLBatch &) = delete;
    OpenGLBatch &operator=(const OpenGLBatch &) = delete;

    bool initialize(const QByteArray &vertexSource,
                    const QByteArray &fragmentSource) {
        release();

        program = std::make_unique<QOpenGLShaderProgram>();

        if (!program->addShaderFromSourceCode(QOpenGLShader::Vertex, vertexSource) ||
            !program->addShaderFromSourceCode(QOpenGLShader::Fragment, fragmentSource) ||
            !program->link()) {
            qWarning().noquote() << program->log();
            release();
            return false;
        }

        gl.glCreateBuffers(1, &ssbo);

        if (ssbo == 0) {
            release();
            return false;
        }

        return true;
    }

    void release() {
        if (ssbo != 0) {
            gl.glDeleteBuffers(1, &ssbo);
            ssbo = 0;
        }

        program.reset();
        count = 0;
    }

    bool upload(std::span<const T> shapes) {
        count = 0;

        if (ssbo == 0 ||
            !std::in_range<GLsizei>(shapes.size()) ||
            !std::in_range<GLsizeiptr>(shapes.size_bytes()))
            return false;

        if (gl.glGetError() != GL_NO_ERROR) {
            qWarning("OpenGL error before batch upload.");
            return false;
        }

        gl.glNamedBufferData(
            ssbo,
            static_cast<GLsizeiptr>(shapes.size_bytes()),
            shapes.empty() ? nullptr : shapes.data(),
            GL_STATIC_DRAW
        );

        if (gl.glGetError() != GL_NO_ERROR)
            return false;

        count = static_cast<GLsizei>(shapes.size());
        return true;
    }

    void draw(const RenderParams &params) {
        if (count == 0 || params.targetSize.isEmpty() ||
            !(params.pixelsPerUnit > 0.0)) {
            return;
        }

        if (!program->bind()) {
            qWarning("Failed to bind shader program.");
            return;
        }

        gl.glUniform2d(program->uniformLocation("cameraCenter"),
                       params.cameraCenter.x(), params.cameraCenter.y());
        gl.glUniform1d(program->uniformLocation("pixelsPerUnit"),
                       params.pixelsPerUnit);
        gl.glUniform2f(program->uniformLocation("targetSize"),
                       params.targetSize.width(), params.targetSize.height());

        gl.glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ssbo);
        gl.glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, count);
        program->release();
    }

private:
    QOpenGLFunctions_4_5_Core &gl;
    std::unique_ptr<QOpenGLShaderProgram> program;

    GLuint ssbo = 0;
    GLsizei count = 0;
};

} // namespace GerbLens

#endif // OPENGLBATCH_H
