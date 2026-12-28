#include "openglrenderer.h"
#include "gerberdocument.h"

#include <QOpenGLContext>
#include <QScopeGuard>
#include <algorithm>
#include <cmath>

namespace GerbLens {

bool OpenGLRenderer::initialize() {
    submitted = nullptr;
    return QOpenGLContext::currentContext() &&
           gl.initializeOpenGLFunctions() && dispatcher.initialize();
}

void OpenGLRenderer::release() {
    submitted = nullptr;
    for (auto &child : children) {
        child->release();
    }
    children.clear();
    freeTargets();
    gl.glDeleteBuffers(2, featureBuffers);
    std::fill_n(featureBuffers, 2, 0u);
    featureSource.reset();
    shownGroups.clear();
    gl.glDeleteVertexArrays(1, &vao);
    vao = 0;
    resolve.reset();
    dispatcher.release();
}

bool OpenGLRenderer::submit(const SceneGeometry &geometry) {
    cachedScale = 0.0;
    submitted = nullptr;
    for (auto &child : children) {
        child->release();
    }
    children.clear();
    for (const auto &layer : geometry.layers) {
        auto &child = children.emplace_back(std::make_unique<OpenGLRenderer>());
        if (!child->initialize() || !child->submit(*layer.geometry)) {
            return false;
        }
    }
    // D32F keeps every multiple of 2^-24 in [0,1] distinct.
    const auto fits = [](auto batch) {
        return std::all_of(batch.begin(), batch.end(), [](const auto &p) { return p.order < 16777216u; });
    };
    if (!fits(geometry.roundRects.shapes()) || !fits(geometry.arcs.shapes()) || !fits(geometry.triangles.shapes())) {
        return false;
    }
    submitted = dispatcher.submit(geometry) ? &geometry : nullptr;
    return submitted != nullptr;
}

bool OpenGLRenderer::render(const SceneGeometry &geometry, const RenderParams &params) {
    lastFrame = {};
    if (params.targetSize.isEmpty() || !std::isfinite(params.pixelsPerUnit) ||
        params.pixelsPerUnit <= 0.0) {
        return false;
    }
    gl.glViewport(0, 0, params.targetSize.width(), params.targetSize.height());
    gl.glDisable(GL_DITHER);
    if (params.mask) {
        gl.glClearColor(0, 0, 0, 0);
    }
    else {
        gl.glClearColor(24.0f / 255, 26.0f / 255, 30.0f / 255, 1.0f);
    }
    gl.glClear(GL_COLOR_BUFFER_BIT);
    if (submitted != &geometry) {
        return false;
    }

    if (geometry.layers.size() == 1) {
        const auto &layer = geometry.layers.front();
        if (!layer.visible || !layer.opacity) {
            return true;
        }
        if (layer.groups.empty() && (params.mask ||
            (!layer.focusCode && layer.opacity == 100 && layer.color == QColor(Qt::white)))) {
            const bool ok = children[0]->render(*layer.geometry, params);
            lastFrame = children[0]->stats();
            return ok;
        }
    }
    if (geometry.hasClear || !geometry.triangles.shapes().empty() || !geometry.layers.empty()) {
        return composite(geometry, params);
    }
    return drawBatch(geometry, params);
}

bool OpenGLRenderer::drawBatch(const SceneGeometry &geometry, const RenderParams &params) {
    lastFrame = {};
    auto selection = DrawSelection::All;
    bool reuse = false;
    bool indirect = false;
    const auto count = geometry.roundRects.shapes().size() + geometry.arcs.shapes().size() +
                       geometry.triangles.shapes().size();
    if (params.cull) {
        using Culling = RenderParams::Culling;
        // A small guard band amortizes the query and index upload during motion.
        // Export tiles never overlap enough to benefit from this cache.
        const auto visible = params.worldBounds(1.0);
        const auto root = geometry.bounds();
        if (!root || !root->intersects(visible)) {
            return gl.glGetError() == GL_NO_ERROR;
        }
        const auto extent = root->max - root->min;
        const auto view = visible.max - visible.min;
        // Estimate candidate count, not just viewport fraction. At 20x a million
        // pads can still cost more to query and sort than to compact on the GPU.
        const double boardArea = extent.x * extent.y;
        const double viewArea = view.x * view.y;
        const bool automatic = params.culling == Culling::Auto && params.interactive;
        const bool small = automatic && !params.ordered && count < 16384 && viewArea >= .01 * boardArea;
        const bool dense = count >= 16384 && count * viewArea >= 256.0 * boardArea;
        const bool preferGpu = params.culling == Culling::Compute || (automatic && dense);
        indirect = preferGpu && count <= 65535u * 256u && !visible.contains(*root) && dispatcher.enableCompute();
        reuse = !small && params.reuseVisibility && indirect == cachedIndirect && cachedScale > 0.0 &&
                params.pixelsPerUnit <= cachedScale * 1.5 && cachedArea.contains(visible);
        if (reuse) {
            selection = DrawSelection::Subset;
        }
        else {
            cachedScale = 0.0;
            const double margin = params.reuseVisibility
                ? std::min(params.targetSize.width(), params.targetSize.height()) * 0.1 : 0.0;
            cachedArea = margin > 0.0 ? params.worldBounds(1.0 + margin) : visible;
            indirect &= !cachedArea.contains(*root);
            if (!small) {
                selection = indirect ? DrawSelection::Subset : selectVisible(geometry, cachedArea, candidates);
            }
            cachedIndirect = indirect;
        }
    }
    if (selection == DrawSelection::None) {
        return gl.glGetError() == GL_NO_ERROR;
    }
    const auto *subset = selection == DrawSelection::Subset && !indirect ? &candidates : nullptr;
    lastFrame = {selection, subset
        ? subset->roundRects.size() + subset->arcs.size() + subset->triangles.size()
        : count, reuse, indirect};

    gl.glDisable(GL_CULL_FACE);
    if (params.ordered) {
        gl.glEnable(GL_DEPTH_TEST);
        gl.glDepthFunc(GL_GREATER);
        gl.glDisable(GL_BLEND);
    }
    else {
        gl.glDisable(GL_DEPTH_TEST);
        gl.glEnable(GL_BLEND);
    }
    gl.glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                           GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    const bool drawn = indirect ? dispatcher.drawIndirect(params, geometry, cachedArea, reuse)
                                : dispatcher.draw(params, subset, reuse);
    gl.glDisable(GL_BLEND);
    if (!drawn || gl.glGetError() != GL_NO_ERROR) {
        cachedScale = 0.0;
        return false;
    }
    if ((subset || indirect) && params.reuseVisibility && !reuse) {
        cachedScale = params.pixelsPerUnit;
    }
    return true;
}

void OpenGLRenderer::freeTargets() {
    gl.glDeleteFramebuffers(2, fbo);
    gl.glDeleteTextures(3, textures);
    std::fill_n(fbo, 2, 0u);
    std::fill_n(textures, 3, 0u);
    allocated = {};
}

bool OpenGLRenderer::allocate(QSize size) {
    if (!resolve) {
        auto program = std::make_unique<QOpenGLShaderProgram>();
        const char *vertex = R"(#version 450 core
            void main() {
                vec2 v = vec2(gl_VertexID & 1, gl_VertexID >> 1);
                gl_Position = vec4(v * 4.0 - 1.0, 0.0, 1.0);
            })";
        const char *fragment = R"(#version 450 core
            layout(binding=0) uniform sampler2D source;
            uniform vec4 tint;
            uniform ivec2 origin;
            uniform int factor;
            layout(location=0) out vec4 color;
            void main() {
                ivec2 p = ivec2(gl_FragCoord.xy) - origin;
                if (factor == 0) {
                    color = vec4(tint.rgb, tint.a * texelFetch(source, p, 0).r);
                    return;
                }
                vec4 sum = vec4(0);
                for (int j = 0; j < factor; ++j)
                    for (int i = 0; i < factor; ++i)
                        sum += texelFetch(source, p * factor + ivec2(i,j), 0);
                color = sum / float(factor * factor);
            })";
        if (!program->addShaderFromSourceCode(QOpenGLShader::Vertex, vertex) ||
            !program->addShaderFromSourceCode(QOpenGLShader::Fragment, fragment) || !program->link()) {
            return false;
        }
        resolve = std::move(program);
        gl.glCreateVertexArrays(1, &vao);
    }
    if (allocated.width() >= size.width() && allocated.height() >= size.height()) {
        return true;
    }
    size = size.expandedTo(allocated);
    freeTargets();
    gl.glCreateFramebuffers(2, fbo);
    gl.glCreateTextures(GL_TEXTURE_2D, 3, textures);
    const GLenum formats[] = {GL_R8, GL_DEPTH_COMPONENT32F, GL_RGBA8};
    for (int i = 0; i < 3; ++i) {
        gl.glTextureStorage2D(textures[i], 1, formats[i], size.width(), size.height());
        gl.glNamedFramebufferTexture(fbo[i / 2], i == 1 ? GL_DEPTH_ATTACHMENT : GL_COLOR_ATTACHMENT0, textures[i], 0);
    }
    for (auto id : fbo) {
        if (gl.glCheckNamedFramebufferStatus(id, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            freeTargets();
            return false;
        }
    }
    allocated = size;
    return true;
}

