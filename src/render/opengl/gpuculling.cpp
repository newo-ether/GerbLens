#include "gpuculling.h"
#include <algorithm>
#include <type_traits>

namespace GerbLens {
void GpuCulling::release() {
    gl.glDeleteBuffers(4, buffers);
    std::fill_n(buffers, 4, 0u);
}

bool GpuCulling::run(QOpenGLShaderProgram &compute, std::span<const AABB> bounds,
                     AABB area, bool reuse) {
    static_assert(std::is_standard_layout_v<AABB> && sizeof(AABB) == 32 && offsetof(AABB, max) == 16);
    const GLuint groups = (bounds.size() + 255) / 256;
    if (!buffers[0]) {
        gl.glCreateBuffers(4, buffers);
        gl.glNamedBufferData(buffers[0], bounds.size_bytes(), bounds.data(), GL_STATIC_DRAW);
        gl.glNamedBufferData(buffers[1], groups * 9 * sizeof(GLuint), nullptr, GL_DYNAMIC_COPY);
        gl.glNamedBufferData(buffers[2], bounds.size() * sizeof(GLuint), nullptr, GL_DYNAMIC_COPY);
        gl.glNamedBufferData(buffers[3], 4 * sizeof(GLuint), nullptr, GL_DYNAMIC_COPY);
        if (gl.glGetError() != GL_NO_ERROR) {
            release();
            return false;
        }
        reuse = false;
    }
    if (reuse) {
        return true;
    }
    if (!compute.bind()) {
        return false;
    }
    gl.glBindBuffersBase(GL_SHADER_STORAGE_BUFFER, 2, 4, buffers);
    gl.glUniform4d(compute.uniformLocation("area"), area.min.x, area.min.y, area.max.x, area.max.y);
    gl.glUniform1ui(compute.uniformLocation("count"), bounds.size());
    const auto stage = compute.uniformLocation("stage");
    for (int i = 0; i < 3; ++i) {
        gl.glUniform1i(stage, i);
        gl.glDispatchCompute(i == 1 ? 1 : groups, 1, 1);
        gl.glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | (i == 2 ? GL_COMMAND_BARRIER_BIT : 0));
    }
    compute.release();
    return gl.glGetError() == GL_NO_ERROR;
}

void GpuCulling::draw() {
    gl.glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, buffers[2]);
    gl.glBindBuffer(GL_DRAW_INDIRECT_BUFFER, buffers[3]);
    gl.glDrawArraysIndirect(GL_TRIANGLE_STRIP, nullptr);
    gl.glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
    gl.glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
}
} // namespace GerbLens
