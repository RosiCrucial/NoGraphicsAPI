#pragma once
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