bool OpenGLRenderer::bindFeatures(const Layer &layer) {
    if (!layer.document) {
        return false;
    }
    if (!featureBuffers[0]) {
        gl.glCreateBuffers(2, featureBuffers);
    }
    if (featureSource != layer.document) {
        const auto &doc = *layer.document;
        std::vector<GLuint> entries;
        entries.reserve(doc.operations().size() * 2);
        for (std::size_t i = 0; i < doc.operations().size(); ++i) {
            entries.push_back(doc.apertureAt(i));
            entries.push_back(doc.operationLayers.empty() ? 0u : doc.operationLayers[i]);
        }
        gl.glNamedBufferData(featureBuffers[0], entries.size() * sizeof(GLuint), entries.data(), GL_STATIC_DRAW);
        if (gl.glGetError() != GL_NO_ERROR) {
            return false;
        }
        featureSource = layer.document;
    }
    gl.glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 6, featureBuffers[0]);
    if (!layer.groups.empty()) {
        if (shownGroups != layer.groups) {
            gl.glNamedBufferData(featureBuffers[1], layer.groups.size() * sizeof(GLuint),
                                 layer.groups.data(), GL_DYNAMIC_DRAW);
            if (gl.glGetError() != GL_NO_ERROR) {
                return false;
            }
            shownGroups = layer.groups;
        }
        gl.glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 7, featureBuffers[1]);
    }
    return true;
}

