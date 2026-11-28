// LightClusters.hpp
// Clustered lights: which point, spot and area lights reach each part of the view, so that a
// pixel adds up only the lights that can reach it instead of every light in the scene.
//
// The view is cut into tiles across the screen (about 64 pixels square) and, in depth, into
// slices that grow with distance (each a fixed factor deeper than the one before: near the
// camera, where things are big on screen, they are thin). Each tile of each slice is a cluster.
// Every frame each light's reach (a sphere, a tighter one round a spot light's cone) is
// tested against the clusters it can touch, and the lights of each cluster are written in a
// list the shaders read (MMBufferClusters). Directional lights reach everything: they are kept
// apart, first in the lights, and every pixel adds them up (FrameUniforms::globalLightCount).
#pragma once

#include "Math/Math.hpp"
#include "Rendering/GPUTypes.hpp"

#include <cstdint>
#include <vector>

namespace molten {

class LightClusters {
public:
    static constexpr int kSlices = 24;          // in depth
    static constexpr int kMostTilesAcross = 32; // along the longer side of the picture
    static constexpr int kSmallestTile = 64;    // pixels

    /// Puts lights [first, count) into the clusters of this view, a picture of `width` by
    /// `height` pixels, and fills in the frame's clusterGrid and clusterDepth.
    void build(const gpu::LightData* lights, int first, int count, const Mat4& view, const Mat4& projection,
               float nearPlane, float farPlane, int width, int height, gpu::FrameUniforms& frame);

    /// What MMBufferClusters holds: for each cluster the index in this array of its first light
    /// and how many it has, then those indices (into the LightData array).
    const std::vector<uint32_t>& data() const { return data_; }

    /// Clusters with at least one light, and the most lights any one has: for the statistics.
    int clustersLit() const { return clustersLit_; }
    int mostInOne() const { return mostInOne_; }

private:
    struct Box {
        Vec3 low, high;   // in the view's axes (it looks down -z)
    };
    void ensureBoxes(const Mat4& projection, float near, float far, int tilesX, int tilesY);

    std::vector<Box> boxes_;
    Mat4 boxesProjection_{};
    float boxesNear_ = 0, boxesFar_ = 0;
    int boxesX_ = 0, boxesY_ = 0;

    std::vector<uint32_t> data_;
    std::vector<uint32_t> counts_;
    std::vector<uint64_t> pairs_;       // cluster << 32 | light, before they are sorted into lists
    int clustersLit_ = 0, mostInOne_ = 0;
};

}  // namespace molten
