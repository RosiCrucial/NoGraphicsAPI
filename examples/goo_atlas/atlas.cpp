#include "atlas_shared.h"
#include "shrine/resident.hpp"
#include "shrine/text.h"
#include "shrine/curve_path.hpp"
#include "shrine/panel.hpp"
#include "shrine/gui.hpp"
#ifdef PETAFAB_PREPARED_SCENE
#include "shrine/scene.hpp"
#include "shrine/motion_preference.hpp"
#endif
#include "shrine/motion.hpp"
#include "shader_code.hpp"
#include <NoGraphicsAPIUtility/bump_allocator.hpp>
#include "sdl3_linux.hpp"
#include <NoGraphicsAPIUtility/texture_allocator.hpp>
#include <SDL3/SDL.h>
#ifdef GOO_WAYLAND_FRAME_CALLBACK
#include <wayland-client.h>
#endif
#include <ft2build.h>
#include FT_FREETYPE_H
#include "shrine/raster.h"
#include FT_OUTLINE_H
#ifdef GOO_COMPONENT_FONTCONFIG
#include <fontconfig/fontconfig.h>
#endif
#include "petafab/pipeline.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__linux__) && defined(PETAFAB_PREPARED_SCENE)
#include "petafab/live.h"
#endif

using namespace gpu;

#ifdef PETAFAB_PREPARED_SCENE
namespace goo_scene {
    struct LinePaint
    {
        float density;
        uint64 atlas_generation;
        std::vector<Quad> glyphs;
    };
}
#endif

namespace {
    constexpr float width = 900, height = 500;
    constexpr uint32 demo_slots = 2, scene_slots = ResidentQuads::pages;
    constexpr uint32 upload_bytes_per_slot = 1024 * 1024;
    constexpr int cell = 16, max_pages = 25; // HUD + 24 four-cell pages cover printable ASCII.
    constexpr int quad_limit = 1024;
    Format canvas_format = Format::bgra8_srgb;
    using goo_text::Glyph;
    struct Page
    {
        PlacedTexture image{};
        int size = 0, cells = 0;
        uint64 last_use = 0;
    };
    constexpr int max_scene_images = 40;
    struct SceneImage
    {
        char key[65]{};
        bool material = false;
        PlacedTexture texture{};
        GpuHeap staging{};
    };
#include "shrine/curves.hpp"
    struct Atlas
    {
        FT_Face face;
        TextureAllocator& allocator;
        TextureDescriptorHeap* descriptors;
        Page pages[max_pages]{};
        Glyph chrome[128]{}, text[128]{};
        int count = 0, page_size = 128, selected = 1;
        int last_x = 0, last_y = 0, last_page = 0;
        uint64 last_add_ms = 0;
        uint32 edit_bytes = 0;
        int text_pixels = 11;
        Device* device = nullptr;
        SceneImage images[max_scene_images]{};
        int image_count = 0;
        PathStore paths;
    };
    struct Recording
    {
        CommandBuffer* commands;
        BumpAllocator& data;
        uint32 bytes = 0;
    };
    byte* reserve_patch(Recording& frame, Page& page, int x, int y, int size, int rows)
    {
        const uint32 bytes = uint32(size * rows);
        const GpuCpuRange<byte> patch = frame.data.allocate(bytes);
        if (!patch.cpu) return nullptr;
        if (!frame.bytes)
            barrier(frame.commands, Stage::fragment | Stage::transfer, Access::shader_read | Access::transfer_write, Stage::transfer, Access::transfer_write);
        copy_memory_to_texture(
            frame.commands,
            gpu_range(patch),
            page.image.texture,
            { .offset = { .x = uint32(x), .y = uint32(y) }, .extent = { .x = uint32(size), .y = uint32(rows), .z = 1 } }
        );
        frame.bytes += bytes;
        return patch.cpu;
    }
    bool allocate_page(Atlas& a, Recording& frame, int size)
    {
        if (a.count == max_pages)
            return false;
        Page& page = a.pages[a.count];
        page.image = a.allocator.allocate(
            { .extent = { .x = uint32(size), .y = uint32(size), .z = 1 },
              .format = Format::r8_unorm,
              .usage = TextureUsage::sampled | TextureUsage::transfer_destination }
        );
        if (!page.image.texture)
            return false;
        page.size = size;
        initialize_texture(frame.commands, page.image.texture);
        write_texture_descriptor(a.descriptors, a.count++, page.image.texture, TextureDescriptorType::sampled);
        return true;
    }
    // The atlas viewer displays whole pages, including unused cells.
    bool new_page(Atlas& a, Recording& frame, int size)
    {
        if (!allocate_page(a, frame, size)) return false;
        byte* pixels = reserve_patch(frame, a.pages[a.count - 1], 0, 0, size, size);
        if (!pixels) return false;
        memset(pixels, 0, size * size);
        barrier(frame.commands, Stage::transfer, Access::transfer_write, Stage::transfer, Access::transfer_write);
        return true;
    }
    bool ensure_glyph(Atlas& a, Recording& frame, int ch, bool hud)
    {
        Glyph& g = hud ? a.chrome[ch] : a.text[ch];
        if (g.ready)
            return true;
        if (FT_Set_Pixel_Sizes(a.face, 0, hud ? 12 : a.text_pixels) || FT_Load_Char(a.face, ch, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP) ||
            FT_Render_Glyph(a.face->glyph, FT_RENDER_MODE_NORMAL))
            return false;
        FT_GlyphSlot slot = a.face->glyph;
        g.advance = float(slot->linearHoriAdvance) / 65536.0f;
        g.left = slot->bitmap_left;
        g.top = slot->bitmap_top;
        g.w = int(slot->bitmap.width);
        g.h = int(slot->bitmap.rows);
        if (g.w && g.h)
        {
            const int cell = !hud && a.text_pixels > 11 ? 32 : 16;
            if (g.w + 2 > cell || g.h + 2 > cell)
            {
                fprintf(stderr, "Glyph %d exceeds cell: %dx%d\n", ch, g.w, g.h);
                return false;
            }
            if (!hud && (a.count == 1 || a.pages[a.count - 1].cells == (a.page_size / cell) * (a.page_size / cell)))
                if (!new_page(a, frame, a.page_size))
                    return false;
            g.page = hud ? 0 : a.count - 1;
            Page& page = a.pages[g.page];
            const int columns = page.size / cell;
            g.x = (page.cells % columns) * cell + 1;
            g.y = (page.cells / columns) * cell + 1;
            ++page.cells;
            byte* pixels = reserve_patch(frame, page, g.x - 1, g.y - 1, cell, cell);
            if (!pixels) return false;
            memset(pixels, 0, cell * cell);
            for (int y = 0; y < g.h; ++y)
                memcpy(pixels + (y + 1) * cell + 1, slot->bitmap.buffer + y * slot->bitmap.pitch, size_t(g.w));
            if (!hud)
            {
                a.selected = a.last_page = g.page;
                a.last_x = g.x - 1;
                a.last_y = g.y - 1;
                a.last_add_ms = SDL_GetTicks();
            }
        }
        g.ready = true;
        return true;
    }
    struct List
    {
        Quad items[quad_limit];
        int count = 0;
        bool used[max_pages]{};
        void add(const Quad& q)
        {
            items[count++] = q;
            if (q.textured)
                used[q.page] = true;
        }
    };
    float linear(float c)
    {
        return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
    }
    float4 color(uint32 rgb)
    {
        const SDL_FColor c = { float(rgb >> 16) / 255, float((rgb >> 8) & 255) / 255, float(rgb & 255) / 255, 1 };
        if (canvas_format == Format::bgra8_unorm)
            return { c.r, c.g, c.b, 1 };
        return { linear(c.r), linear(c.g), linear(c.b), 1 };
    }
    template<class DrawList> void box(DrawList& list, float x, float y, float w, float h, uint32 fill, float radius = 0, float border = 0, uint32 stroke = 0)
    {
        list.add({ .bounds = { x, y, x + w, y + h }, .fill = color(fill), .stroke = color(stroke), .radius = radius, .border = border });
    }
    template<class DrawList> float label(
        DrawList& list,
        const Atlas& a,
        const char* text,
        float x,
        float baseline,
        float scale,
        uint32 ink,
        bool hud = true,
        float clip_left = -1.0e6f,
        float prepared_advance = -1
    )
    {
        for (; *text; ++text)
        {
            const Glyph& g = hud ? a.chrome[uint8(*text)] : a.text[uint8(*text)];
            if (g.w && g.h)
            {
                const float left = x + g.left * scale, top = baseline - g.top * scale;
                const float size = float(a.pages[g.page].size);
                const float visible_left = fmaxf(left, clip_left);
                if (visible_left < left + g.w * scale)
                    list.add(
                        { .bounds = { visible_left, top, left + g.w * scale, top + g.h * scale },
                          .uv = { (g.x + (visible_left - left) / scale) / size, g.y / size, (g.x + g.w) / size, (g.y + g.h) / size },
                          .fill = color(ink),
                          .page = uint32(g.page),
                          .textured = 1 }
                    );
            }
            x += prepared_advance >= 0 ? prepared_advance : g.advance * scale;
        }
        return x;
    }
#include "shrine/gui_view.hpp"

