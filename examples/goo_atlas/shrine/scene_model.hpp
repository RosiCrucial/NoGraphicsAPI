#pragma once
#include "model.h"

// PFM1: little-endian vertex/index counts, float4 positions, float4 normals, uint32 indices.
struct ModelGeometry
{
    ResidentBuffers& memory;
    ResidentBuffers::Slice storage{};
    GpuCpuRange<float4> vertices{};
    GpuCpuRange<uint32> indices{};
    char key[65]{};
    TimelinePoint reader{};
    uint64 instance = 0, revision = 0;
    uint32 viewers = 0;
    ModelGeometry* next = nullptr;

    ~ModelGeometry() { memory.release(storage); }

    bool refresh(Device* device, const goo_scene::MeshView& view)
    {
        if (!view.points || !view.indices || !view.vertices || !view.count || view.count % 3 ||
            !view.root || view.root_bytes < sizeof(float4*) || !view.shaders || !view.instance) return false;
        if (instance == view.instance && view.revision < revision) return false;
        const petafab::Upload upload = view.update(instance, revision);
        if (upload == petafab::Upload::none) return true;
        if (reader.semaphore) wait_timeline(reader);
        const uint64 vb = sizeof(float4) * uint64(view.vertices);
        const uint64 ib = sizeof(uint32) * uint64(view.count);
        if (instance != view.instance)
        {
            for (uint32 i = 0; i < view.count; ++i) if (view.indices[i] >= view.vertices) return false;
            storage = memory.allocate(device, vb + ib + 64);
            if (!storage.owner) return false;
            BumpAllocator bank(storage.allocation.range);
            vertices = bank.allocate<float4>(view.vertices);
            indices = bank.allocate<uint32>(view.count);
            if (!vertices.cpu || !indices.cpu) return false;
            memcpy(indices.cpu, view.indices, ib);
        }
        if (vertices.size != vb || indices.size != ib) return false;
        const bool patch = upload == petafab::Upload::patch;
        if (patch)
        {
            for (uint32 i = 0; i < view.changed; ++i)
            {
                const uint32 id = view.edits[i];
                if (id >= view.vertices) return false;
                vertices.cpu[id] = static_cast<const float4*>(view.points)[id];
            }
        }
        else memcpy(vertices.cpu, view.points, vb);
        if (SDL_getenv("PETAFAB_MESH_TRACE"))
            SDL_Log("mesh revision=%llu points=%u indices=%u", (unsigned long long)view.revision,
                    patch ? view.changed : view.vertices, instance == view.instance ? 0u : view.count);
        instance = view.instance;
        revision = view.revision;
        return true;
    }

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
                storage = memory.allocate(device, bytes + 64);
                if (!storage.owner) valid = false;
                else
                {
                    BumpAllocator bank(storage.allocation.range);
                    vertices = bank.allocate<float4>(2 * raw[1]);
                    indices = bank.allocate<uint32>(raw[2]);
                    memcpy(vertices.cpu, raw + 3, vertices.size);
                    memcpy(indices.cpu, faces, indices.size);
                    if (SDL_getenv("PETAFAB_PATH_TRACE") || SDL_getenv("PETAFAB_MESH_TRACE"))
                        SDL_Log("Mesh %s uploaded: %u vertices, %u indices", name, raw[1], raw[2]);
                }
            }
        }
        SDL_free(raw);
        return valid;
    }
};

// A sleeping view holds the banks in its last drawing. A replay keeps those
// references, while a fresh recording releases them before resolving the new set.
struct ModelUses
{
    ModelGeometry** data = nullptr;
    uint32 count = 0, capacity = 0;

    void retain(ModelGeometry* mesh)
    {
        if (count == capacity)
        {
            capacity = capacity ? capacity * 2 : 4;
            data = static_cast<ModelGeometry**>(realloc(data, capacity * sizeof(ModelGeometry*)));
        }
        data[count++] = mesh;
        ++mesh->viewers;
    }

    void clear()
    {
        while (count) --data[--count]->viewers;
    }

    ~ModelUses() { clear(); free(data); }
};

// All windows submit to the same general queue. The last reader's
// completion covers earlier submissions, including those from other windows.
struct SceneBanks
{
    ModelGeometry* assets = nullptr;
    ResidentBuffers memory;
    // An attached Shrine memory probe owns eviction of live actor banks.
    bool managed = false;
    const char* directory = SDL_getenv("PETAFAB_MODEL_DIR");

    static void remove(ModelGeometry** link)
    {
        ModelGeometry* mesh = *link;
        *link = mesh->next;
        delete mesh;
    }

    static petafab::MeshResidency inspect(void* context, uint64_t instance, uint64_t evict_revision)
    {
        for (ModelGeometry** link = &static_cast<SceneBanks*>(context)->assets; *link; link = &(*link)->next)
        {
            ModelGeometry& a = **link;
            if (!instance || a.instance != instance || !a.storage.owner) continue;
            const petafab::MeshResidency bank{.bytes = a.storage.allocation.range.size, .revision = a.revision,
                .pending = a.reader.semaphore && timeline_completed_value(a.reader.semaphore) < a.reader.value};
            if (!evict_revision) return bank;
            if (a.viewers || bank.pending || a.revision != evict_revision) return {};
            remove(link);
            return bank;
        }
        return {};
    }

