#pragma once

// Glyph pages, frame backdrops and the cached viewport keep fixed addresses.
// Grow the image suffix before binding it, copying descriptors without moving pixels.
struct SceneImages
{
    static constexpr uint32 first = max_pages + 2 * scene_slots + 1;
    struct Slab
    {
        TextureHeap heap;
        TextureAllocator allocator;
        Slab* next;
        uint32 used;
    };
    struct Image
    {
        char key[65];
        bool material;
        uint64 last, uploaded;
        Slab* slab;
        PlacedTexture placed;
        ResidentBuffers::Slice staging;
        TextureDescriptorHeap* replaced;
    };
    Slab* slabs = nullptr;
    ResidentBuffers uploads;
    Image* slots = nullptr;
    uint32 count = 0, capacity = 0, pending = 0;
    uint64 recording = 0;

    // Replays borrow the last recording and cannot replace any descriptor.
    // The frame ring has retired a recording by its fourth successor, even
    // after an arbitrary number of replays. Uploads can retire earlier.
    void collect(uint64 completed, bool advance)
    {
        if (!advance && !pending) return;
        if (advance) ++recording;
        uint32 live = 0;
        for (uint32 i = 0; i < count; ++i)
        {
            Image& image = slots[i];
            if (!image.slab) continue;
            if (image.staging.owner && image.uploaded <= completed)
            {
                uploads.release(image.staging);
                if (image.replaced) destroy_texture_descriptor_heap(image.replaced);
                image.replaced = nullptr;
                --pending;
            }
            if (image.staging.owner || image.last + scene_slots > recording)
            {
                live = i + 1;
                continue;
            }
            image.slab->allocator.free(image.placed);
            --image.slab->used;
            image = {};
        }
        count = live;
        for (Slab** link = &slabs; *link;)
        {
            Slab* slab = *link;
            if (slab->used) { link = &slab->next; continue; }
            *link = slab->next;
            destroy_texture_heap(slab->heap);
            delete slab;
        }
    }

    ~SceneImages()
    {
        recording += scene_slots;
        collect(~uint64{0}, true);
        free(slots);
    }

    Image* allocate(Device* device, TextureDescriptorHeap*& descriptors, uint32 index, const TextureDesc& desc)
    {
        Slab* slab = slabs;
        PlacedTexture placed{};
        for (; slab; slab = slab->next)
        {
            placed = slab->allocator.allocate(desc);
            if (placed.texture) break;
        }
        if (!slab)
        {
            const TextureHeap heap = create_texture_heap(device, 16 * 1024 * 1024);
            if (!heap.owner) return nullptr;
            slab = new Slab{heap, {device, heap, 256}, slabs, 0};
            slabs = slab;
            placed = slab->allocator.allocate(desc);
            if (!placed.texture) return nullptr;
        }

        TextureDescriptorHeap* previous = nullptr;
        if (index == capacity)
        {
            const uint32 size = capacity ? capacity * 2 : 32;
            TextureDescriptorHeap* larger = create_texture_descriptor_heap(device, first + size);
            if (!larger)
            {
                slab->allocator.free(placed);
                return nullptr;
            }
            copy_texture_descriptors(descriptors, 0, larger, 0, first + capacity);
            previous = descriptors;
            descriptors = larger;
            slots = static_cast<Image*>(realloc(slots, size * sizeof(Image)));
            capacity = size;
        }

        ++slab->used;
        ++pending;
        if (index == count) ++count;
        slots[index] = {.last=recording, .slab=slab, .placed=placed, .replaced=previous};
        return slots + index;
    }
};
