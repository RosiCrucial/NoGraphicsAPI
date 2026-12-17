#pragma once
#include "pipeline.h"
#include <SDL3/SDL.h>
#include <stdio.h>

namespace petafab
{
// Optional development host. Only the device thread installs and retires pipelines.
// The builder runs off-thread with an immutable stage and a live device.
struct LiveShader
{
    using Build = gpu::PSO* (*)(Pipeline, gpu::Device*, gpu::ShaderStage, gpu::ShaderStage, gpu::Format);
    struct Allocation
    {
        uint32 offset, stride;
        bool operator==(const Allocation&) const = default;
    };
    struct Fixup
    {
        uint32 offset, target, addend;
    };
    struct Block
    {
        uint32 previous;
        gpu::ByteSpan bytes;
        gpu::Span<const Fixup> pointers;
    };
    struct Image
    {
        uint32 source;
        gpu::Span<const Block> blocks;
    };
    struct Transfer
    {
        const char* address;
        uint32 before, after, threads;
        gpu::PSO *kernel, *reader;
        gpu::Span<const Allocation> owned;
        gpu::Span<const Image> images;
    };
    LiveShader* reader = nullptr;
    const char* vertex = nullptr;
    void* owner = nullptr;
    bool (*migrate)(void*, const Transfer&) = nullptr;
    using Open = void* (*)(LiveShader*, void*, const char*, Build);
    SDL_SharedObject* library = nullptr;
    gpu::Device* device = nullptr;
    gpu::Format format = gpu::Format::undefined;
    Uint32 event = 0;
    void* host = nullptr;
    gpu::PSO* (*take)(void*) = nullptr;
    void (*close)(void*) = nullptr;
    void (*discard)(gpu::PSO*) = gpu::destroy_pso;

    struct Retired
    {
        gpu::PSO* pipeline;
        gpu::TimelinePoint uses[2];
    };
    Retired retired[4]{};
    unsigned count = 0, installed = 0, released = 0;

    bool open(const char* path, gpu::Device* gpu, void* runtime, const char* original, gpu::Format target = gpu::Format::undefined, const char* fixed_vertex = nullptr, LiveShader* consumer = nullptr)
    {
        vertex = fixed_vertex;
        reader = consumer;
        device = gpu;
        format = target;
        event = SDL_RegisterEvents(1);
        library = SDL_LoadObject(path);
        if (!library || !event || !runtime) return false;
        Open start = reinterpret_cast<Open>(SDL_LoadFunction(library, "shrine_pipeline_open"));
        if (start) host = start(this, runtime, original, create);
        return host != nullptr;
    }

    static gpu::PSO* create(Pipeline pipeline, gpu::Device* device, gpu::ShaderStage first, gpu::ShaderStage pixel, gpu::Format format)
    {
        return pipeline.create(device, first, pixel, format);
    }

    bool collect()
    {
        if (!host) return false;
        for (unsigned i = 0; i < count;)
        {
            bool busy = false;
            for (gpu::TimelinePoint p : retired[i].uses)
                if (p.semaphore && gpu::timeline_completed_value(p.semaphore) < p.value) busy = true;
            if (busy) ++i;
            else
            {
                gpu::destroy_pso(retired[i].pipeline);
                retired[i] = retired[--count];
                ++released;
            }
        }
        return count < 4;
    }

    void adopt(gpu::PSO*& current, gpu::PSO* candidate, gpu::TimelinePoint first, gpu::TimelinePoint second = {})
    {
        retired[count++] = {current, {first, second}};
        current = candidate;
        ++installed;
    }

    bool poll(gpu::PSO*& current, gpu::TimelinePoint first, gpu::TimelinePoint second = {})
    {
        if (!collect()) return false;
        gpu::PSO* candidate = take(host);
        if (!candidate) return false;
        adopt(current, candidate, first, second);
        return true;
    }

    // Called before destroying either window's timeline, after draining its work.
    void drain()
    {
        while (count)
        {
            Retired& item = retired[--count];
            for (gpu::TimelinePoint p : item.uses)
                if (p.semaphore) gpu::wait_timeline(p);
            gpu::destroy_pso(item.pipeline);
            ++released;
        }
    }

    ~LiveShader()
    {
        if (host)
        {
            close(host);
            drain();
            fprintf(stderr, "Shader swaps %u, retired %u\n", installed, released);
        }
        if (library) SDL_UnloadObject(library);
    }
};
}
