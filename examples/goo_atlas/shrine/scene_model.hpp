#pragma once
#include "model.h"

// PFM1: little-endian vertex/index counts, float4 positions, float4 normals, uint32 indices.
struct ModelGeometry
{
    GpuHeap heap{};
    GpuCpuRange<float4> vertices{};
    GpuCpuRange<uint32> indices{};
    char key[65]{};
    uint64 last = 0;

    bool load(Device* device, const char* dir, const char* name)
    {
        char path[4096];
        if (SDL_snprintf(path, sizeof(path), "%s/%s.mesh", dir, name) >= int(sizeof(path))) return false;
        size_t bytes = 0;
        uint32* raw = static_cast<uint32*>(SDL_LoadFile(path, &bytes));
        if (!raw) return false;
        bool valid = bytes >= 12 && raw[0] == 0x314d4650 && raw[1] && raw[2] && raw[2] % 3 == 0 &&
                     12 + 32ull * raw[1] + 4ull * raw[2] == bytes;
        if (valid)
        {
            const uint32* faces = raw + 3 + 8ull * raw[1];
            for (uint32 i = 0; i < raw[2]; ++i)
                if (faces[i] >= raw[1]) { valid = false; break; }
            if (valid)
            {
                heap = create_gpu_heap(device, bytes + 64);
                if (!heap.owner) valid = false;
                else
                {
                    BumpAllocator bank(heap.range);
                    vertices = bank.allocate<float4>(2 * raw[1]);
                    indices = bank.allocate<uint32>(raw[2]);
                    memcpy(vertices.cpu, raw + 3, vertices.size);
                    memcpy(indices.cpu, faces, indices.size);
                    if (SDL_getenv("PETAFAB_PATH_TRACE")) SDL_Log("Mesh %s uploaded: %u vertices, %u indices", name, raw[1], raw[2]);
                }
            }
        }
        SDL_free(raw);
        return valid;
    }
};

struct SceneModels
{
    ModelGeometry assets[4]{};
    PSO* pipeline = nullptr;
    TextureHeap storage{};
    Texture* depth = nullptr;
    RenderView* depth_view = nullptr;
    uint32x2 extent{};
    const char* directory = SDL_getenv("PETAFAB_MODEL_DIR");

    void release_depth()
    {
        if (depth_view) destroy_render_view(depth_view);
        if (depth) destroy_texture(depth);
        if (storage.owner) destroy_texture_heap(storage);
        depth_view = nullptr;
        depth = nullptr;
        storage = {};
    }

    ~SceneModels()
    {
        release_depth();
        for (ModelGeometry& a : assets) if (a.heap.owner) destroy_gpu_heap(a.heap);
        if (pipeline) destroy_pso(pipeline);
    }

    ModelGeometry* resolve(Device* device, const char* name, uint64 frame, TimelineSemaphore* timeline)
    {
        if (!directory || !name[0] || strlen(name) > 64 || name[strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")])
            return nullptr;
        ModelGeometry* slot = nullptr;
        for (ModelGeometry& a : assets)
        {
            if (!strcmp(a.key, name))
            {
                a.last = frame;
                return a.heap.owner ? &a : nullptr;
            }
            if (!slot || a.last < slot->last) slot = &a;
        }
        if (slot->last == frame) return nullptr;
        if (slot->heap.owner)
        {
            wait_timeline({timeline, slot->last});
            destroy_gpu_heap(slot->heap);
            *slot = {};
        }
        SDL_strlcpy(slot->key, name, sizeof(slot->key));
        slot->last = frame;
        return slot->load(device, directory, name) ? slot : nullptr;
    }

    bool prepare(Device* device, CommandBuffer* cmd, uint32x2 size, TimelinePoint previous)
    {
        if (!pipeline)
        {
            char path[4096];
            SDL_snprintf(path,sizeof(path),"%s/model.vert", directory);
            const Span<byte> vs = read_shader(path);
            SDL_snprintf(path,sizeof(path),"%s/model.frag", directory);
            const Span<byte> fs = read_shader(path);
            if (vs.size && fs.size)
                pipeline = create_graphics_pso(device, {
                    .vertex = {.code={vs.data,vs.size}, .entry_point="vertexMain"},
                    .fragment = {.code={fs.data,fs.size}, .entry_point="fragmentMain"},
                    .color_targets = {{.format=canvas_format}}, .depth_format=Format::d32_float});
            free(vs.data);
            free(fs.data);
            if (!pipeline) return false;
        }
        if (depth_view && size.x == extent.x && size.y == extent.y) return true;
        if (depth && previous.value) wait_timeline(previous);
        release_depth();
        extent = size;
        const TextureDesc desc{.extent={size.x,size.y,1}, .format=Format::d32_float, .usage=TextureUsage::depth_stencil_attachment};
        storage = create_texture_heap(device, get_texture_size_align(device, desc).size);
        if (!storage.owner || !(depth = create_texture(device, desc, storage, 0))) return false;
        initialize_texture(cmd, depth);
        depth_view = create_render_view(depth);
        return depth_view != nullptr;
    }

    bool draw_model(CommandBuffer* cmd, BumpAllocator& data, RenderView* target, const ModelGeometry& geometry,
                    const goo_scene::Item& item, const Viewport& viewport, Scissor clip, float turns)
    {
        GpuCpuRange<ModelRoot> root = data.allocate_root<ModelRoot>();
        if (!root.cpu) return false;
        const uint32 rgb = uint32(item.ink);
        *root.cpu = {.positions=geometry.vertices.gpu, .normalOffset=uint32(geometry.vertices.size/(2*sizeof(float4))),
                     .yaw=turns*6.28318530718f, .pitch=item.model_pitch*.01745329252f, .scale=item.model_scale,
                     .aspect=viewport.width/viewport.height, .encodeSRGB=uint32(canvas_format==Format::bgra8_unorm),
                     .albedo={linear(float(rgb>>16)/255),linear(float((rgb>>8)&255)/255),linear(float(rgb&255)/255),item.model_film}};
        barrier(cmd, Stage::color_output | Stage::depth_stencil_tests, Access::color_write | Access::depth_stencil_write,
                Stage::color_output | Stage::depth_stencil_tests,
                Access::color_read | Access::color_write | Access::depth_stencil_read | Access::depth_stencil_write);
        begin_render_pass(cmd, {.colors={{.render_view=target,.load=LoadOp::load}},
                                .depth={.render_view=depth_view,.load=LoadOp::clear,.store=StoreOp::discard}, .render_area=&clip});
        bind_pso(cmd, pipeline);
        set_depth_stencil(cmd, {.depth_test=true, .depth_write=true});
        set_viewport(cmd, viewport);
        set_scissor(cmd, clip);
        draw_indexed(cmd,root.gpu,gpu_range(geometry.indices),IndexType::uint32,uint32(geometry.indices.size/sizeof(uint32)));
        end_render_pass(cmd);
        barrier(cmd, Stage::color_output, Access::color_write, Stage::color_output, Access::color_read | Access::color_write);
        return true;
    }
};
