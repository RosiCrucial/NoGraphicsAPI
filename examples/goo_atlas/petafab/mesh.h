#pragma once
#include <stdint.h>

namespace petafab
{
    enum class Upload { none, patch, full };

    // Owner thread only. Revision zero samples. A nonzero revision retires
    // a completed matching bank and returns its former size, or zero on a miss.
    struct MeshResidency
    {
        uint64_t bytes, revision;
        bool pending;
    };
    using MeshProbe = MeshResidency (*)(void*, uint64_t instance, uint64_t evict_revision);

    // Borrowed until the next publication. One instance has immutable topology.
    // A complete CPU image lets a new or lagging consumer skip intermediate edits.
    struct MeshView
    {
        const void* points;
        const unsigned* indices;
        const unsigned* edits;
        unsigned vertices, count, changed;
        uint64_t instance, revision;
        const char* shaders;
        const void* root;
        unsigned root_bytes;

        Upload update(uint64_t previous, uint64_t applied) const
        {
            if (instance != previous) return Upload::full;
            if (revision == applied) return Upload::none;
            if (revision == applied + 1 && changed && edits) return Upload::patch;
            return Upload::full;
        }
    };
}
