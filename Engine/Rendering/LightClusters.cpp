#include "Rendering/LightClusters.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>

namespace molten {

namespace {

struct Reach {
    Vec3 center;   // in the view's axes
    float radius;
};

// The smallest sphere easily found round all a light can reach. A spot light reaches the part of
// the sphere of its range that is inside its cone: a sphere round that cone is much smaller.
Reach reachOf(const gpu::LightData& light) {
    Vec3 position = light.position;
    float range = light.range;
    if (light.type == gpu::MMLightArea) {
        // Its light is measured from the nearest point of its rectangle.
        float halfDiagonal = 0.5f * std::sqrt(light.areaWidth * light.areaWidth + light.areaHeight * light.areaHeight);
        return Reach{position, range + halfDiagonal};
    }
    if (light.type == gpu::MMLightSpot) {
        // LightData keeps 1 / (cos inner - cos outer) and -cos outer times that: cos outer is
        // -spotOffset / spotScale.
        float cosOuter = light.spotScale != 0 ? -light.spotOffset / light.spotScale : -1.0f;
        if (cosOuter > 0.0f) {          // a cone narrower than half the sphere
            Vec3 axis = light.direction;
            float sinOuter = std::sqrt(std::max(0.0f, 1.0f - cosOuter * cosOuter));
            if (cosOuter >= 0.70710678f) {
                // Narrow: a sphere through its tip and round its far edge.
                float radius = range / (2.0f * cosOuter);
                return Reach{position + axis * radius, radius};
            }
            // Wide: the sphere round the circle where its cone meets its range.
            return Reach{position + axis * (range * cosOuter), range * sinOuter};
        }
    }
    return Reach{position, range};
}

// Whether a sphere touches a box (both in the same axes).
bool touches(const Reach& reach, Vec3 low, Vec3 high) {
    Vec3 nearest = simd::clamp(reach.center, low, high);
    Vec3 away = nearest - reach.center;
    return simd::dot(away, away) <= reach.radius * reach.radius;
}

Vec3 unproject(const Mat4& inverseProjection, float x, float y, float z) {
    Vec4 p = inverseProjection * Vec4{x, y, z, 1.0f};
    return Vec3{p.x, p.y, p.z} / p.w;
}

bool sameMatrix(const Mat4& a, const Mat4& b) { return std::memcmp(&a, &b, sizeof(Mat4)) == 0; }

}  // namespace

void LightClusters::ensureBoxes(const Mat4& projection, float near, float far, int tilesX, int tilesY) {
    if (!boxes_.empty() && sameMatrix(projection, boxesProjection_) && near == boxesNear_ && far == boxesFar_ &&
        tilesX == boxesX_ && tilesY == boxesY_) {
        return;
    }
    boxesProjection_ = projection;
    boxesNear_ = near;
    boxesFar_ = far;
    boxesX_ = tilesX;
    boxesY_ = tilesY;
    boxes_.resize(size_t(tilesX) * size_t(tilesY) * size_t(kSlices));

    const Mat4 inverse = simd::inverse(projection);
    const float perSlice = std::log(far / near) / float(kSlices);
    for (int y = 0; y < tilesY; y++) {
        for (int x = 0; x < tilesX; x++) {
            // The tile's corners on the screen (-1 to 1, y up; tile 0 is at the top), each a line of
            // sight from the near plane (depth 0) to the far plane (depth 1). An orthographic view's
            // lines are parallel, a perspective one's meet at the eye: the same sums do for both.
            float x0 = -1.0f + 2.0f * float(x) / float(tilesX), x1 = -1.0f + 2.0f * float(x + 1) / float(tilesX);
            float y0 = 1.0f - 2.0f * float(y + 1) / float(tilesY), y1 = 1.0f - 2.0f * float(y) / float(tilesY);
            Vec3 nearCorner[4], farCorner[4];
            const float cx[4] = {x0, x1, x0, x1}, cy[4] = {y0, y0, y1, y1};
            for (int c = 0; c < 4; c++) {
                nearCorner[c] = unproject(inverse, cx[c], cy[c], 0.0f);
                farCorner[c] = unproject(inverse, cx[c], cy[c], 1.0f);
            }
            for (int s = 0; s < kSlices; s++) {
                float d0 = near * std::exp(perSlice * float(s));
                float d1 = s == kSlices - 1 ? far : near * std::exp(perSlice * float(s + 1));
                Box box{Vec3{1e30f, 1e30f, 1e30f}, Vec3{-1e30f, -1e30f, -1e30f}};
                for (int c = 0; c < 4; c++) {
                    float depthNear = -nearCorner[c].z, depthFar = -farCorner[c].z;
                    float span = depthFar - depthNear;
                    for (float d : {d0, d1}) {
                        float t = span != 0 ? (d - depthNear) / span : 0.0f;
                        Vec3 p = nearCorner[c] + (farCorner[c] - nearCorner[c]) * t;
                        box.low = simd::min(box.low, p);
                        box.high = simd::max(box.high, p);
                    }
                }
                boxes_[(size_t(s) * size_t(tilesY) + size_t(y)) * size_t(tilesX) + size_t(x)] = box;
            }
        }
    }
}

void LightClusters::build(const gpu::LightData* lights, int first, int count, const Mat4& view, const Mat4& projection,
                          float nearPlane, float farPlane, int width, int height, gpu::FrameUniforms& frame) {
    clustersLit_ = 0;
    mostInOne_ = 0;
    width = std::max(width, 1);
    height = std::max(height, 1);
    const int tile = std::max(kSmallestTile, (std::max(width, height) + kMostTilesAcross - 1) / kMostTilesAcross);
    const int tilesX = (width + tile - 1) / tile, tilesY = (height + tile - 1) / tile;
    const size_t clusterCount = size_t(tilesX) * size_t(tilesY) * size_t(kSlices);

    const bool perspective = projection.columns[2].w != 0.0f;
    // The slices start a little in front of the camera (a log of 0 is no number) and end where
    // the farthest light stops reaching, or the far plane: past them a pixel has no lights of these.
    const float near = std::max(nearPlane, 0.05f);
    const float clipAt = perspective ? std::max(nearPlane, 0.001f) : -1e30f;    // in front of the eye

    std::vector<Reach> reaches;
    reaches.reserve(size_t(std::max(count - first, 0)));
    std::vector<int> indices;
    indices.reserve(reaches.capacity());
    float farthest = 0.0f;
    for (int i = first; i < count; i++) {
        if (lights[i].type == gpu::MMLightDirectional) continue;
        Reach reach = reachOf(lights[i]);
        Vec4 c = view * Vec4{reach.center.x, reach.center.y, reach.center.z, 1.0f};
        reach.center = Vec3{c.x, c.y, c.z};
        reach.radius *= 1.001f;                      // (a pixel just on the edge of a cluster is not missed)
        float depthNear = -reach.center.z - reach.radius, depthFar = -reach.center.z + reach.radius;
        if (depthFar <= std::max(nearPlane, 0.0f) || depthNear >= farPlane) continue;   // behind the camera, or beyond what it sees
        farthest = std::max(farthest, depthFar);
        reaches.push_back(reach);
        indices.push_back(i);
    }
    const float far = std::min(farPlane, std::max(farthest, near * 1.01f));

    if (reaches.empty() || far <= near) {
        // No light to put in them. The last number says there are no clusters at all, which is
        // what the shaders need to hear: they then add up every light there is, and read none of
        // this (there is nothing here to read -- and with no clustered light, every light there
        // is is a directional one, which reaches every pixel anyway).
        frame.clusterGrid = simd::uint4{uint32_t(tilesX), uint32_t(tilesY), uint32_t(kSlices), 0u};
        frame.clusterDepth = simd::float4{near, 1.0f, 0.0f, 0.0f};
        data_.assign(2, 0u);
        return;
    }
    frame.clusterGrid = simd::uint4{uint32_t(tilesX), uint32_t(tilesY), uint32_t(kSlices), 1u};
    const float slicesPerLog = float(kSlices) / std::log(far / near);
    frame.clusterDepth = simd::float4{near, slicesPerLog, far, 0.0f};
    ensureBoxes(projection, near, far, tilesX, tilesY);

    auto sliceOf = [&](float depth) {
        if (depth <= near) return 0;
        return std::clamp(int(std::floor(std::log(depth / near) * slicesPerLog)), 0, kSlices - 1);
    };

    counts_.assign(clusterCount, 0u);
    pairs_.clear();
    for (size_t k = 0; k < reaches.size(); k++) {
        const Reach& reach = reaches[k];
        int s0 = sliceOf(-reach.center.z - reach.radius), s1 = sliceOf(-reach.center.z + reach.radius);

        // Which tiles it covers: the corners of a box round its sphere (cut off at the near plane,
        // so that none is behind the eye) as they are seen on the screen.
        Vec3 low = reach.center - reach.radius, high = reach.center + reach.radius;
        high.z = std::min(high.z, -clipAt);
        float minX = 1e30f, maxX = -1e30f, minY = 1e30f, maxY = -1e30f;
        for (int c = 0; c < 8; c++) {
            Vec4 p{(c & 1) ? high.x : low.x, (c & 2) ? high.y : low.y, (c & 4) ? high.z : low.z, 1.0f};
            Vec4 clip = projection * p;
            float w = std::max(clip.w, 1e-6f);
            minX = std::min(minX, clip.x / w), maxX = std::max(maxX, clip.x / w);
            minY = std::min(minY, clip.y / w), maxY = std::max(maxY, clip.y / w);
        }
        if (maxX < -1.0f || minX > 1.0f || maxY < -1.0f || minY > 1.0f) continue;     // off the screen
        int x0 = std::clamp(int(std::floor((minX * 0.5f + 0.5f) * float(tilesX))), 0, tilesX - 1);
        int x1 = std::clamp(int(std::floor((maxX * 0.5f + 0.5f) * float(tilesX))), 0, tilesX - 1);
        int y0 = std::clamp(int(std::floor((0.5f - maxY * 0.5f) * float(tilesY))), 0, tilesY - 1);   // tile 0 at the top
        int y1 = std::clamp(int(std::floor((0.5f - minY * 0.5f) * float(tilesY))), 0, tilesY - 1);

        for (int s = s0; s <= s1; s++) {
            for (int y = y0; y <= y1; y++) {
                for (int x = x0; x <= x1; x++) {
                    size_t cluster = (size_t(s) * size_t(tilesY) + size_t(y)) * size_t(tilesX) + size_t(x);
                    const Box& box = boxes_[cluster];
                    if (!touches(reach, box.low, box.high)) continue;
                    counts_[cluster]++;
                    pairs_.push_back(uint64_t(cluster) << 32 | uint64_t(uint32_t(indices[k])));
                }
            }
        }
    }

    // The lists, one after another, after the first light and count of each cluster.
    data_.resize(clusterCount * 2 + pairs_.size());
    uint32_t next = uint32_t(clusterCount * 2);
    for (size_t c = 0; c < clusterCount; c++) {
        data_[c * 2] = next;
        data_[c * 2 + 1] = 0;
        next += counts_[c];
        if (counts_[c] > 0) clustersLit_++;
        mostInOne_ = std::max(mostInOne_, int(counts_[c]));
    }
    for (uint64_t pair : pairs_) {
        size_t cluster = size_t(pair >> 32);
        data_[data_[cluster * 2] + data_[cluster * 2 + 1]++] = uint32_t(pair & 0xffffffffu);
    }
}

}  // namespace molten