    // Upload slots and glyph coordinates have window lifetime. Pipelines and samplers belong to the device.
    struct WindowFrames
    {
        Device* device;
        GpuHeap heap{};
        TextureHeap textures{};
        TextureDescriptorHeap* descriptors = nullptr;
        TextureAllocator* allocator = nullptr;
        Atlas* atlas = nullptr;
        TimelineSemaphore* timeline = nullptr;
        CommandPool* pools[scene_slots]{};
        GpuCpuRange<byte> slots[scene_slots]{};
        ResidentQuads resident{};

        bool open(FT_Face face, bool scene)
        {
            const uint32 count = scene ? scene_slots : demo_slots;
            const char* renderer = SDL_getenv("PETAFAB_TEXT_RENDERER");
            const bool text_paths = !renderer || SDL_strcmp(renderer, "bitmap");
            const bool outlines = scene && (text_paths || SDL_getenv("PETAFAB_GALLERY"));
            heap = create_gpu_heap(device, count * upload_bytes_per_slot + (scene ? ResidentQuads::bytes : 0) + (outlines ? PathStore::storage : 0));
            if (!heap.owner) return false;
            textures = create_texture_heap(device, (scene ? 32 : 16) * 1024 * 1024);
            if (!textures.owner) return false;
            const int capacity = max_pages + (scene ? max_scene_images : 0);
            descriptors = create_texture_descriptor_heap(device, capacity + (scene ? scene_slots * 2 + 1 : 0));
            if (!descriptors) return false;
            timeline = create_timeline_semaphore(device);
            if (!timeline) return false;
            allocator = new TextureAllocator(device, textures, capacity);
            atlas = new Atlas{face, *allocator, descriptors};
            atlas->device = device;
            BumpAllocator memory(heap.range);
            for (uint32 i = 0; i < count; ++i)
            {
                pools[i] = create_command_pool(device);
                if (!pools[i]) return false;
                slots[i] = memory.allocate(upload_bytes_per_slot);
            }
            if (scene) resident.init(memory);
            if (outlines) atlas->paths.init(memory, text_paths);
            return true;
        }

