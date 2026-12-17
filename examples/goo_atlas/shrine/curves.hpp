// Store bands in descending ray-axis order so the shader can stop at the first curve behind a pixel.
struct PathStore {
    static constexpr uint32 capacity = 1024;
    static constexpr uint32 curve_capacity = 131072;
    static constexpr uint32 storage = capacity * 2 * pathBands * sizeof(PathBand) + curve_capacity * sizeof(PathCurve);
    GpuCpuRange<PathBand> bands{};
    GpuCpuRange<PathCurve> curves{};
    uint32 paths = 0, used = 0;

    bool text = false;

    void init(BumpAllocator& memory, bool enable_text) {
        text = enable_text;
        bands = memory.allocate<PathBand>(capacity * 2 * pathBands);
        curves = memory.allocate<PathCurve>(curve_capacity);
    }

    // Publish a new immutable range. Old ranges remain addressable until the last frame drains.
    bool append(const CurvePath& path, float4 bounds, uint32& first, bool geometry = false) {
        // Leave room for authored paths when text reaches its bitmap fallback.
        if (paths >= (geometry ? capacity : capacity - 128)) return false;
        first = paths * 2 * pathBands;
        uint32 tail = used;
        for (uint32 axis = 0; axis < 2; ++axis) {
            const uint32 cross = 1 - axis;
            const float low = bounds[cross], step = (bounds[cross+2] - low) / pathBands;
            for (uint32 i = 0; i < pathBands; ++i) {
                const float min_value = low + step * i - 1.f/1024.f;
                const float max_value = low + step * (i + 1) + 1.f/1024.f;
                uint32 order[CurvePath::limit];
                const uint32 count = band_order(path, axis, min_value, max_value, order);
                if (tail + count > (geometry ? curve_capacity : curve_capacity - 16384)) return false;
                bands.cpu[first + axis * pathBands + i] = {curves.gpu + tail, count, 0};
                for (uint32 j = 0; j < count; ++j) curves.cpu[tail++] = path.curves[order[j]];
            }
        }
        used = tail;
        ++paths;
        return true;
    }
};

#include "font_outline.h"