bool OpenGLRenderer::composite(const SceneGeometry &scene, const RenderParams &params) {
    const auto *focus = params.mask ? nullptr : scene.focusedLayer();
    const auto passes = std::max<std::size_t>(1, scene.layers.size());
    // Tile a regular 4x4 sample grid instead of depending on the driver's MSAA patterns.
    // Resolve only after every sample has its final polarity and layer color.
    const int factor = params.antialias ? 4 : 1;
    const int side = 2048 / factor;
    const auto size = params.targetSize;
    const auto tile = size.boundedTo({side, side});
    if (!allocate(tile * factor)) {
        return false;
    }
    GLint output = 0;
    gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &output);
    const auto restore = qScopeGuard([&] {
        gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, output);
        gl.glViewport(0, 0, size.width(), size.height());
        gl.glDisable(GL_DEPTH_TEST);
        gl.glDepthFunc(GL_LESS);
        gl.glDisable(GL_BLEND);
        gl.glBindVertexArray(0);
        gl.glBindTextureUnit(0, 0);
        resolve->release();
    });
    const GLfloat background[] = {24.f / 255, 26.f / 255, 30.f / 255, 1};
    const GLfloat zero[4]{};
    const auto quad = [&](GLuint texture, int samples, int x, int y, QColor color, float opacity) {
        if (!resolve->bind()) {
            return false;
        }
        gl.glDisable(GL_CULL_FACE);
        gl.glDisable(GL_DEPTH_TEST);
        gl.glBindVertexArray(vao);
        gl.glBindTextureUnit(0, texture);
        gl.glUniform2i(resolve->uniformLocation("origin"), x, y);
        gl.glUniform1i(resolve->uniformLocation("factor"), samples);
        gl.glUniform4f(resolve->uniformLocation("tint"), color.redF(), color.greenF(), color.blueF(), opacity);
        gl.glDrawArrays(GL_TRIANGLES, 0, 3);
        return gl.glGetError() == GL_NO_ERROR;
    };
    RenderStats totals;
    for (int y = 0; y < size.height(); y += side) {
        for (int x = 0; x < size.width(); x += side) {
            const int w = std::min(side, size.width() - x), h = std::min(side, size.height() - y);
            auto p = params;
            p.targetSize = {w * factor, h * factor};
            p.pixelOffset = (params.pixelOffset + QPointF(x + (w - size.width()) * 0.5,
                                                           y + (h - size.height()) * 0.5)) * factor;
            p.pixelsPerUnit *= factor;
            p.ordered = true;
            p.antialias = false;
            p.reuseVisibility &= size == tile;
            gl.glViewport(0, 0, w * factor, h * factor);
            gl.glClearNamedFramebufferfv(fbo[1], GL_COLOR, 0, params.mask ? zero : background);
            // The final inspection pass includes clear tools without altering the board mask.
            for (std::size_t pass = 0; pass < passes + (focus != nullptr); ++pass) {
                const bool accent = pass == passes;
                const std::size_t i = accent ? std::size_t(focus - scene.layers.data()) : pass;
                const auto *layer = scene.layers.empty() ? nullptr : &scene.layers[i];
                if (layer && (!layer->visible || !layer->opacity)) {
                    continue;
                }
                auto &renderer = layer ? *children[i] : *this;
                p.filterGroups = layer && !layer->groups.empty();
                p.highlight = accent ? layer->focusCode : 0u;
                if ((p.filterGroups || accent) && !renderer.bindFeatures(*layer)) {
                    return false;
                }
                gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo[0]);
                gl.glDepthMask(GL_TRUE);
                gl.glClearBufferfv(GL_COLOR, 0, zero);
                gl.glClearBufferfv(GL_DEPTH, 0, zero);
                if (!renderer.drawBatch(layer ? *layer->geometry : scene, p)) {
                    return false;
                }
                const auto stats = renderer.stats();
                if (stats.selection == DrawSelection::None) {
                    continue;
                }
                totals.selection = stats.selection;
                totals.instances += stats.instances;
                totals.reused |= stats.reused;
                totals.indirect |= stats.indirect;
                gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo[1]);
                gl.glEnable(GL_BLEND);
                gl.glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                const bool styled = layer && !params.mask;
                const QColor color = accent ? QColor::fromRgb(Layer::accent) : styled ? layer->color : QColor(Qt::white);
                const int opacity = !styled || accent ? 100 : focus ? layer->dimOpacity() : layer->opacity;
                if (!quad(textures[0], 0, 0, 0, color, opacity * .01f)) {
                    return false;
                }
            }
            gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, output);
            gl.glDisable(GL_BLEND);
            gl.glViewport(x, y, w, h);
            if (!quad(textures[2], factor, x, y, Qt::white, 1)) {
                return false;
            }
        }
    }
    lastFrame = totals;
    return true;
}

} // namespace GerbLens