        ~WindowFrames()
        {
            if (atlas)
            {
                for (SceneImage& image : atlas->images)
                {
                    if (image.texture.texture) allocator->free(image.texture);
                    if (image.staging.owner) destroy_gpu_heap(image.staging);
                }
                for (int i = 0; i < atlas->count; ++i) allocator->free(atlas->pages[i].image);
            }
            delete atlas;
            delete allocator;
            for (CommandPool* pool : pools) if (pool) destroy_command_pool(pool);
            if (timeline) destroy_timeline_semaphore(timeline);
            if (descriptors) destroy_texture_descriptor_heap(descriptors);
            if (textures.owner) destroy_texture_heap(textures);
            if (heap.owner) destroy_gpu_heap(heap);
        }
    };
#ifdef PETAFAB_PREPARED_SCENE
    PSO* pipeline(Device* device, const char* fragment);
#include "shrine/scene_paint.hpp"
#endif
    struct PanelPaint
    {
        List list{};
        std::vector<Quad> suffix;
        uint32 width = 0, height = 0;
        float scale = 0;
        uint32 first_sibling = 0xffffffff;
        uint64 generation = 0, uploaded[2]{};

        void update(const Atlas& atlas, const PreparedPanel& panel, const SwapchainFrame& target, float display_scale, bool edited, float earliest_delta)
        {
            const bool resized = width != target.extent.x || height != target.extent.y || scale != display_scale;
            if (!edited && !resized && generation)
                return;
            const bool paragraph_only = generation && !resized && panel.paragraph_patch();
            width = target.extent.x;
            height = target.extent.y;
            scale = display_scale;
            const auto& b = panel.box;
            const float left = (width - scale * b.width) / 2;
            const float column_top = 180 * scale;
            const float top = panel.column_height ? column_top + scale * panel.code_y : (height - scale * b.height) / 2;
            list.count = paragraph_only ? 1 : 0;
            memset(list.used, 0, sizeof(list.used));
            if (!paragraph_only)
                box(list, left, top, scale * b.width, scale * b.height, b.fill, scale * b.radius, scale * b.border, b.stroke);
            int suffix_start = list.count;
            for (size_t i = 0; i < (paragraph_only ? panel.runs.size() - 1 : panel.runs.size()); ++i)
            {
                if (i + 1 == panel.runs.size())
                    suffix_start = list.count;
                const auto& run = panel.runs[i];
                if (!run.text.empty())
                    label(
                        list,
                        atlas,
                        run.text.c_str(),
                        left + scale * run.x,
                        top + scale * run.baseline,
                        scale * b.font_size / atlas.text_pixels,
                        b.ink,
                        false,
                        -1.0e6f,
                        scale * run.width / run.text.size()
                    );
            }
            if (paragraph_only)
            {
                for (const auto& quad : suffix)
                    list.add(quad);
            }
            else
            {
                suffix.assign(list.items + suffix_start, list.items + list.count);
            }
            if (panel.column_height) {
                auto paint_mask = [&](const PreparedPanel::Mask& mask, float y) {

                    list.add({ .bounds={left,y,left+scale*mask.width/2,y+scale*mask.height/2},
                               .uv={0,0,mask.width/512.f,mask.height/512.f}, .fill=color(mask.ink),
                               .page=uint32(mask.page), .textured=1 });
                };
                paint_mask(panel.siblings[0], column_top);
                first_sibling = list.count;
                for (size_t i = 0; i < panel.status_offsets.size(); ++i) {
                    const float y = column_top + scale * panel.status_origin(i);
                    if (y + earliest_delta * scale >= height) break;
                    paint_mask(panel.siblings[1], y);
                }
            }
            ++generation;
        }
    };
    struct State
    {
        char line[128] = "let answer = 42";
        float x = 50, y = 200, grab_x = 0, grab_y = 0;
        bool dragging = false, repack = false, edited = false;
    };
    void compose(List& list, const Atlas& a, const State& state, uint32 bytes, uint64 completed)
    {
        constexpr uint32 cream = 0xf1eee0, green = 0xd2fa75, muted = 0xa9b4a4;
        label(list, a, "Goo / glyph atlas", 36, 72, 2.65f, cream);
        label(list, a, "PETAFAB   /   WAYLAND TYPE SPECIMEN", 38, 29, 0.9f, green);
        box(list, 36, 94, 828, 1, 0x464f46);
        label(list, a, "EDITABLE SPECIMEN", 38, 126, 1, muted);
        label(list, a, "Type to edit  /  drag to move", 38, 150, 1, cream);
        // Prepared multiline/code fixture at 2x magnification, relative to its own box.
        box(list, state.x, state.y, 320, 124.6f, 0xf0f3e9, 10, 2, 0xdce3d0);
        float line_width = 0;
        for (const char* c = state.line; *c; ++c)
            line_width += 2 * a.text[uint8(*c)].advance;
        const float line_left = state.x + 26;
        const float end = label(list, a, state.line, line_left - fmaxf(0, line_width - 268), state.y + 52.69541f, 2, 0x526347, false, line_left);
        label(list, a, "answer", state.x + 26, state.y + 88.99541f, 2, 0x526347, false);
        if ((SDL_GetTicks() / 500) % 2 == 0)
            box(list, end + 1, state.y + 33, 1, 23, 0x526347);
        const int p = a.selected;
        const Page& page = a.pages[p];
        char caption[96];
        snprintf(caption, sizeof(caption), "PAGE %02d / %02d    %d x %d", p, a.count - 1, page.size, page.size);
        label(list, a, caption, 535, 126, 1, green);
        constexpr float side = 240, px = 535, py = 143;
        box(list, px - 1, py - 1, side + 2, side + 2, 0x202820, 2, 1, 0x74816d);
        list.add({ .bounds = { px, py, px + side, py + side }, .uv = { 0, 0, 1, 1 }, .fill = color(green), .page = uint32(p), .textured = 1 });
        const float step = side * cell / page.size;
        for (int i = 1; i < page.size / cell; ++i)
        {
            box(list, px + i * step, py, 1, side, 0x3f493d);
            box(list, px, py + i * step, side, 1, 0x3f493d);
        }
        if (p == a.last_page && SDL_GetTicks() - a.last_add_ms < 1200)
        {
            const float x = px + side * a.last_x / page.size, y = py + side * a.last_y / page.size;
            box(list, x, y, step, 2, 0xffae68);
            box(list, x, y, 2, step, 0xffae68);
        }
        label(list, a, "Arrows browse    Tab change capacity", 535, 407, 0.88f, muted);
        box(list, 36, 429, 828, 1, 0x464f46);
        int in_flight = 0;
        for (int i = 1; i < a.count; ++i)
            if (a.pages[i].last_use > completed)
                ++in_flight;
        snprintf(caption, sizeof(caption), "1 DRAW    %u B THIS FRAME    %u B LAST EDIT    %d PAGES IN FLIGHT", bytes, a.edit_bytes, in_flight);
        label(list, a, caption, 38, 462, 1, cream);
    }
    PSO* pipeline(Device* device, const char* fragment)
    {
        const Span<byte> frag = read_shader(fragment ? fragment : ATLAS_FRAGMENT);
        if (!frag.size) return nullptr;
        const Span<byte> vert = read_shader(ATLAS_VERTEX);
        const petafab::Pipeline fixed = {petafab::Pipeline::vertex, 1, 0, 1, 1};
        PSO* pso = vert.size ? fixed.create(device, {.code = {vert.data, vert.size}, .entry_point = "vertexMain"},
            {.code = {frag.data, frag.size}, .entry_point = "fragmentMain"}, canvas_format) : nullptr;
        free(frag.data);
        free(vert.data);
        return pso;
    }
    void handle_input(State& s, Atlas& a, SDL_Window* window, LinuxWindow& native, const SDL_Event& event)
    {
        if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
            native.extent = { .x = uint32(event.window.data1), .y = uint32(event.window.data2) };
        if (event.type == SDL_EVENT_KEY_DOWN)
        {
            const SDL_Keycode key = event.key.key;
            if (!event.key.repeat && (key == SDLK_TAB || (key == SDLK_SPACE && (event.key.mod & SDL_KMOD_CTRL))))
                s.repack = true;
            if (key == SDLK_BACKSPACE && s.line[0])
            {
                s.line[strlen(s.line) - 1] = 0;
                s.edited = true;
            }
            if (key == SDLK_LEFT && a.selected > 1)
                --a.selected;
            if (key == SDLK_RIGHT && a.selected + 1 < a.count)
                ++a.selected;
        }
        if (event.type == SDL_EVENT_TEXT_INPUT)
        {
            const size_t initial_length = strlen(s.line);
            size_t len = initial_length;
            for (const char* c = event.text.text; *c && len + 1 < sizeof(s.line); ++c)
                if (*c >= 32 && *c <= 126)
                    s.line[len++] = *c;
            s.edited |= len != initial_length;
            s.line[len] = 0;
        }
        if (event.type == SDL_EVENT_MOUSE_BUTTON_UP || event.type == SDL_EVENT_WINDOW_FOCUS_LOST)
            s.dragging = false;
        if (event.type == SDL_EVENT_MOUSE_MOTION || (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT))
        {
            int w, h;
            SDL_GetWindowSize(window, &w, &h);
            const float scale = fminf(float(w) / width, float(h) / height);
            if (scale <= 0)
                return;
            const float mx = ((event.type == SDL_EVENT_MOUSE_MOTION ? event.motion.x : event.button.x) - (w - width * scale) / 2) / scale;
            const float my = ((event.type == SDL_EVENT_MOUSE_MOTION ? event.motion.y : event.button.y) - (h - height * scale) / 2) / scale;
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && mx >= s.x && mx <= s.x + 320 && my >= s.y && my <= s.y + 125)
            {
                s.grab_x = mx - s.x;
                s.grab_y = my - s.y;
                s.dragging = true;
            }
            if (s.dragging)
            {
                s.x = fminf(195, fmaxf(12, mx - s.grab_x));
                s.y = fminf(295, fmaxf(156, my - s.grab_y));
            }
        }
    }
    struct FramePacer
    {
#ifdef GOO_WAYLAND_FRAME_CALLBACK
        wl_callback* pending = nullptr;
        Uint32 wake_event = SDL_RegisterEvents(1);
        static void ready(void* data, wl_callback* callback, Uint32)
        {
            auto& pacer = *static_cast<FramePacer*>(data);
            wl_callback_destroy(callback);
            pacer.pending = nullptr;
            SDL_Event wake{};
            wake.type = pacer.wake_event;
            SDL_PushEvent(&wake);
        }
        void request(void* surface)
        {
            if (!surface || pending || !wake_event)
                return;
            static constexpr wl_callback_listener listener{ ready };
            pending = wl_surface_frame(static_cast<wl_surface*>(surface));
            if (pending)
                wl_callback_add_listener(pending, &listener, this);
        }
        ~FramePacer()
        {
            if (pending)
                wl_callback_destroy(pending);
        }
#else
        static constexpr bool pending = false;
        void request(void*) {}
#endif
    };
    // Replay the same edit handlers without dispatching keyboard input to the desktop.
    // Keep endpoint frames visible long enough for an external compositor capture.
    struct MotionReplay {
        static constexpr uint32 edits = 26; // one full pair, then twelve reversals
        Uint64 began = SDL_GetTicksNS();
        uint32 queued = 0;

        bool queue(uint32 handled, const PanelMotion& motion) {
            if (queued != handled || handled == edits) return true;
            const bool erase = (handled & 1) != 0;
            const bool interrupt = erase && handled >= 3;
            const Uint64 now = SDL_GetTicksNS();
            const Uint64 deadline = !handled ? began + 500000000 :
                motion.started + (interrupt ? motion.duration * 2 / 5 : motion.duration + (handled <= 2 ? 500000000 : 50000000));
            if (now < deadline) return true;
            if (interrupt && !motion.active) return false;
            SDL_Event e{};
            if (erase) {
                e.type = SDL_EVENT_KEY_DOWN;
                e.key.key = SDLK_BACKSPACE;
            } else {
                e.type = SDL_EVENT_TEXT_INPUT;
                e.text.text = "x";
            }
            ++queued;
            return SDL_PushEvent(&e);
        }
    };
    bool render_loop(
        Device* device,
        SDL_Window* window,
        LinuxWindow& native,
        Atlas& atlas,
        PSO* pso,
        SamplerDescriptorHeap* samplers,
        TimelineSemaphore* timeline,
        CommandPool* pools[2],
        GpuCpuRange<byte> slots[2],
        bool probe, bool replay_motion, bool gui_mode, bool test_gui
    )
    {
        GuiView gui;
        GuiQuads gui_paint;
        GuiReplay gui_replay;
        uint64 gui_generation=0, gui_uploaded[2]{};
        if (gui_mode && !gui.init()) {
            fprintf(stderr, "Could not load GUI column or its Foil transition.\n");
            return false;
        }
        State state;
        PreparedPanel panel;
        PanelPaint paint;
        const char* socket_path = probe || gui_mode ? nullptr : getenv("GOO_PANEL_SOCKET");
        if (replay_motion) {
            if (!socket_path || !getenv("GOO_MOTION_SOCKET")) {
                fprintf(stderr, "--test-motion requires GOO_PANEL_SOCKET and GOO_MOTION_SOCKET\n");
                return false;
            }
            strcpy(state.line, "xxxxxxxxxxxxxxxxxxxx");
        } else if (socket_path) {
            if (const char* initial = getenv("GOO_INITIAL_LINE")) {
                if (strlen(initial) >= sizeof(state.line)) return false;
                for (const char* ch = initial; *ch; ++ch)
                    if (*ch < 32 || *ch > 126) return false;
                strcpy(state.line, initial);
            }
        }
        if (socket_path && (!panel.connect_to(socket_path) || !panel.prepare(state.line))) {
            fprintf(stderr, "Cannot initialize the Shrine prepared panel from %s\n", socket_path);
            return false;
        }
        PanelMotion motion;
        const char* motion_socket = probe || gui_mode ? nullptr : getenv("GOO_MOTION_SOCKET");
        if (motion_socket && (!panel.column_height || !motion.connect_to(motion_socket, panel.code_y + panel.box.height))) {
            fprintf(stderr, "Motion requires a Shrine column and a live Foil sampler at %s\n", motion_socket);
            return false;
        }
        MotionReplay replay;
        const float initial_edge = motion.value;
        const float initial_parent = panel.column_height;
        uint32 edit_id = 0;
        uint64 submitted = 0;
        uint32 checks = 0;
        FramePacer pacer;
        bool surface_dirty = true;
        while (true)
        {
            if (replay_motion && !replay.queue(edit_id, motion)) return false;
            SDL_Event e;
            // Let the compositor pace continuous redraw, but submit edits and drags immediately.
            // Waiting in SDL keeps Wayland input dispatchable while the previous frame is pending.
            bool interactive = false;
            while (true)
            {
                bool have_event = SDL_PollEvent(&e);
                if (!have_event && gui_mode) {
                    // The poll sentinel can precede an already queued click. Dispatch it
                    // against the displayed frame before advancing the next animation step.
                    const int queued = SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST);
                    if (queued < 0) return false;
                    have_event = queued > 0;
                }
                if (!have_event) {
                    // Sleep until input or surface damage when the live editor has nothing to present.
                    if (gui_mode && !test_gui && ((!surface_dirty && !gui.paint_dirty && !gui.progress.active) ||
                        (SDL_GetWindowFlags(window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)))) {
                        if (!SDL_WaitEvent(&e)) return false;
                    } else if (!pacer.pending || interactive ||
                               !(replay_motion || test_gui ? SDL_WaitEventTimeout(&e, 4) : SDL_WaitEvent(&e))) break;
                }
                if (gui_mode) {
                    switch (e.type) {
                    case SDL_EVENT_WINDOW_SHOWN:
                    case SDL_EVENT_WINDOW_EXPOSED:
                    case SDL_EVENT_WINDOW_RESIZED:
                    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
                    case SDL_EVENT_WINDOW_RESTORED:
                        surface_dirty = true;
                        break;
                    }
                    if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
                        native.extent = { .x=uint32(e.window.data1), .y=uint32(e.window.data2) };
                    if (test_gui && ((e.type==SDL_EVENT_TEXT_INPUT && e.text.windowID) ||
                        (e.type==SDL_EVENT_KEY_DOWN && e.key.windowID) ||
                        (e.type==SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.windowID) ||
                        (e.type==SDL_EVENT_MOUSE_MOTION && e.motion.windowID))) continue;
                    bool quit=false;
                    if (test_gui && (e.type==SDL_EVENT_TEXT_INPUT || e.type==SDL_EVENT_MOUSE_BUTTON_DOWN))
                        ++gui_replay.handled;
                    if (!gui.handle(e,quit)) { fprintf(stderr,"GUI worker request failed.\n"); return false; }
                    if (quit) return !test_gui;
                    // Present edits before hit-testing the next queued pointer event.
                    if ((test_gui || gui.paint_dirty) && (e.type==SDL_EVENT_TEXT_INPUT ||
                        e.type==SDL_EVENT_MOUSE_BUTTON_DOWN || e.type==SDL_EVENT_KEY_DOWN || (e.type==SDL_EVENT_MOUSE_MOTION && gui.dragging))) break;
                    interactive |= surface_dirty || gui.paint_dirty;
                    continue;
                }
                if (replay_motion && ((e.type == SDL_EVENT_KEY_DOWN && e.key.windowID) ||
                                      (e.type == SDL_EVENT_TEXT_INPUT && e.text.windowID))) continue;
                if (e.type == SDL_EVENT_QUIT || (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE))
                    return !probe && !replay_motion;
                interactive |= e.type == SDL_EVENT_TEXT_INPUT || e.type == SDL_EVENT_KEY_DOWN ||
                               e.type == SDL_EVENT_WINDOW_EXPOSED || (state.dragging && e.type == SDL_EVENT_MOUSE_MOTION);
                handle_input(state, atlas, window, native, e);
            }
            if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)
            {
                SDL_Delay(50);
                continue;
            }
            if (probe)
            {
                if (submitted == 2 || submitted == 3)
                {
                    SDL_Event edit{};
                    edit.type = SDL_EVENT_TEXT_INPUT;
                    edit.text.text = "@";
                    handle_input(state, atlas, window, native, edit);
                }
                if (submitted == 4)
                {
                    SDL_Event change{};
                    change.type = SDL_EVENT_KEY_DOWN;
                    change.key.key = SDLK_TAB;
                    handle_input(state, atlas, window, native, change);
                }
            }
            if (socket_path && state.edited && !panel.prepare(state.line))
                return false;
            if (socket_path) state.repack = false;
            if (state.repack)
            {
                wait_timeline({ .semaphore = timeline, .value = submitted });
                for (int i = 1; i < atlas.count; ++i)
                {
                    atlas.allocator.free(atlas.pages[i].image);
                    atlas.pages[i] = {};
                }
                atlas.count = atlas.count ? 1 : 0;
                memset(atlas.text, 0, sizeof(atlas.text));
                atlas.page_size = atlas.page_size == 128 ? 32 : 128;
                state.repack = false;
            }
            if (submitted >= 2)
                wait_timeline({ .semaphore = timeline, .value = submitted - 1 });
            const int slot = int(submitted % 2);
            reset_command_pool(pools[slot]);
            CommandBuffer* commands = begin_commands(pools[slot]);
            const SwapchainFrame target = acquire(commands);
            if (!target.render_view)
            {
                SDL_Delay(16);
                continue;
            }
            BumpAllocator data(slots[slot], get_device_caps(device).root_alignment);
            // Reserve the same address in each frame slot before any variable-size uploads.
            GpuCpuRange<Quad> instances{};
            constexpr uint32 gui_quad_limit = 8192;
            if (gui_mode) instances = data.allocate<Quad>(gui_quad_limit);
            else if (socket_path) instances = data.allocate<Quad>(quad_limit);
            Recording frame{ commands, data };
            if (!atlas.count)
            {
                if (!new_page(atlas, frame, 256))
                    return false;
                if (panel.column_height) {
                    for (auto& mask : panel.siblings) {
                        if (!new_page(atlas, frame, 512)) return false;
                        mask.page = atlas.count-1;
                        byte* pixels = reserve_patch(frame, atlas.pages[mask.page], 0, 0, mask.width, mask.height);
                        if (!pixels) return false;
                        memcpy(pixels, mask.pixels.data(), mask.width * mask.height);
                    }
                    if (!new_page(atlas, frame, atlas.page_size)) return false;
                }
                for (int c = 32; !socket_path && !gui_mode && c <= 126; ++c)
                    if (!ensure_glyph(atlas, frame, c, true))
                        return false;
            }
            if (gui_mode) {
                atlas.text_pixels = 26;
                if (!gui.layout(window)) return false;
                if (gui.glyphs_dirty) {
                    for (const GuiField& field : gui.column.fields)
                        for (unsigned char ch : field.text)
                            if (ch != '\n' && !ensure_glyph(atlas,frame,ch,false)) return false;
                    for (unsigned char ch : gui.preedit)
                        if (!ensure_glyph(atlas,frame,ch,false)) return false;
                    gui.glyphs_dirty=false;
                }
            } else if (socket_path)
            {
                atlas.text_pixels = int(lroundf(panel.box.font_size * 2));
                const size_t dirty = !paint.generation || !panel.paragraph_patch() ? panel.runs.size() : panel.runs.size() - 1;
                for (size_t i = 0; (!paint.generation || state.edited) && i < dirty; ++i)
                    for (unsigned char ch : panel.runs[i].text)
                        if (!ensure_glyph(atlas, frame, ch, false))
                            return false;
            }
            else
            {
                for (const char* line : { static_cast<const char*>(state.line), "answer" })
                    for (const char* c = line; *c; ++c)
                        if (!ensure_glyph(atlas, frame, *c, false))
                            return false;
            }
            if (frame.bytes)
                barrier(commands, Stage::transfer, Access::transfer_write, Stage::fragment, Access::shader_read);

            const bool edited = state.edited;
            if (state.edited)
            {
                atlas.edit_bytes = frame.bytes;
                state.edited = false;
            }
            const Uint64 now = SDL_GetTicksNS();
            const float previous_target = motion.target;
            if (motion_socket && !motion.advance(now, panel.code_y + panel.box.height)) {
                fprintf(stderr, "Foil pin sample failed\n");
                return false;
            }
            if (edited) {
                ++edit_id;
                if (replay_motion) {
                    if (!motion.retarget || (edit_id >= 4 && !(edit_id & 1) && !(motion.start > initial_edge && motion.start < previous_target))) {
                        fprintf(stderr,"Motion replay failed at edit %u (edge %.5f)\n", edit_id, motion.start);
                        return false;
                    }
                }
            }
            const float displacement = motion.value - motion.target;
            List inspector;
            List& list = socket_path ? paint.list : inspector;
            uint32 instance_count = 0;
            if (gui_mode) {
                if (gui.paint_dirty) {
                    gui_paint.items.clear();
                    paint_column(gui_paint,gui,atlas);
                    if (gui_paint.items.size()>gui_quad_limit) { fprintf(stderr,"Too many visible GUI quads.\n"); return false; }
                    ++gui_generation;
                    gui.paint_dirty=false;
                }
                instance_count = uint32(gui_paint.items.size());
                if (instance_count && gui_uploaded[slot]!=gui_generation) {
                    memcpy(instances.cpu,gui_paint.items.data(),instance_count*sizeof(Quad));
                    gui_uploaded[slot]=gui_generation;
                }
            } else if (socket_path)
            {
                paint.update(atlas, panel, target, SDL_GetWindowDisplayScale(window), edited, fminf(0, displacement));
                if (paint.uploaded[slot] != paint.generation) {
                    memcpy(instances.cpu, list.items, list.count * sizeof(Quad));
                    paint.uploaded[slot] = paint.generation;
                }
            }
            else
            {
                compose(list, atlas, state, frame.bytes, timeline_completed_value(timeline));
                instances = data.allocate<Quad>(list.count);
                memcpy(instances.cpu, list.items, list.count * sizeof(Quad));
            }
            if (!gui_mode) instance_count=list.count;
            const GpuCpuRange<AtlasRoot> root = data.allocate_root<AtlasRoot>();
            *root.cpu = { .quads = instances.gpu, .to_clip = { 2 / (gui_mode ? float(gui.view_w) : socket_path ? float(target.extent.x) : width), 2 / (gui_mode ? float(gui.view_h) : socket_path ? float(target.extent.y) : height) },
                          .edge_delta = displacement * paint.scale, .first_sibling = paint.first_sibling };
            set_texture_descriptor_heap(commands, atlas.descriptors);
            set_sampler_descriptor_heap(commands, samplers);
            const float4 bg = color(0x171c18);
            begin_render_pass(commands, { .colors = { { .render_view = target.render_view, .load = LoadOp::clear, .clear = { bg.x, bg.y, bg.z, 1 } } } });
            const float zoom = fminf(target.extent.x / width, target.extent.y / height);
            if (!socket_path && !gui_mode)
                set_viewport(
                    commands,
                    { .x = (target.extent.x - width * zoom) / 2, .y = (target.extent.y - height * zoom) / 2, .width = width * zoom, .height = height * zoom }
                );
            bind_pso(commands, pso);
            draw(commands, root.gpu, 6, instance_count);
            end_render_pass(commands);
            end_commands(commands);
            ++submitted;
            if (!probe && (!gui_mode || test_gui || gui.progress.active))
                pacer.request(native.wayland_surface);
            submit_and_present(device, { .commands = { commands }, .completion = { .semaphore = timeline, .value = submitted } });
            surface_dirty = false;
            if (test_gui) {
                bool done=false;
                if (!gui_replay.tick(gui,done)) {
                    fprintf(stderr,"GUI replay failed at stage %u.\n",gui_replay.stage);
                    return false;
                }
                if (done) return true;
            }
            if (motion.trace) {
                fprintf(motion.trace, "%llu,%u,%llu,%.8f,%.8f,%.8f,%.8f,%.8f,%d,%d,%.8f,%.8f,%llu\n",
                        (unsigned long long)submitted, edit_id, (unsigned long long)now, motion.target, motion.value,
                        panel.status_y + displacement, panel.status_origin(panel.status_offsets.size()-1) + displacement,
                        panel.column_height, motion.active, motion.retarget, motion.before, motion.start, (unsigned long long)motion.sample_ns);
            }
            for (int i = 0; i < atlas.count; ++i)
                if (list.used[i])
                    atlas.pages[i].last_use = submitted;
            if (replay_motion && edit_id == MotionReplay::edits && !motion.active && now - motion.started >= motion.duration + 500000000) {
                return motion.value == initial_edge && panel.column_height == initial_parent && !strcmp(state.line, "xxxxxxxxxxxxxxxxxxxx");
            }
            if (probe)
            {
                const bool expected_upload = submitted == 1 || submitted == 3 || submitted == 5;
                if ((frame.bytes != 0) != expected_upload || (submitted == 5 && atlas.count <= 2))
                    return false;
                printf("frame %llu: draw=1 bytes=%u specimen_pages=%d\n", (unsigned long long)submitted, frame.bytes, atlas.count - 1);
                if (++checks == 6)
                    return true;
            }
        }
    }
    bool demo(Device* device, SDL_Window*& window, LinuxWindow& native, FT_Face face, bool probe, bool replay_motion,
              bool gui_mode, bool test_gui, bool scene_mode, const char* second)
    {
        PSO* pso = scene_mode ? nullptr : pipeline(device, SDL_getenv("GOO_ATLAS_FRAGMENT"));
        if (!scene_mode && !pso) return false;
        SamplerDescriptorHeap* samplers = create_sampler_descriptor_heap(device, scene_mode ? 2 : 1);
        bool ok = false;
        if (samplers)
        {
            write_sampler_descriptor(samplers, 0, { .min_filter = Filter::nearest, .mag_filter = Filter::nearest,
                .address_u = AddressMode::clamp_to_edge, .address_v = AddressMode::clamp_to_edge });
#ifdef PETAFAB_PREPARED_SCENE
            if (scene_mode)
            {
                write_sampler_descriptor(samplers, 1, { .min_filter = Filter::linear, .mag_filter = Filter::linear,
                    .address_u = AddressMode::clamp_to_edge, .address_v = AddressMode::clamp_to_edge });
                ok = scene_loop(device, window, native, face, pso, samplers, second);
                window = nullptr;
            }
            else
#else
            (void)second;
#endif
            {
                WindowFrames frames{device};
                if (frames.open(face, false))
                    ok = render_loop(device, window, native, *frames.atlas, pso, samplers, frames.timeline, frames.pools, frames.slots,
                                     probe, replay_motion, gui_mode, test_gui);
                wait_idle(device);
            }
            destroy_sampler_descriptor_heap(samplers);
        }
        if (pso) destroy_pso(pso);
        return ok;
    }
} // namespace

