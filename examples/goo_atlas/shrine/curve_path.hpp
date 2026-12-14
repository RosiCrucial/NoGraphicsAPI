#pragma once
#include "../atlas_shared.h"

// Contours in local, y-up coordinates. Both TrueType and authored quadratic paths can use this layout.
struct CurvePath {
    static constexpr uint32 limit = 512;
    PathCurve curves[limit];
    uint32 count = 0;

    bool add(float2 a, float2 b, float2 c) {
        if (count == limit) return false;
        curves[count++] = {a, b, c};
        return true;
    }
};

// Window-owned unit-square outline. The first draw publishes its band range.
struct SceneOutline {
    CurvePath path;
    uint32 ink = 0, first = ~0u;
    const float* scales = nullptr;
    uint32 samples = 0, hz = 0;
    uint64 epoch_ns = 0;
};
