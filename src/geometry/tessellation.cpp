#include "tessellation.h"

#include <QtCore/qt_windows.h>
#include <GL/glu.h>
#include <array>
#include <deque>
#include <stdexcept>

namespace GerbLens {
namespace {

struct Mesh {
    std::deque<std::array<double, 3>> vertices;
    std::vector<TrianglePOD> triangles;
    Vector2Dd points[3];
    unsigned count = 0;
    bool failed = false;
};

void CALLBACK vertex(void *coords, void *context) noexcept {
    auto &mesh = *static_cast<Mesh *>(context);
    const auto *p = static_cast<double *>(coords);
    mesh.points[mesh.count++] = {p[0], p[1]};
    if (mesh.count == 3) {
        mesh.count = 0;
        auto [a, b, c] = mesh.points;
        try {
            if (Vector2Dd::Cross(b - a, c - a) != 0) {
                mesh.triangles.push_back({a, b, c, 0, 0});
            }
        }
        catch (...) {
            mesh.failed = true;
        }
    }
}

void CALLBACK combine(double p[3], void *[4], float[4], void **out, void *context) noexcept {
    auto &mesh = *static_cast<Mesh *>(context);
    try {
        mesh.vertices.push_back({p[0], p[1], 0});
        *out = mesh.vertices.back().data();
    }
    catch (...) {
        mesh.failed = true;
        *out = nullptr;
    }
}

void CALLBACK error(GLenum, void *context) {
    static_cast<Mesh *>(context)->failed = true;
}

void CALLBACK edge(GLboolean) {}

} // namespace

std::vector<TrianglePOD> tessellate(const QPainterPath &path) {
    Mesh mesh;
    std::unique_ptr<GLUtesselator, decltype(&gluDeleteTess)> tess(gluNewTess(), gluDeleteTess);
    if (!tess) {
        throw std::bad_alloc();
    }
    auto *t = tess.get();
    using Callback = void (CALLBACK *)();
    // Installing an edge flag callback requests independent triangles, not fans or strips.
    gluTessCallback(t, GLU_TESS_EDGE_FLAG, reinterpret_cast<Callback>(edge));
    gluTessCallback(t, GLU_TESS_VERTEX_DATA, reinterpret_cast<Callback>(vertex));
    gluTessCallback(t, GLU_TESS_COMBINE_DATA, reinterpret_cast<Callback>(combine));
    gluTessCallback(t, GLU_TESS_ERROR_DATA, reinterpret_cast<Callback>(error));
    gluTessNormal(t, 0, 0, 1);
    gluTessProperty(t, GLU_TESS_WINDING_RULE,
                    path.fillRule() == Qt::OddEvenFill ? GLU_TESS_WINDING_ODD : GLU_TESS_WINDING_NONZERO);
    gluTessBeginPolygon(t, &mesh);
    for (const auto &polygon : path.toSubpathPolygons()) {
        gluTessBeginContour(t);
        for (const auto &p : polygon) {
            mesh.vertices.push_back({p.x(), p.y(), 0});
            auto *v = mesh.vertices.back().data();
            gluTessVertex(t, v, v);
        }
        gluTessEndContour(t);
    }
    gluTessEndPolygon(t);
    if (mesh.failed || mesh.count) {
        throw std::runtime_error("Could not triangulate a filled contour.");
    }
    return std::move(mesh.triangles);
}

} // namespace GerbLens