static void report_gpu_error(const char* message, bool) noexcept
{
    fprintf(stderr, "Petafab GPU: %s\n", message);
}

int main(int argc, char** argv)
{
    set_error_callback(report_gpu_error);
    SDL_WindowFlags window_flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    bool self_test = false, replay_motion = false, gui_mode=false, scene_mode=false;
    bool test_gui = false;
    const char* second = nullptr;
    for (int i = 1; i < argc; ++i)
    {
        if (strcmp(argv[i], "--fullscreen") == 0)
            window_flags |= SDL_WINDOW_FULLSCREEN;
        else if (strcmp(argv[i], "--scene")==0) {
#ifdef PETAFAB_PREPARED_SCENE
            scene_mode=true;
#else
            fprintf(stderr,"--scene requires the nlohmann_json build dependency.\n");
            return 1;
#endif
        }
        else if (strcmp(argv[i], "--second") == 0 && i + 1 < argc && !second) second = argv[++i];
        else if (strcmp(argv[i], "--gui")==0) gui_mode=true;
        else if (strcmp(argv[i],"--test-gui")==0) {
            gui_mode=true;
            test_gui = true;
            window_flags |= SDL_WINDOW_NOT_FOCUSABLE;
        }
        else if (strcmp(argv[i], "--test-motion") == 0) {
            replay_motion = true;
            window_flags |= SDL_WINDOW_NOT_FOCUSABLE;
        }
        else if (strcmp(argv[i], "--self-test") == 0)
            self_test = true;
        else
        {
            fprintf(stderr, "Usage: %s [--fullscreen] [--self-test | --test-motion | --scene [--second PAGE] | --gui | --test-gui]\n", argv[0]);
            return 1;
        }
    }

    if (int(self_test) + int(replay_motion) + int(gui_mode) + int(scene_mode) > 1) return 1;
    if (second && (!scene_mode || !*second)) return 1;
    if (scene_mode) SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
    const char* blend_space = scene_mode ? getenv("PETAFAB_BLEND_SPACE") : nullptr;
    if (blend_space && strcmp(blend_space, "srgb") == 0) canvas_format = Format::bgra8_unorm;
    else if (blend_space && strcmp(blend_space, "linear") != 0) {
        fprintf(stderr, "PETAFAB_BLEND_SPACE accepts srgb or linear.\n");
        return 1;
    }
    FT_Library ft{};
    FT_Face face{};
    if (FT_Init_FreeType(&ft) || FT_New_Face(ft, GOO_FONT, 0, &face))
    {
        fprintf(stderr, "Cannot open Goo mono400 from %s\n", GOO_FONT);
        return 1;
    }
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        fprintf(stderr, "%s\n", SDL_GetError());
        return 1;
    }
    const char* title = "Petafab | Goo glyph atlas";
    if (scene_mode) title = getenv("PETAFAB_GALLERY") ? "Goobase | Petafab" : "Petafab | Goo workspace";
    if (gui_mode) title = "Petafab | Text fields";
    SDL_Window* window = SDL_CreateWindow(title,int(width),int(height),window_flags);
    LinuxWindow native{};
    Device* device = nullptr;
    if (window && init_linux_window(native, window))
        device = create_device({ .window = &native, .swapchain_format = canvas_format,
                                 .desired_swapchain_image_count = scene_mode ? scene_slots : demo_slots }).device;
    bool ok = false;
    if (device)
    {
        const char* mode = SDL_getenv("PETAFAB_PRESENT_MODE");
        if (scene_mode && mode && strcmp(mode, "mailbox") == 0)
        {
            if (!native.wayland_surface || set_swapchain_vsync(device, false) != Error::none)
                fprintf(stderr, "Mailbox unavailable for this window. Using FIFO.\n");
        }
        printf("%s / %s\n", SDL_GetCurrentVideoDriver(), get_device_caps(device).device_name);
        if (!replay_motion && !test_gui) SDL_StartTextInput(window);
        ok = demo(device, window, native, face, self_test, replay_motion, gui_mode, test_gui, scene_mode, second);
        if (window && !replay_motion && !test_gui) SDL_StopTextInput(window);
        destroy_device(device);
    }
    if (!ok)
        fprintf(stderr, "Goo atlas setup or rendering failed (%s)\n", SDL_GetError());
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    FT_Done_Face(face);
    FT_Done_FreeType(ft);
    return ok ? 0 : 1;
}
