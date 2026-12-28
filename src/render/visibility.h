#ifndef VISIBILITY_H
#define VISIBILITY_H

namespace GerbLens {

struct AABB;
struct SceneCandidates;
struct SceneGeometry;

enum class DrawSelection {
    None,
    All,
    Subset
};

// Only Subset supplies indices. The other paths may leave out untouched.
DrawSelection selectVisible(const SceneGeometry &scene,
                            const AABB &area,
                            SceneCandidates &out);

} // namespace GerbLens

#endif // VISIBILITY_H
