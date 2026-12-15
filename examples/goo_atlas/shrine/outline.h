#pragma once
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


// Each ray can stop as soon as a band entry is behind the sample.
inline uint32 band_order(const CurvePath& path, uint32 axis, float min_value, float max_value, uint32* order) {
    const uint32 cross = 1 - axis;
    uint32 count = 0;
    float ends[CurvePath::limit];
    for (uint32 k = 0; k < path.count; ++k) {
        const PathCurve& p = path.curves[k];
        const float a = p.a[cross], b = p.b[cross], c = p.c[cross];
        if ((a == b && b == c) || fminf(a, fminf(b,c)) > max_value || fmaxf(a, fmaxf(b,c)) < min_value) continue;
        const float end = fmaxf(p.a[axis], fmaxf(p.b[axis], p.c[axis]));
        uint32 j = count++;
        while (j && ends[j-1] < end) {
            order[j] = order[j-1];
            ends[j] = ends[j-1];
            --j;
        }
        ends[j] = end;
        order[j] = k;
    }
    return count;
}
