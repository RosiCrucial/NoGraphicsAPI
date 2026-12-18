#pragma once
#include "../atlas_shared.h"
#include <NoGraphicsAPIUtility/bump_allocator.hpp>
#include <stdlib.h>
#include <string.h>

// Immutable quad slots share the lifetime of the window heap. Every submit
// refers to at most one frame's worth of distinct slots. Recycle only after
// the corresponding window frame timeline wait has completed.
struct ResidentQuads
{
    static constexpr uint32 limit = 8192;
    static constexpr uint32 pages = 4;
    static constexpr uint32 capacity = pages * limit;
    static constexpr uint32 bytes = capacity * (sizeof(Quad) + sizeof(QuadPlacement));
    struct Slot
    {
        Quad quad;
        uint64 last;
        uint32 next;
    };

    gpu::GpuCpuRange<Quad> shapes{};
    gpu::GpuCpuRange<QuadPlacement> placements{};
    QuadPlacement* mirror = nullptr;
    uint32 moved = 0;
    Slot* slots = nullptr;
    // Direct indices for the outline bank and material/width classes.
    static constexpr uint32 outlines = 1024;
    uint32 heads[outlines + 32 * 128]{};
    uint32 cursor = 0, written = 0;
    ResidentQuads() = default;
    ResidentQuads(const ResidentQuads&) = delete;
    ResidentQuads& operator=(const ResidentQuads&) = delete;

    void init(gpu::BumpAllocator& memory)
    {
        shapes = memory.allocate<Quad>(capacity);
        placements = memory.allocate<QuadPlacement>(capacity);
        mirror = static_cast<QuadPlacement*>(malloc(capacity * sizeof(QuadPlacement)));
        for (uint32 i = 0; i < capacity; ++i) mirror[i] = {~0u, 0, 0};
        slots = static_cast<Slot*>(calloc(capacity, sizeof(Slot)));
    }

    ~ResidentQuads()
    {
        free(slots);
        free(mirror);
    }

    uint32& variants(const Quad& q)
    {
        const uint32 path = q.page / (2 * pathBands);
        if (q.textured == atlasPath && path < outlines) return heads[path];
        const float width = q.bounds.z - q.bounds.x;
        return heads[outlines + (q.textured & 31) * 128 + (width > 0 && width < 127 ? uint32(width) : 127)];
    }

    uint32 retain(const Quad& q, uint64 frame, uint32 previous)
    {
        if (previous < capacity && memcmp(&q, &slots[previous].quad, sizeof(q)) == 0)
        {
            slots[previous].last = frame;
            return previous;
        }
        uint32& head = variants(q);
        for (uint32 link = head; link; link = slots[link - 1].next)
        {
            Slot& s = slots[link - 1];
            if (memcmp(&q, &s.quad, sizeof(q)) != 0) continue;
            s.last = frame;
            return link - 1;
        }

        while (slots[cursor].last && slots[cursor].last + pages > frame)
            cursor = (cursor + 1) % capacity;
        const uint32 index = cursor;
        cursor = (cursor + 1) % capacity;
        Slot& s = slots[index];
        if (s.last)
        {
            uint32* link = &variants(s.quad);
            while (*link != index + 1) link = &slots[*link - 1].next;
            *link = s.next;
        }
        s = {.quad = q, .last = frame, .next = head};
        head = index + 1;
        shapes.cpu[index] = q;
        ++written;
        return index;
    }

    QuadPlacement place(Quad q, uint64 frame, uint32 previous = ~0u)
    {
        // Screen-space materials need the original pixel coordinates. Other
        // primitives shade in local space, so translation never changes a slot.
        const uint32 kind = q.textured & 31;
        float x = 0, y = 0;
        if (kind != atlasShimmerGlyph && kind < atlasSurfaceBox)
        {
            x = q.bounds.x;
            y = q.bounds.y;
            q.bounds = {0, 0, q.bounds.z - x, q.bounds.w - y};
        }
        return {.slot = retain(q, frame, previous), .x = x, .y = y};
    }

    // Each placement page belongs to a window frame slot. Its timeline
    // has already completed. A uniformly translated draw changes only the
    // root, even if a different draw before it changed in the same frame.
    float2 group(uint32 offset, const Quad* items, uint32 count, uint64 frame)
    {
        QuadPlacement* previous = mirror + offset;
        float2 delta{};
        for (uint32 i = 0; i < count; ++i)
        {
            const QuadPlacement old = previous[i];
            QuadPlacement p = place(items[i], frame, old.slot);
            if (!i && old.slot == p.slot) delta = {p.x - old.x, p.y - old.y};
            if (old.slot == p.slot && old.x + delta.x == p.x && old.y + delta.y == p.y) continue;
            // A rail or overlay sharing the clip can stay fixed as the group moves.
            p.x -= delta.x;
            p.y -= delta.y;
            placements.cpu[offset + i] = previous[i] = p;
            ++moved;
        }
        return delta;
    }
};
