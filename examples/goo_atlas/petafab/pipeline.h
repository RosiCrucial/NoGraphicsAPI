#pragma once
#include <NoGraphicsAPI/NoGraphicsAPI.hpp>

namespace petafab
{
// Numeric publication record. The target format is supplied by the surface.
struct Pipeline
{
    enum { compute, vertex, mesh, fragment };
    uint32 kind, colors, depth, over, width;

    gpu::PSO* create(gpu::Device* device, gpu::ShaderStage first, gpu::ShaderStage pixel, gpu::Format target) const
    {
        if (kind == compute) return gpu::create_compute_pso(device, first);
        if (!colors || colors > 8 || target == gpu::Format::undefined) return nullptr;
        const gpu::BlendComponentState blend = { .source = gpu::BlendFactor::one, .destination = gpu::BlendFactor::one_minus_source_alpha };
        gpu::ColorTargetDesc outputs[8];
        for (uint32 i = 0; i < colors; ++i)
        {
            outputs[i].format = target;
            if (over) outputs[i].blend = { .enabled = true, .color = blend, .alpha = blend };
        }
        const gpu::Format z = depth ? gpu::Format::d32_float : gpu::Format::undefined;
        if (kind == mesh)
            return gpu::create_mesh_pso(device, { .mesh = first, .fragment = pixel, .color_targets = {outputs, colors}, .depth_format = z });
        return gpu::create_graphics_pso(device, { .vertex = first, .fragment = pixel, .color_targets = {outputs, colors}, .depth_format = z });
    }
};

struct PipelineBinding
{
    const char *asset, *name, *entry, *pixel;
    Pipeline pipeline;
};
}
