#include "resident.hpp"

int main()
{
    // Ordinary CPU test storage stands in for a write-only heap mapping.
    alignas(16) static byte bytes[ResidentQuads::bytes];
    gpu::BumpAllocator memory({.cpu = bytes, .size = sizeof(bytes)});
    ResidentQuads bank;
    bank.init(memory);
    Quad pair[2] = {{.bounds = {0, 0, 8, 16}}, {.bounds = {10, 0, 18, 16}}};
    for (uint32 n = 0; n < ResidentQuads::pages; ++n)
        bank.group(n * ResidentQuads::limit, pair, 2, n + 1);
    if (bank.written != 1) return 1;
    bank.moved = 0;
    for (Quad& q : pair) { q.bounds.y += 17; q.bounds.w += 17; }
    const float2 translation = bank.group(0, pair, 2, ResidentQuads::pages + 1);
    if (translation.y != 17 || bank.written != 1 || bank.moved) return 2;
    pair[1].fill.x = 1;
    bank.group(0, pair, 2, ResidentQuads::pages + 1);
    if (bank.written != 2 || bank.moved != 1) return 3;

    // Turn the entire table over repeatedly. A hot slot remains live while
    // all other slots change on every frame. None can be reused early.
    const uint32 hot = bank.mirror[0].slot;
    static uint64 last[ResidentQuads::capacity]{};
    for (uint64 frame = 6; frame < 38; ++frame)
    {
        if (bank.place(pair[0], frame).slot != hot) return 4;
        for (uint32 i = 1; i < ResidentQuads::limit; ++i)
        {
            Quad q{.radius = float(frame * ResidentQuads::limit + i), .page = (i % ResidentQuads::outlines) * (2 * pathBands), .textured = atlasPath};
            const uint32 slot = bank.place(q, frame).slot;
            if (slot == hot || last[slot] + ResidentQuads::pages > frame) return 5;
            last[slot] = frame;
            if (bank.place(q, frame).slot != slot) return 6;
        }
    }
    return 0;
}
