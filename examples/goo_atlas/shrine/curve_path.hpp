#pragma once
#include "../atlas_shared.h"

#include "outline.h"

// Window-owned unit-square outline. The first draw publishes its band range.
struct SceneOutline {
    CurvePath path;
    uint32 ink = 0, first = ~0u;
    const float* scales = nullptr;
    uint32 samples = 0, hz = 0;
    uint64 epoch_ns = 0;
};
