#ifndef GPUCULLING_H
#define GPUCULLING_H

#include "aabb.h"
#include <QOpenGLFunctions_4_5_Core>
#include <QOpenGLShaderProgram>
#include <span>

namespace GerbLens {
class GpuCulling {
public:
    explicit GpuCulling(QOpenGLFunctions_4_5_Core &gl): gl(gl) {}
    void release();
    bool run(QOpenGLShaderProgram &compute, std::span<const AABB> bounds, AABB area, bool reuse);
    void draw();
private:
    QOpenGLFunctions_4_5_Core &gl;
    GLuint buffers[4]{}; // boxes, block masks and prefixes, indices, indirect command
};
} // namespace GerbLens
#endif
