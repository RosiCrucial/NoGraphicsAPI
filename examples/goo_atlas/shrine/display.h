// A window owns its compiled list. Source indices are valid for one prepared scene.
// Only geometry, paint and hit records live here. No device handles or GPU reads.
#pragma once
#include "foil_input.h"
#include <math.h>
#include <stdlib.h>

namespace goo_display {
    using Op = foil_input::Display;

    struct Box
    {
        float x, y, w, h;
        Box intersect(Box b) const
        {
            float l = fmaxf(x, b.x), t = fmaxf(y, b.y);
            return { l, t, fmaxf(0, fminf(x + w, b.x + b.w) - l), fmaxf(0, fminf(y + h, b.y + b.h) - t) };
        }
        bool contains(float px, float py) const
        {
            return foil_input::inside(px, py, x, y, w, h);
        }
    };

    struct Tint
    {
        float r, g, b, a;
    };
    inline Tint rgba(int color, float opacity = 1)
    {
        if (color < 0)
            return {};
        return { float((color >> 16) & 255) / 255 * opacity, float((color >> 8) & 255) / 255 * opacity, float(color & 255) / 255 * opacity, opacity };
    }

    // Same payload as the shader Quad. Keep it on the CPU until submission.
    struct Tile
    {
        float x0, y0, x1, y1, u0 = 0, v0 = 0, u1 = 0, v1 = 0;
        Tint fill, stroke;
        float radius, border;
        unsigned page = 0, kind;
    };
    static_assert(sizeof(Tile) == 80);

    // The three packed RGB words fit exactly in float32. Ink preserves the
    // glyph UVs, band transform and page. All glyphs share one paint space.
    struct Effect
    {
        float mode, stop, angle, period, width, opacity;
        int from, via, to;
        float program;

        bool ink() const { return mode >= 6 && mode <= 8; }

        void apply(Tile& t, Box b, double ms) const
        {
            if (mode == 4 || mode == 5)
            {
                t.fill = rgba(from, fminf(1, fmaxf(0, opacity * .001f)));
                t.u0 = fminf(64, fmaxf(0, width));
                t.kind = mode == 4 ? 18 : 19;
                return;
            }
            if (mode < 1 || mode > 8 || (ink() && t.kind != 1 && t.kind != 11)) return;
            const unsigned slot = program >= 1 && program <= 29 ? unsigned(program) + 2u : unsigned(mode) - (ink() ? 6u : 1u);
            const double turn = angle / 360.0 + (period > 0 ? ms / period : 0);
            const unsigned phase = unsigned((turn - floor(turn)) * 4096) & 4095;
            const unsigned split = unsigned(fminf(1000, fmaxf(0, stop)));
            // Low five bits select box / bitmap / path. Upper bits carry
            // paint slot (5), phase (12) and stop position (10).
            const unsigned code = (slot << 5) | (phase << 10) | (split << 22);
            t.fill = {float(from), float(via), float(to), b.w};
            if (ink())
            {
                t.kind = code | (t.kind == 1 ? 16u : 17u);
                t.radius = b.x + b.w * .5f;
                t.border = b.y + b.h * .5f;
            }
            else
            {
                t.kind = code | 15u;
                t.border = width;
            }
        }
    };

    struct Command
    {
        int source;
        Op op;
        Box box, clip, visible;
        Tile base;
        bool inherit_stroke;
        float opacity;
        int focus, pressed;

        void background(
            int fill,
            int stroke,
            int focused,
            int down,
            int end,
            float alpha,
            float end_alpha,
            float stop,
            float radius,
            float border,
            float shadow,
            unsigned brush,
            float a,
            float b,
            const float edges[4]
        )
        {
            inherit_stroke = stroke < 0;
            opacity = alpha;
            focus = focused;
            pressed = down;
            base.fill = rgba(fill, alpha);
            base.stroke = inherit_stroke ? base.fill : rgba(stroke, brush == 8 ? end_alpha : 1.f);
            base.radius = radius;
            base.border = border;
            base.kind = brush;
            if (base.kind == 10)
                base.u0 = shadow;
            else if (base.kind == 8)
            {
                base.u0 = edges[0];
                base.v0 = edges[1];
                base.u1 = edges[2];
                base.v1 = edges[3];
            }
            else if (base.kind == 7)
            {
                constexpr double tau = 6.283185307179586;
                base.u0 = float(cos(a * tau));
                base.v0 = float(sin(a * tau));
                base.u1 = -float(cos(b * tau));
                base.v1 = -float(sin(b * tau));
                base.radius = b - a;
            }
            else if (base.kind == 2)
            {
                const Tint c = rgba(end);
                base.u0 = c.r;
                base.v0 = c.g;
                base.u1 = c.b;
                base.v1 = stop;
            }
        }
        Tile resolve(bool ring, bool down, int hover = -1) const
        {
            Tile t = base;
            if (down && pressed >= 0)
                hover = pressed;
            if (hover >= 0)
            {
                t.fill = rgba(hover, opacity);
                if (inherit_stroke)
                    t.stroke = t.fill;
            }
            if (ring && focus >= 0)
            {
                t.stroke = rgba(focus);
                t.border = fmaxf(1, t.border);
            }
            return t;
        }
        // The Foil kernels return local choice parts and absolute range parts.
        int parts(
            Tile out[3],
            bool toggle,
            bool radio,
            bool checked,
            bool mixed,
            int value,
            bool empty,
            int maximum,
            bool inset,
            bool rtl,
            bool standard,
            int ink
        ) const
        {
            const bool range = op == Op::range;
            float r = range ? float(foil_input::thumbInset(box.w, box.h, inset)) : 0;
            float left = box.x + r, right = box.x + box.w - r;
            double thumb = range ? foil_input::thumb(value, left, right, rtl, maximum) : 0;
            int n = 0;
            for (int layer = 0; layer < (range ? 3 : 2); ++layer)
            {
                foil_input::PaintPart part = range ? foil_input::rangePart(layer, left, right, box.y + box.h * .5f, thumb, rtl, r, standard, ink, empty)
                                                   : foil_input::choice(layer, box.h, toggle, radio, checked, mixed);
                if (part.w <= 0 || part.h <= 0)
                    continue;
                float x = (range ? 0 : box.x) + float(part.x), y = (range ? 0 : box.y) + float(part.y);
                out[n++] = { .x0 = x,
                             .y0 = y,
                             .x1 = x + float(part.w),
                             .y1 = y + float(part.h),
                             .fill = rgba(int(part.fill)),
                             .stroke = rgba(int(part.stroke)),
                             .radius = float(part.radius),
                             .border = float(part.border),
                             .kind = part.mark ? 5u : 0u };
            }
            return n;
        }
    };

