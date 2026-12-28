#ifndef OPENGLBATCH_H
#define OPENGLBATCH_H

#include "renderparams.h"
#include "gpuculling.h"

#include <QByteArray>
#include <QDebug>
#include <QOpenGLFunctions_4_5_Core>
#include <QOpenGLShaderProgram>

#include <memory>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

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
        gl.glCreateBuffers(1, &indices);

        if (ssbo == 0 || indices == 0) {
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

        if (indices != 0) {
            gl.glDeleteBuffers(1, &indices);
            indices = 0;
        }
        indirect.release();
        program.reset();
        count = 0;
    }

    bool upload(std::span<const T> shapes) {
        indirect.release();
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

    bool draw(const RenderParams &params, const std::vector<std::size_t> *visible,
              bool reuseIndices, QOpenGLShaderProgram *compute = nullptr,
              std::span<const AABB> bounds = {}, AABB area = {}) {
        if (count == 0 || (visible && visible->empty())) {
            return true;
        }
        if (compute && !indirect.run(*compute, bounds, area, reuseIndices)) {
            return false;
        }
        GLsizei instances = count;
        if (visible && reuseIndices) {
            instances = static_cast<GLsizei>(packed.size());
        }
        else if (visible) {
            if (visible->size() > static_cast<std::size_t>(count)) {
                return false;
            }
            packed.clear();
            packed.reserve(visible->size());
            for (const auto index : *visible) {
                if (index >= static_cast<std::size_t>(count)) {
                    return false;
                }
                packed.push_back(static_cast<GLuint>(index));
            }
            instances = static_cast<GLsizei>(packed.size());
            gl.glNamedBufferData(indices, instances * sizeof(GLuint),
                                 packed.data(), GL_STREAM_DRAW);
            if (gl.glGetError() != GL_NO_ERROR) {
                return false;
            }
        }
        if (!program->bind()) {
            return false;
        }
        gl.glUniform1i(program->uniformLocation("ordered"), params.ordered);
        gl.glUniform1i(program->uniformLocation("indexed"), visible || compute);
        gl.glUniform1ui(program->uniformLocation("highlight"), params.highlight);
        gl.glUniform1i(program->uniformLocation("filterGroups"), params.filterGroups);
        gl.glUniform1i(program->uniformLocation("antialias"), params.antialias);
        gl.glUniform2d(program->uniformLocation("pixelOffset"),
                       params.pixelOffset.x(), params.pixelOffset.y());

        gl.glUniform2d(program->uniformLocation("cameraCenter"),
                       params.cameraCenter.x(), params.cameraCenter.y());
        gl.glUniform1d(program->uniformLocation("pixelsPerUnit"),
                       params.pixelsPerUnit);
        gl.glUniform2f(program->uniformLocation("targetSize"),
                       params.targetSize.width(), params.targetSize.height());

        gl.glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ssbo);
        if (compute) {
            indirect.draw();
        }
        else {
            gl.glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, visible ? indices : ssbo);
            gl.glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, instances);
        }
        program->release();
        return true;
    }

private:
    QOpenGLFunctions_4_5_Core &gl;
    std::unique_ptr<QOpenGLShaderProgram> program;

    GpuCulling indirect{gl};
    GLuint ssbo = 0;
    GLuint indices = 0;
    std::vector<GLuint> packed;
    GLsizei count = 0;
};

} // namespace GerbLens

#endif // OPENGLBATCH_H