    void collect(TimelineSemaphore* closing = nullptr)
    {
        for (ModelGeometry** link = &assets; *link;)
        {
            ModelGeometry& a = **link;
            if (closing && a.reader.semaphore == closing)
            {
                wait_timeline(a.reader);
                a.reader = {};
            }
            if (a.viewers || (a.instance && managed) || (a.reader.semaphore && timeline_completed_value(a.reader.semaphore) < a.reader.value))
                link = &a.next;
            else remove(link);
        }
    }

    ~SceneBanks()
    {
        while (assets)
        {
            if (assets->reader.semaphore) wait_timeline(assets->reader);
            remove(&assets);
        }
    }

    ModelGeometry* resolve(Device* device, ModelUses& uses, const char* name, TimelinePoint next, const goo_scene::MeshView* source)
    {
        if ((!directory && !source) || !name[0] || strlen(name) > 64 || name[strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")])
            return nullptr;
        ModelGeometry* mesh = assets;
        for (; mesh; mesh = mesh->next)
            if (source ? mesh->instance == source->instance && mesh->instance : !mesh->instance && !strcmp(mesh->key, name))
                break;

        if (!mesh)
        {
            mesh = new ModelGeometry{memory};
            SDL_strlcpy(mesh->key, name, sizeof(mesh->key));
            if (!(source ? mesh->refresh(device, *source) : mesh->load(device, directory, name)))
            {
                delete mesh;
                return nullptr;
            }
            mesh->next = assets;
            assets = mesh;
        }
        else if (mesh->reader.semaphore == next.semaphore && mesh->reader.value == next.value)
            return source && mesh->revision != source->revision ? nullptr : mesh;
        else if (source && !mesh->refresh(device, *source)) return nullptr;
        uses.retain(mesh);
        mesh->reader = next;
        return mesh;
    }
};

struct SceneModels
{
    PSO* pipeline = nullptr;
    PSO* live = nullptr;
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
        if (pipeline) destroy_pso(pipeline);
        if (live) destroy_pso(live);
    }

    bool prepare(Device* device, CommandBuffer* cmd, uint32x2 size, TimelinePoint previous, const goo_scene::MeshView* source)
    {
        PSO*& shader = source ? live : pipeline;
        if (!shader)
        {
            char path[4096];
            const char* folder = source ? source->shaders : directory;
            const char* name = source ? "indexed" : "model";
            SDL_snprintf(path,sizeof(path),"%s/%s.vert", folder, name);
            const Span<byte> vs = read_shader(path);
            SDL_snprintf(path,sizeof(path),"%s/%s.frag", folder, name);
            const Span<byte> fs = read_shader(path);
            if (vs.size && fs.size)
                shader = create_graphics_pso(device, {
                    .vertex = {.code={vs.data,vs.size}, .entry_point="vertexMain"},
                    .fragment = {.code={fs.data,fs.size}, .entry_point="fragmentMain"},
                    .color_targets = {{.format=canvas_format}}, .depth_format=Format::d32_float});
            free(vs.data);
            free(fs.data);
            if (!shader) return false;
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

    bool draw_model(CommandBuffer* cmd, BumpAllocator& data, RenderView* target, const ModelGeometry& geometry, const goo_scene::MeshView* source,
                    const goo_scene::Item& item, const Viewport& viewport, Scissor clip, float turns, bool isolated = false)
    {
        GpuCpuRange<byte> root = data.allocate_root(source ? source->root_bytes : sizeof(ModelRoot));
        if (!root.cpu) return false;
        if (source)
        {
            memcpy(root.cpu, source->root, source->root_bytes);
            memcpy(root.cpu, &geometry.vertices.gpu, sizeof(float4*));
        }
        else
        {
            const uint32 rgb = uint32(item.ink);
            const ModelRoot params{.positions=geometry.vertices.gpu, .normalOffset=uint32(geometry.vertices.size/(2*sizeof(float4))),
                .yaw=turns*6.28318530718f, .pitch=item.model_pitch*.01745329252f, .scale=item.model_scale,
                .aspect=viewport.width/viewport.height, .encodeSRGB=uint32(canvas_format==Format::bgra8_unorm),
                .albedo={linear(float(rgb>>16)/255),linear(float((rgb>>8)&255)/255),linear(float(rgb&255)/255),item.model_film}};
            memcpy(root.cpu, &params, sizeof(params));
        }
        barrier(cmd, Stage::color_output | Stage::depth_stencil_tests, Access::color_write | Access::depth_stencil_write,
                Stage::color_output | Stage::depth_stencil_tests,
                Access::color_read | Access::color_write | Access::depth_stencil_read | Access::depth_stencil_write);
        begin_render_pass(cmd, {.colors={{.render_view=target,.load=isolated ? LoadOp::clear : LoadOp::load,.clear={0,0,0,0}}},
                                .depth={.render_view=depth_view,.load=LoadOp::clear,.store=StoreOp::discard}, .render_area=&clip});
        bind_pso(cmd, source ? live : pipeline);
        set_depth_stencil(cmd, {.depth_test=true, .depth_write=true});
        set_viewport(cmd, viewport);
        set_scissor(cmd, clip);
        draw_indexed(cmd,root.gpu,gpu_range(geometry.indices),IndexType::uint32,uint32(geometry.indices.size/sizeof(uint32)));
        end_render_pass(cmd);
        barrier(cmd, Stage::color_output, Access::color_write, Stage::color_output, Access::color_read | Access::color_write);
        return true;
    }
};