    struct List
    {
        // Bound fan-out even for enormous logical viewports. Newer candidates
        // precede older ones in every band, including overlapping modal layers.
        static constexpr int bands = 64;
        struct Hit
        {
            int command, previous;
            bool arc;
            float start, end, border;
        };
        Command* commands = nullptr;
        Hit* hits = nullptr;
        int count = 0, capacity = 0;
        int hit_count = 0, hit_capacity = 0;
        int head[bands];
        Box viewport;
        float scale;
        List() = default;
        List(const List&) = delete;
        List& operator=(const List&) = delete;
        ~List()
        {
            free(commands);
            free(hits);
        }

        void begin(int width, int height, int length)
        {
            count = hit_count = 0;
            if (length > capacity)
            {
                capacity = length + length / 4;
                commands = static_cast<Command*>(realloc(commands, capacity * sizeof(Command)));
            }
            for (int& i : head)
                i = -1;
            viewport = { 0, 0, float(width), float(height) };
            scale = 1.f / fmaxf(32, ceilf(viewport.h / bands));
        }
        int band(float y) const
        {
            return int(fminf(bands - 1, fmaxf(0, y * scale)));
        }
        Command* add(int source, Op op, Box box, Box clip, float shadow, bool target, bool arc, float start, float end, float border,
                     bool overscan = false)
        {
            if (count >= capacity || !(box.w > 0 && box.h > 0))
                return nullptr;
            clip = viewport.intersect(clip);
            if (clip.w <= 0 || clip.h <= 0)
                return nullptr;
            const float pad = 3 * shadow;
            const Box visible = clip.intersect({ box.x - pad, box.y - pad, box.w + 2 * pad, box.h + 2 * pad });
            const bool shown = visible.w > 0 && visible.h > 0;
            if (!shown && !overscan) return nullptr;
            if (target && shown)
            {
                const int last = band(visible.y + visible.h);
                const int first = band(visible.y);
                if (hit_count + last - first + 1 > hit_capacity)
                {
                    hit_capacity = 2 * hit_capacity + bands;
                    hits = static_cast<Hit*>(realloc(hits, hit_capacity * sizeof(Hit)));
                }
                for (int i = first; i <= last; ++i)
                {
                    hits[hit_count] = { count, head[i], arc, start, end, border };
                    head[i] = hit_count++;
                }
            }
            Command& c = commands[count++];
            c = {};
            c.source = source;
            c.op = op;
            c.box = box;
            c.clip = clip;
            c.visible = visible;
            c.base.x0 = box.x;
            c.base.y0 = box.y;
            c.base.x1 = box.x + box.w;
            c.base.y1 = box.y + box.h;
            return &c;
        }
        int pick(float x, float y) const
        {
            if (!hit_count || !viewport.contains(x, y))
                return -1;
            for (int h = head[band(y)]; h >= 0; h = hits[h].previous)
            {
                const Hit& hit = hits[h];
                const Command& c = commands[hit.command];
                const Box b = c.box;
                if (!b.contains(x, y) || !c.clip.contains(x, y))
                    continue;
                if (hit.arc)
                {
                    float dx = x - b.x - b.w * .5f, dy = y - b.y - b.h * .5f;
                    double t = atan2(dx, -dy) / 6.283185307179586;
                    if (!foil_input::arc(dx, dy, fminf(b.w, b.h) * .5f, hit.border, t < 0 ? t + 1 : t, hit.start, hit.end))
                        continue;
                }
                return c.source;
            }
            return -1;
        }
    };
} // namespace goo_display
