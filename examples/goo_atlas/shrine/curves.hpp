// Store bands in descending ray-axis order so the shader can stop at the first curve behind a pixel.
struct PathStore {
    static constexpr uint32 capacity = 1024;
    static constexpr uint32 curve_capacity = 131072;
    static constexpr uint32 storage = capacity * 2 * pathBands * sizeof(PathBand) + curve_capacity * sizeof(PathCurve);
    GpuCpuRange<PathBand> bands{};
    GpuCpuRange<PathCurve> curves{};
    uint32 paths = 0, used = 0;

    void init(BumpAllocator& memory) {
        bands = memory.allocate<PathBand>(capacity * 2 * pathBands);
        curves = memory.allocate<PathCurve>(curve_capacity);
    }

    // Publish a new immutable range. Old ranges remain addressable until the last frame drains.
    bool append(const CurvePath& path, float4 bounds, uint32& first) {
        if (paths == capacity) return false;
        first = paths * 2 * pathBands;
        uint32 tail = used;
        for (uint32 axis = 0; axis < 2; ++axis) {
            const uint32 cross = 1 - axis;
            const float low = bounds[cross], step = (bounds[cross+2] - low) / pathBands;
            for (uint32 i = 0; i < pathBands; ++i) {
                const float min_value = low + step * i - 1.f/1024.f;
                const float max_value = low + step * (i + 1) + 1.f/1024.f;
                uint32 order[CurvePath::limit], count = 0;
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
                if (tail + count > curve_capacity) return false;
                bands.cpu[first + axis * pathBands + i] = {curves.gpu + tail, count, 0};
                for (uint32 j = 0; j < count; ++j) curves.cpu[tail++] = path.curves[order[j]];
            }
        }
        used = tail;
        ++paths;
        return true;
    }
};

struct FontOutline {
    CurvePath path;
    float2 pen;
    float unit;

    float2 point(const FT_Vector* v) const { return {v->x * unit, v->y * unit}; }
    static int move(const FT_Vector* to, void* data) {
        FontOutline& self = *static_cast<FontOutline*>(data);
        self.pen = self.point(to);
        return 0;
    }
    static int quadratic(const FT_Vector* control, const FT_Vector* to, void* data) {
        FontOutline& self = *static_cast<FontOutline*>(data);
        const float2 start = self.pen;
        self.pen = self.point(to);
        return !self.path.add(start, self.point(control), self.pen);
    }
    static int line(const FT_Vector* to, void* data) { return quadratic(to, to, data); }
    static int cubic(const FT_Vector*, const FT_Vector*, const FT_Vector*, void*) { return 1; }
};

struct OutlineGlyph {
    FT_Face face;
    uint32 glyph, first;
    float4 bounds;
};

// Font identity and glyph index select geometry. Font size and position belong to the instance.
struct FontPaths {
    OutlineGlyph entries[PathStore::capacity];
    uint32 count = 0;

    const OutlineGlyph* get(PathStore& store, FT_Face face, uint32 glyph) {
        for (uint32 i = 0; i < count; ++i) {
            const OutlineGlyph& entry = entries[i];
            if (entry.face == face && entry.glyph == glyph) return entry.first == ~0u ? nullptr : &entry;
        }
        if (count == PathStore::capacity) return nullptr;
        OutlineGlyph& entry = entries[count++];
        entry = {face, glyph, ~0u, {}};
        if (!face->units_per_EM || FT_Load_Glyph(face, glyph, FT_LOAD_NO_SCALE | FT_LOAD_NO_BITMAP) || face->glyph->format != FT_GLYPH_FORMAT_OUTLINE)
            return nullptr;
        FT_Outline& outline = face->glyph->outline;
        if (!outline.n_points) { entry.first = 0; return &entry; }
        if (outline.flags & FT_OUTLINE_EVEN_ODD_FILL) return nullptr;
        FontOutline source;
        source.unit = 1.f / face->units_per_EM;
        const FT_Outline_Funcs funcs{FontOutline::move, FontOutline::line, FontOutline::quadratic, FontOutline::cubic, 0, 0};
        if (FT_Outline_Decompose(&outline, &funcs, &source)) return nullptr;
        FT_BBox box;
        FT_Outline_Get_CBox(&outline, &box);
        const float u = source.unit;
        entry.bounds = {box.xMin*u, box.yMin*u, box.xMax*u, box.yMax*u};
        uint32 first;
        if (!store.append(source.path, entry.bounds, first)) return nullptr;
        entry.first = first;
        return &entry;
    }
};
