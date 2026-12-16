// Adapted from Eric Lengyel's Slug pixel shader, Copyright 2017 Eric Lengyel (MIT, see LICENSE-SLUG).
// Both directions share one solver. Swap x and y for vertical rays and reverse their winding contribution.
float2 pathRay(uint index, float2 samplePoint, float scale, bool vertical) {
#if defined(PETAFAB_WEBGPU) || defined(PETAFAB_WEBGL)
    uint2 bandRange = uint2(pathWord(index).xy);
    uint count = bandRange.y;
#else
    PathBand band = root.paths[index];
    uint count = band.count;
#endif
    float winding = 0.0, weight = 0.0;
    for (uint j = 0; j < count; ++j) {
#if defined(PETAFAB_WEBGPU) || defined(PETAFAB_WEBGL)
        uint offset = bandRange.x + 2 * j;
        float4 ab = pathWord(offset);
        PathCurve curve = {ab.xy, ab.zw, pathWord(offset + 1).xy};
#else
        PathCurve curve = band.curves[j];
#endif
        float2 p = curve.a - samplePoint, q = curve.b - samplePoint, r = curve.c - samplePoint;
        if (vertical) { p = p.yx; q = q.yx; r = r.yx; }
        if (max(p.x, max(q.x, r.x)) * scale < -0.5) break;
        uint signs = (asuint(p.y) >> 31) | ((asuint(q.y) >> 30) & 2u) | ((asuint(r.y) >> 29) & 4u);
        uint roots = (0x2E74u >> signs) & 0x101u;
        if (roots == 0u) continue;
        float2 a = p - 2.0 * q + r, b = p - q;
        float2 t;
        if (abs(a.y) < 1.0 / 65536.0) {
            if (b.y == 0.0) continue;
            t = (0.5 * p.y / b.y).xx;
        } else {
            float d = sqrt(max(b.y * b.y - a.y * p.y, 0.0));
            t = (b.y + float2(-d,d)) / a.y;
        }
        float2 hits = ((a.x * t - 2.0 * b.x) * t + p.x) * scale;
        if ((roots & 1u) != 0u) {
            winding += saturate(hits.x + 0.5);
            weight = max(weight, saturate(1.0 - abs(hits.x) * 2.0));
        }
        if ((roots & 0x100u) != 0u) {
            winding -= saturate(hits.y + 0.5);
            weight = max(weight, saturate(1.0 - abs(hits.y) * 2.0));
        }
    }
    return float2(vertical ? -winding : winding, weight);
}

float slugCoverage(uint first, float4 bands, float2 samplePoint, float2 pixelsPerUnit) {
    uint2 index = uint2(clamp(samplePoint * bands.xy + bands.zw, 0.0, float(pathBands - 1)));
    float2 h = pathRay(first + index.y, samplePoint, pixelsPerUnit.x, false);
    float2 v = pathRay(first + pathBands + index.x, samplePoint, pixelsPerUnit.y, true);
    float weighted = abs(h.x * h.y + v.x * v.y) / max(h.y + v.y, 1.0 / 65536.0);
    return saturate(max(weighted, min(abs(h.x), abs(v.x))));
}
