#ifndef GEOMETRYBATCH_H
#define GEOMETRYBATCH_H

#include "bvh.h"

#include <cassert>
#include <span>
#include <utility>
#include <vector>

namespace GerbLens {

template<typename T>
class GeometryBatch {
public:
    std::span<const T> shapes() const {
        return data;
    }

    const BVH &bvh() const {
        return tree;
    }

private:
    friend struct SceneGeometry;

    GeometryBatch(std::vector<T> shapes, std::vector<AABB> bounds):
        data(std::move(shapes)),
        tree(std::move(bounds)) {
        assert(data.size() == tree.bounds().size());
    }

    std::vector<T> data;
    BVH tree;
};

} // namespace GerbLens

#endif // GEOMETRYBATCH_H
