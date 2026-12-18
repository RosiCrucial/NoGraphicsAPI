// Uses the same quad shader, bounded frame storage and recyclable R8 atlas as the other Petafab views.
struct SceneFonts
{
    FontPaths outlines;
    FT_Library library = nullptr;
    FT_Face cjk_fallback = nullptr;
    FT_Face fallback_faces[foil_input::fallbackCount]{};
    bool tried[foil_input::fallbackCount]{};
    bool tried_cjk = false;
    std::map<std::string, FT_Face> faces;
    goo_text::Cache cached;
    goo_text::Run run;
    uint64 atlas_generation = 0;
    float glyph_density = 0;
    bool full = false;

    void reset_atlas(float density)
    {
        // Pages keep their texture and descriptor. reserve_patch() orders new copies after
        // earlier fragment reads on the same queue. Only CPU-side coordinates expire.
        cached.clear();
        full = false;
        glyph_density = density;
        ++atlas_generation;
    }


    ~SceneFonts()
    {
        for (auto& entry : faces)
            FT_Done_Face(entry.second);
        for (FT_Face f : fallback_faces) if (f) FT_Done_Face(f);
        if (cjk_fallback) FT_Done_Face(cjk_fallback);
        if (library)
            FT_Done_FreeType(library);
    }

    FT_Face face(const std::string& name)
    {
        auto it = faces.find(name);
        if (it != faces.end())
            return it->second;
        if (name.starts_with("component-Code-")) {
#ifdef GOO_COMPONENT_FONTCONFIG
            // Use the same platform font for measuring, rasterizing and hit testing.
            std::string family="DejaVu Sans Mono";
            for (const char* candidate:{"Menlo","Consolas","Monaco"})
                if (name.rfind(std::string("component-Code-")+candidate,0)==0) family=candidate;
            FcPattern* pattern=FcPatternCreate();
            if (pattern) {
                FcPatternAddString(pattern,FC_FAMILY,reinterpret_cast<const FcChar8*>(family.c_str()));
                FcPatternAddInteger(pattern,FC_WEIGHT,name.find("bold")!=std::string::npos ? FC_WEIGHT_BOLD : FC_WEIGHT_REGULAR);
                FcPatternAddInteger(pattern,FC_SLANT,name.find("italic")!=std::string::npos ? FC_SLANT_ITALIC : FC_SLANT_ROMAN);
                FcConfigSubstitute(nullptr,pattern,FcMatchPattern); FcDefaultSubstitute(pattern);
                FcResult status; FcPattern* match=FcFontMatch(nullptr,pattern,&status); FcPatternDestroy(pattern);
                FT_Face styled=nullptr;
                if (match) {
                    FcChar8* file=nullptr; int index=0;
                    if (FcPatternGetString(match,FC_FILE,0,&file)==FcResultMatch) {
                        FcPatternGetInteger(match,FC_INDEX,0,&index);
                        if (FT_New_Face(library,reinterpret_cast<const char*>(file),index,&styled)) styled=nullptr;
                    }
                    FcPatternDestroy(match);
                }
                if (styled) { faces.emplace(name,styled); return styled; }
            }
#endif
            return face("goo-Mono400");
        }
        const char* dir = getenv("PETAFAB_FONT_DIR");
        if (!dir)
            return nullptr;
        FT_Face f = nullptr;
        const auto path = std::string(dir) + "/" + name + ".ttf";
        if (FT_New_Face(library, path.c_str(), 0, &f))
        {
            fprintf(stderr, "Missing prepared font %s\n", path.c_str());
            return nullptr;
        }
        faces.emplace(name, f);
        return f;
    }

#ifdef GOO_COMPONENT_FONTCONFIG
    FT_Face open_face(const char* family, int weight, uint32_t cp = 0)
    {
        FcPattern* pattern = FcPatternCreate();
        if (!pattern) return nullptr;
        FcPatternAddString(pattern, FC_FAMILY, reinterpret_cast<const FcChar8*>(family));
        FcPatternAddInteger(pattern, FC_WEIGHT, weight);
        if (cp)
        {
            FcCharSet* chars = FcCharSetCreate();
            if (chars)
            {
                FcCharSetAddChar(chars, cp);
                FcPatternAddCharSet(pattern, FC_CHARSET, chars);
                FcCharSetDestroy(chars);
            }
        }
        FcConfigSubstitute(nullptr, pattern, FcMatchPattern);
        FcDefaultSubstitute(pattern);
        FcResult status;
        FcPattern* match = FcFontMatch(nullptr, pattern, &status);
        FcPatternDestroy(pattern);
        if (!match) return nullptr;
        FcChar8* matched = nullptr;
        FcChar8* file = nullptr;
        int index = 0;
        FT_Face face = nullptr;
        if ((cp || (FcPatternGetString(match, FC_FAMILY, 0, &matched) == FcResultMatch &&
            SDL_strcasecmp(reinterpret_cast<const char*>(matched), family) == 0)) &&
            FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch)
        {
            FcPatternGetInteger(match, FC_INDEX, 0, &index);
            // The high bits identify named instances of a variable face.
            if (FT_New_Face(library, reinterpret_cast<const char*>(file), index, &face))
                face = nullptr;
        }
        FcPatternDestroy(match);
        if (face && cp && !FT_Get_Char_Index(face, cp))
        {
            FT_Done_Face(face);
            return nullptr;
        }
        return face;
    }
#endif

    goo_scene::Json component_fonts()
    {
        goo_scene::Json result = goo_scene::Json::object();
#ifdef GOO_COMPONENT_FONTCONFIG
        if (!FcInit()) return result;
        // GPUI's Linux UI fallback order. Require an installed family match:
        // Fontconfig's final substitute can be unrelated to the requested name.
        constexpr const char* families[] =
            {"Lilex", "IBM Plex Sans", "Helvetica", "Segoe UI", "Ubuntu", "Adwaita Sans",
             "Cantarell", "Noto Sans", "DejaVu Sans", "Arial"};
        constexpr int weights[] = {FC_WEIGHT_REGULAR, FC_WEIGHT_MEDIUM, FC_WEIGHT_DEMIBOLD, FC_WEIGHT_BOLD};
        constexpr const char* tokens[] = {"component-Sans400", "component-Sans500", "component-Sans600", "component-Sans700"};
        for (const char* family : families)
        {
            for (unsigned index = 0; index < 4; ++index)
            {
                FT_Face f = open_face(family, weights[index]);
                if (!f || !f->units_per_EM)
                {
                    if (f) FT_Done_Face(f);
                    if (!index) break;
                    continue;
                }
                std::vector<int> widths;
                for (FT_ULong cp = 32; cp < 256; ++cp)
                {
                    const auto glyph = FT_Get_Char_Index(f, cp);
                    widths.push_back(glyph && !FT_Load_Glyph(f, glyph, FT_LOAD_NO_SCALE | FT_LOAD_NO_BITMAP)
                        ? int(f->glyph->metrics.horiAdvance) : -1);
                }
                faces.emplace(tokens[index], f);
                result[tokens[index]] = {{"family",family}, {"style",f->style_name ? f->style_name : ""},
                                         {"units",f->units_per_EM},{"widths",std::move(widths)}};
            }
            if (!result.empty()) break;
        }
#endif
        return result;
    }

    FT_Face fallback_face(int i)
    {
        if (tried[i]) return fallback_faces[i];
        tried[i] = true;
        FT_Face& face = fallback_faces[i];
        if (const char* dir = SDL_getenv("PETAFAB_FONT_DIR")) {
            char* file = nullptr;
            SDL_asprintf(&file, "%s/%s.ttf", dir, foil_input::fallback[i]);
            FT_New_Face(library, file, 0, &face);
            SDL_free(file);
            if (!face && (i == 1 || i == 2)) {
                SDL_asprintf(&file, "%s/%s-Regular.ttf", dir, foil_input::fallback[i]);
                FT_New_Face(library, file, 0, &face);
                SDL_free(file);
            }
        }
#ifdef GOO_COMPONENT_FONTCONFIG
        if (!face && (i == 1 || i == 2))
            face = open_face(i == 1 ? "Noto Sans Hebrew" : "Noto Naskh Arabic", FC_WEIGHT_REGULAR);
#endif
        return face;
    }

    FT_UInt resolve_glyph(FT_Face& f, uint32_t cp)
    {
        FT_UInt glyph_index = goo_text::resolve(*this, f, cp);
        if (!glyph_index && !tried_cjk)
        {
            if (const char* path = getenv("PETAFAB_CJK_FONT"))
            {
                tried_cjk = true;
                FT_New_Face(library, path, 0, &cjk_fallback);
            }
#ifdef GOO_COMPONENT_FONTCONFIG
            else if ((cp >= 0x2e80 && cp <= 0x9fff) || (cp >= 0xac00 && cp <= 0xd7af) ||
                     (cp >= 0xf900 && cp <= 0xfaff) || (cp >= 0xff00 && cp <= 0xffef) ||
                     (cp >= 0x20000 && cp <= 0x323af))
            {
                tried_cjk = true;
                cjk_fallback = open_face("Noto Sans CJK SC", FC_WEIGHT_REGULAR, cp);
            }
#endif
        }
        if (!glyph_index && cjk_fallback)
        {
            glyph_index = FT_Get_Char_Index(cjk_fallback, cp);
            if (glyph_index) f = cjk_fallback;
        }
        return glyph_index;
    }

    const Glyph* get(Atlas& a, Recording& frame, FT_Face f, int size, uint32_t cp, bool vector = false)
    {
        // Scalar keys are distinct from shaped glyph IDs. Alias fallback glyphs
        // to the resolved face so missing code points share one uploaded mask.
        const goo_text::Cache::Key key{size_t(f), float(size), cp | (vector ? 0xc0000000u : 0x80000000u)};
        if (const Glyph* hit=cached.find(key)) return hit;
        FT_UInt index=resolve_glyph(f,cp);
        if (vector) {
            if (const OutlineGlyph* path=outlines.get(a.paths,f,index)) {
                if (!goo_text::load(f,size,index)) return nullptr;
                Glyph metric{};
                metric.advance=float(f->glyph->linearHoriAdvance)/65536.f;
                metric.outline=uint32(path-outlines.entries)+1;
                return cached.insert(key,metric);
            }
        }
        const Glyph* g=get_index(a,frame,f,size,index);
        return g ? cached.insert(key,*g,true) : nullptr;
    }

    const Glyph* get_index(Atlas& a, Recording& frame, FT_Face f, int size, FT_UInt glyph_index)
    {
        const goo_text::Cache::Key key{size_t(f), float(size), glyph_index};
        if (const Glyph* hit = cached.find(key)) return hit;
        Glyph g{};
        if (!goo_text::load(f, size, glyph_index) || !goo_text::render(f->glyph, g)) return nullptr;
        if (g.w && g.h)
        {
            constexpr int extent = 512;
            int w = g.w + 2, h = g.h + 2;
            if (w > extent || h > extent)
            {
                fprintf(stderr, "Glyph %u at %d px needs %dx%d, frame uploads %u bytes.\n", glyph_index, size, w, h, frame.bytes);
                return nullptr;
            }
            if (!cached.place(g, extent, max_pages)) { full = true; return nullptr; }
            if (g.page == a.count && !allocate_page(a, frame, extent)) return nullptr;
            // Only the glyph and its one-pixel filtering border are ever sampled.
            byte* patch = reserve_patch(frame, a.pages[g.page], g.x - 1, g.y - 1, w, h);
            if (!patch) return nullptr;
            goo_text::mask(f->glyph->bitmap, patch);
        }
        return cached.insert(key,g);
    }
};
#ifdef GOO_BIDI
#include "scene_bidi.hpp"
#else
struct ShapedLines {};
#endif


// The embedded column uses the same editor, hit testing and pinned transition
// as --gui. Its coordinates are local to the rectangle supplied by the host.
struct EmbeddedColumn
{
    GuiView editor;
    bool visible = false, active = false;
    uint64 glyph_generation = 0;
    goo_scene::Rect hit_area{};

    bool input(SDL_Event event, bool& consumed)
    {
        consumed = false;
        if (!visible) return true;
        const SDL_Rect& pane = editor.pane;
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            event.button.x -= float(pane.x);
            event.button.y -= float(pane.y);
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
                active = hit_area.contains(event.button.x + float(pane.x), event.button.y + float(pane.y));
            consumed = active || editor.dragging;
        }
        else if (event.type == SDL_EVENT_MOUSE_MOTION)
        {
            consumed = editor.dragging;
            event.motion.x -= float(pane.x);
            event.motion.y -= float(pane.y);
        }
        else if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_TEXT_INPUT ||
                 event.type == SDL_EVENT_TEXT_EDITING)
        {
            consumed = active;
            if (active && event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE &&
                editor.preedit.empty())
            {
                active = false;
                return true;
            }
        }
        else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST)
            editor.dragging = false;
        if (!consumed) return true;
        bool quit = false;
        return editor.handle(event, quit);
    }

    bool draw(const goo_scene::Item& item, SDL_Window* window, SceneFonts& fonts,
              Atlas& atlas, Recording& frame, GuiQuads& list)
    {
        if (editor.column.fd < 0 && !editor.init()) return false;
        visible = true;
        editor.pane = {int(item.x), int(item.y), int(item.w), int(item.h)};
        if (!editor.layout(window)) return false;
        hit_area = {item.x, item.y, item.w, item.h};
        if (item.clip) hit_area = hit_area.intersect(*item.clip);
        if (glyph_generation != fonts.atlas_generation)
        {
            atlas.text_pixels = 26; // Same glyph resolution as the standalone column.
            FT_Face face = fonts.face("goo-Mono400");
            if (!face) return false;
            for (int c = 32; c < 127; ++c)
            {
                const Glyph* glyph = fonts.get(atlas, frame, face, atlas.text_pixels, uint32(c));
                if (!glyph) return false;
                atlas.text[c] = *glyph;
            }
            glyph_generation = fonts.atlas_generation;
        }
        const size_t first = list.items.size();
        paint_column(list, editor, atlas);
        for (size_t i = first; i < list.items.size(); ++i)
        {
            Quad& q = list.items[i];
            q.bounds.x += item.x; q.bounds.z += item.x;
            q.bounds.y += item.y; q.bounds.w += item.y;
        }
        return true;
    }
};

// Local, immutable image resources. The upload has its own heap because a document
// illustration can exceed a frame's staging slot. Both heaps outlive in-flight draws.
static int image_page(Atlas& atlas, Recording& frame, const std::string& key, bool material = false)
{
    const char* directory = SDL_getenv(material ? "PETAFAB_MATERIAL_DIR" : "PETAFAB_IMAGE_DIR");
    if (key.empty() || key.size() > 64 ||
        key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") != key.npos)
        return -1;
    for (int i = 0; i < atlas.image_count; ++i)
        if (material == atlas.images[i].material && key == atlas.images[i].key)
            return atlas.images[i].texture.texture ? max_pages + i : -1;
    if (atlas.image_count >= max_scene_images) return -1;

    const int index = atlas.image_count++;
    auto& image = atlas.images[index];
    image.material = material;
    SDL_strlcpy(image.key, key.c_str(), sizeof(image.key));
    auto open_image = [&](const std::string& root) {
        return SDL_IOFromFile((root + "/" + key + ".rgba").c_str(), "rb");
    };
    SDL_IOStream* file = directory ? open_image(directory) : nullptr;
    if (!file && !material)
    {
        if (const char* bundled = SDL_getenv("PETAFAB_BUNDLED_IMAGE_DIR"))
            file = open_image(bundled);
        else if (const char* fonts = SDL_getenv("PETAFAB_FONT_DIR"))
            file = open_image(std::string(fonts) + "/../goo/gallery");
    }
    if (!file) return -1;
    Uint32 w = 0, h = 0;
    const bool header = SDL_ReadU32LE(file, &w) && SDL_ReadU32LE(file, &h);
    if (!header || (material && (w != 768 || h != 1024)) || !w || !h || w > 2048 || h > 2048 || w * h > 1024 * 1024 ||
        SDL_GetIOSize(file) != Sint64(8 + w * h * 4))
    {
        SDL_CloseIO(file);
        return -1;
    }
    const uint32 bytes = w * h * 4;
    image.staging = create_gpu_heap(atlas.device, bytes);
    const bool loaded = image.staging.owner && SDL_ReadIO(file, image.staging.range.cpu, bytes) == bytes;
    SDL_CloseIO(file);
    if (!loaded) return -1;
    image.texture = atlas.allocator.allocate({ .extent = { .x = w, .y = h, .z = 1 },
        .format = material || canvas_format == Format::bgra8_unorm ? Format::rgba8_unorm : Format::rgba8_srgb, .usage = TextureUsage::sampled | TextureUsage::transfer_destination });
    if (!image.texture.texture) return -1;
    initialize_texture(frame.commands, image.texture.texture);
    copy_memory_to_texture(frame.commands, gpu_range(image.staging), image.texture.texture,
        { .extent = { .x = w, .y = h, .z = 1 } });
    barrier(frame.commands, Stage::transfer, Access::transfer_write, Stage::fragment, Access::shader_read);
    write_texture_descriptor(atlas.descriptors, max_pages + index, image.texture.texture, TextureDescriptorType::sampled);
    if (material && SDL_getenv("PETAFAB_PATH_TRACE")) SDL_Log("Surface %s uploaded: %u bytes", key.c_str(), bytes);
    return max_pages + index;
}

#include "scene_model.hpp"
struct ScenePainter
{
    SceneBanks& banks;
    TimelinePoint next_use;
    goo_scene::View& scene;
    SceneFonts& fonts;
    ShapedLines& shaped_lines;
    EmbeddedColumn& column;
    Atlas& atlas;
    Recording& frame;
    SDL_Window* window;
    GuiQuads list;
    float density;
    uint32 pixel_width, pixel_height;
    struct Run
    {
        Scissor clip;
        size_t first, count;
        const goo_scene::Item* model = nullptr;
        const ModelGeometry* geometry = nullptr;
        float turns = 0;
        bool snapshot = false;
        bool moving = false;
        float2 shift{};
    };
    std::vector<Run> runs;
    Uint64 sample_ns = SDL_GetTicksNS();
    bool local_animation = false;
    // Static mesh data, variable camera. Once rasterized it is an ordinary
    // image in the same clipped primitive stream as the surrounding text.
    static constexpr uint32 model_page = max_pages + max_scene_images + 2 * scene_slots;
    Run viewport{};
    size_t drawn = 0;
    uint32 transforms = 0, rasterized = 0;
    bool replay = false;

    float image_rotation(const goo_scene::Item& i) {
        using Spin = goo_scene::Item::Spin;
        if (i.spin == Spin::none) return i.image_turns;
        local_animation = true;
        const Uint64 period = Uint64(i.spin_ms) * SDL_NS_PER_MS;
        float t = float((sample_ns-scene.motion_epoch_ns) % period) / float(period);
        return i.image_turns + float(foil_input::turn(t, int(i.spin) - 1));
    }

    Scissor scissor(const goo_scene::Rect& r) const
    {
        // A pixel belongs to the clip when its center is inside the half-open logical box.
        auto edge = [](float v, uint32 pixels, int logical) -> int32 {
            return int32(std::clamp(std::ceil(double(v) * pixels / logical - .5), 0.0, double(pixels)));
        };
        int32 x = edge(r.x, pixel_width, scene.width), y = edge(r.y, pixel_height, scene.height);
        return {x, y, uint32(edge(r.x + r.w, pixel_width, scene.width) - x),
                      uint32(edge(r.y + r.h, pixel_height, scene.height) - y)};
    }

    static uint32_t codepoint(const std::string& text, size_t pos, size_t end)
    {
        auto byte_at = [&](size_t index) { return static_cast<unsigned char>(text[index]); };
        const size_t length = end - pos;
        if (length == 1)
            return byte_at(pos);
        uint32_t value = byte_at(pos) & ((1u << (7 - length)) - 1u);
        for (++pos; pos < end; ++pos)
            value = (value << 6) | (byte_at(pos) & 0x3f);
        return value;
    }

    void path_quad(uint32 first, float4 b, float ox, float oy, float em, uint32 ink,
                   float left = -INFINITY, float right = INFINITY,
                   float top = -INFINITY, float bottom = INFINITY)
    {
        if (b.x >= b.z || b.y >= b.w || em <= 0) return;
        const float pad = 1.f / density;
        const float x0 = fmaxf(ox + b.x * em - pad, left), x1 = fminf(ox + b.z * em + pad, right);
        if (x1 <= x0) return;
        const float y0 = fmaxf(oy - b.w * em - pad, top), y1 = fminf(oy - b.y * em + pad, bottom);
        if (y1 <= y0) return;
        const float sx = pathBands / (b.z - b.x), sy = pathBands / (b.w - b.y);
        list.add({.bounds = {x0, y0, x1, y1}, .uv = {(x0-ox)/em, (oy-y0)/em, (x1-ox)/em, (oy-y1)/em},
                  .fill = color(ink), .stroke = {sx, sy, -b.x*sx, -b.y*sy},
                  .radius = em, .page = first, .textured = atlasPath});
    }

#ifdef GOO_BIDI
    bool bidi_line(const goo_scene::Item& item,const std::string& text,FT_Face face,float x,float base,
                   float width,bool editing,float left_inset,float right_inset,bool plain,int ink,const ShapedLine* prepared=nullptr) {
        const int pixels=std::max(1,int(std::round(item.size*density)));
        const ShapedLine& shaped = prepared ? *prepared : shaped_lines.get(fonts, face, text.c_str(), text.size(), pixels, item.rtl, item.sensitive);
        float scale=item.size/pixels;
        float advance_scale=width>=0 && shaped.width>0 ? width/shaped.width : scale;
        float measured=shaped.width*advance_scale;
        if (item.text_end) x-=measured;
        if (item.input_alignment=="right") x=item.x+item.w-(x-item.x)-measured;
        else if (item.input_alignment=="center") x=item.x+(item.w-measured)*.5f;
        float left=item.x+left_inset+2,right=item.x+item.w-right_inset-2;
        const goo_scene::View::Selection selection=scene.paint_selection();
        float caret=0;
        float best=-1;
        for (auto [offset,position]:shaped.stops) if (offset==selection.caret) {
            float candidate=position*advance_scale;
            float distance=scene.caret_affinity ? std::abs(x+candidate-scene.scroll_x-*scene.caret_affinity) : 0;
            if (best<0 || distance<best) {best=distance;caret=candidate;}
        }
        if (editing) {
            float slack=std::max(0.f,measured-(right-left)+4);
            float low=item.input_alignment=="right" ? -slack : 0.f;
            scene.scroll_x=std::clamp(scene.scroll_x,low,slack+low);
            scene.scroll_x=std::clamp(scene.scroll_x,x+caret-right+1,x+caret-left);
            if (measured<right-left) scene.scroll_x=0;
            x-=scene.scroll_x;scene.selection_fits=measured<=right-left;
        }
        if (item.editable() && !plain) {
            auto& stops=scene.input_stops[item.id];
            for (auto [offset,pos]:shaped.stops) stops.emplace_back(offset,x+pos*advance_scale);
            if (editing) for (auto& seg:shaped.segments) {
                if (seg.first<SDL_min(selection.caret,selection.anchor) || seg.last>SDL_max(selection.caret,selection.anchor)) continue;
                float a=std::max(left,x+seg.left*advance_scale),b=std::min(right,x+seg.right*advance_scale);
                if (b>a) box(list,a,base-item.size,b-a,item.size*1.18f,0xc5d9ec);
            }
        }
        for (auto& pos:shaped.glyphs) {
            if (atlas.paths.text) {
                const OutlineGlyph* path = fonts.outlines.get(atlas.paths, pos.face, pos.id);
                if (path) {
                    path_quad(path->first, path->bounds, x + pos.x * advance_scale, base + pos.y * scale,
                              item.size, ink >= 0 ? ink : item.ink >= 0 ? item.ink : 0,
                              item.editable() ? left : -INFINITY, item.editable() ? right : INFINITY);
                    continue;
                }
            }
            const Glyph* g=fonts.get_index(atlas,frame,pos.face,pixels,pos.id);
            if (!g) return false;
            if (!g->w || !g->h) continue;
            float gx=x+pos.x*advance_scale+g->left*scale,gy=base+(pos.y-g->top)*scale;
            float xl=item.editable() ? std::max(left,gx) : gx;
            float xr=item.editable() ? std::min(right,gx+g->w*scale) : gx+g->w*scale;
            if (xr<=xl) continue;
            float extent=float(atlas.pages[g->page].size);
            list.add({.bounds={xl,gy,xr,gy+g->h*scale},
                      .uv={(g->x+(xl-gx)/scale)/extent,g->y/extent,(g->x+(xr-gx)/scale)/extent,(g->y+g->h)/extent},
                      .fill=color(ink>=0 ? ink : item.ink>=0 ? item.ink : 0),.page=uint32(g->page),.textured=atlasGlyph});
        }
        if (editing) {
            float cx=std::clamp(x+caret,left,std::max(left,right-1));
            box(list,cx,base-item.size,1,item.size*1.18f,0x344734);
            SDL_Rect area{int(cx),int(base-item.size),1,std::max(1,int(item.size*1.18f))};
            SDL_SetTextInputArea(window,&area,0);
        }
        return true;
    }
#endif
    bool line(const goo_scene::Item& item, const std::string& text, float x, float base, float width, bool editing, float left_inset = 0, float right_inset = 0, bool plain = false, int ink_override = -1, FT_Face face_override = nullptr)
    {
        FT_Face face = face_override ? face_override : fonts.face(item.font);
        if (!face) return false;
#ifdef GOO_BIDI
        if (item.should_shape(text.data(),text.size()))
            return bidi_line(item,text,face,x,base,width,editing,left_inset,right_inset,plain,ink_override);
#endif
        // Reuse large material masks while scrubbing the type size. Advances still scale continuously.
        const float target = item.size * density;
        const float mask = item.surface_ink ? float(foil_input::mask(target)) : target;
        const int pixels = int(fminf(448.f, fmaxf(1.f, roundf(mask))));
        const float scale = item.size / float(pixels);
        const goo_scene::View::Selection selection=scene.paint_selection();
        goo_text::Run& glyphs = fonts.run;
        glyphs.begin(int(text.size()));
        for (size_t at = 0; at < text.size();)
        {
            size_t end = goo_scene::next(text, at);
            const auto cp = item.masked && !plain ? 0x2022u : codepoint(text, at, end);
            const Glyph* g = fonts.get(atlas, frame, face, pixels, cp, atlas.paths.text && !item.shimmer_ms);
            if (!g)
                return false;
            glyphs.add(int(at), g, scale, end == text.size() ? 0 : item.spacing);
            at = end;
        }
        float ratio = glyphs.fit(width);
        x = glyphs.origin(x, ratio, item.x, item.w, item.text_end, item.input_alignment.empty() ? 0 : item.input_alignment == "center" ? 1 : 2);
        float left = item.x + left_inset, right = item.x + item.w - right_inset;
        if (item.editable() && !plain)
        {
            left += std::min(3.f, item.w / 2);
            right -= std::min(3.f, item.w / 2);
            if (editing)
            {
                const float cursor = glyphs.cursor(x,ratio,selection.caret);
                scene.scroll_x = std::max(0.f, std::min(scene.scroll_x, cursor - left));
                scene.scroll_x = std::max(scene.scroll_x, cursor - right + 2);
                scene.selection_fits = item.spacing >= 0 && scene.scroll_x == 0 && x >= left && x + glyphs.measured * ratio <= right - 2;
                x -= scene.scroll_x;
            }
        }
        auto clipped_rect = [&](float x0, float y, float x1, float h, uint32 rgb) {
            x0 = std::max(x0, left);
            x1 = std::min(x1, right);
            if (x1 > x0)
                box(list, x0, y, x1 - x0, h, rgb);
        };
        if (item.editable() && !plain)
        {
            auto& stops = scene.input_stops[item.id];
            float cursor = x;
            for (const auto& placed : glyphs)
            {
                stops.emplace_back(placed.byte, cursor);
                float end = cursor + placed.advance * ratio;
                if (editing && placed.byte >= SDL_min(selection.caret,selection.anchor) && placed.byte < SDL_max(selection.caret,selection.anchor))
                    clipped_rect(cursor, base - item.size, end, item.size * 1.18f, item.surface_ink ? 0x263ea5 : 0xc5d9ec);
                cursor = end;
            }
            stops.emplace_back(text.size(), cursor);
            if (editing && !scene.selection_fits && item.spacing >= 0)
                for (const auto& stop : stops)
                    if (stop.second >= left && stop.second <= right - 2)
                    {
                        if (scene.stable_selection_right < scene.stable_selection_left)
                            scene.stable_selection_left = stop.second;
                        scene.stable_selection_right = stop.second;
                    }
        }
        bool shimmer = item.shimmer_ms != 0;
        float4 highlight{};
        if (shimmer) {
            const Uint64 period = Uint64(item.shimmer_ms)*SDL_NS_PER_MS;
            if (item.shimmer_once && !item.shimmer_start_ns) item.shimmer_start_ns=sample_ns;
            const Uint64 epoch = item.shimmer_once ? item.shimmer_start_ns : scene.motion_epoch_ns;
            const Uint64 elapsed = sample_ns >= epoch ? sample_ns-epoch : 0;
            shimmer = !item.shimmer_once || elapsed < period;
            if (shimmer) {
                local_animation = true;
                float t = float(elapsed%period)/float(period);
                if (item.shimmer_reverse) t=1-t;
                const float padding=item.shimmer_half_width+.05f*item.w;
                highlight=color(uint32(item.shimmer_ink));
                highlight.w=item.x-padding+t*(item.w+2*padding);
            }
        }
        const bool clip_to_box = item.editable() || item.boolean_input() || item.kind == "radio";
        const float unbounded = 1.0e9f;
        for (const auto& placed : glyphs)
        {
            const auto& g = *placed.glyph;
            if (g.outline) {
                const OutlineGlyph& path = fonts.outlines.entries[g.outline-1];
                path_quad(path.first, path.bounds, x, base, item.size,
                          uint32(ink_override >= 0 ? ink_override : item.ink >= 0 ? item.ink : 0),
                          clip_to_box ? left : -unbounded, clip_to_box ? right : unbounded,
                          clip_to_box ? item.y : -unbounded, clip_to_box ? item.y + item.h : unbounded);
            }
            else if (g.w && g.h)
            {
                const float gx = x + float(g.left) * scale, gy = base - float(g.top) * scale;
                const float xl = std::max(gx, clip_to_box ? left : -unbounded), xr = std::min(gx + g.w * scale, clip_to_box ? right : unbounded);
                const float yt = std::max(gy, clip_to_box ? item.y : -unbounded),
                            yb = std::min(gy + g.h * scale, clip_to_box ? item.y + item.h : unbounded);
                const float extent = float(atlas.pages[g.page].size);
                if (xr > xl && yb > yt)
                    list.add(
                        { .bounds = { xl, yt, xr, yb },
                          .uv = { (g.x + (xl - gx) / scale) / extent,
                                  (g.y + (yt - gy) / scale) / extent,
                                  (g.x + (xr - gx) / scale) / extent,
                                  (g.y + (yb - gy) / scale) / extent },
                          .fill = color(uint32(ink_override >= 0 ? ink_override : item.ink < 0 ? 0 : item.ink)),
                          .stroke = highlight,
                          .radius = shimmer ? item.shimmer_half_width : 0,
                          .page = uint32(g.page),
                          .textured = shimmer ? atlasShimmerGlyph : atlasGlyph }
                    );
            }
            x += placed.advance * ratio;
        }
        if (editing)
        {
            float cursor = x;
            for (const auto& [offset, position] : scene.input_stops[item.id])
                if (offset == selection.caret)
                {
                    cursor = position;
                    break;
                }
            clipped_rect(cursor, base - item.size, cursor + 1, item.size * 1.18f, item.surface_ink ? 0xe8ecff : 0x344734);
            SDL_Rect rect{ int(cursor), int(base - item.size), 1, std::max(1, int(std::ceil(item.size * 1.18f))) };
            SDL_SetTextInputArea(window, &rect, 0);
        }
        return true;
    }

    bool document(const goo_scene::Item& item, bool focus)
    {
        goo_scene::DocumentLayout& doc = scene.documents.mount(item.id.c_str());
        const bool base_area = item.kind == "textarea" && item.style == "base";
        const float inset = base_area ? 9.f : 8.f;
        const float left = item.kind == "editor" ? 56.f : inset;
        const float width = SDL_max(1.f, item.w-left-inset);
        doc.x = item.x+(item.gutter_right ? inset : left);
        doc.y = item.y+(item.kind=="editor" ? 10.f : base_area ? 11.f : 6.f);
        doc.pitch = SDL_max(1.f, item.size*(item.kind=="editor" || base_area ? 1.6f : 1.35f));
        doc.visible = SDL_max(1, int((item.h-(base_area ? 18.f : 12.f))/doc.pitch));
        std::string composing;
        const std::string* source=&item.value;
        const goo_scene::View::Selection selection=scene.paint_selection();
        int caret = int(selection.caret), anchor = int(selection.anchor);
        if (focus && !scene.preedit.empty()) {
            int start=int(SDL_min(scene.caret,scene.anchor));
            composing=item.value;
            composing.replace(start,SDL_max(scene.caret,scene.anchor)-start,scene.preedit);
            source=&composing;
        }
        const int n=int(source->size());
        bool changed = doc.shaped!=item.shaped_text || doc.rtl!=item.rtl || doc.fold_version!=item.fold_version ||
                       doc.no_wrap!=item.document_no_wrap || doc.width!=width || doc.size!=item.size || doc.density!=density || doc.spacing!=item.spacing ||
                       SDL_strcmp(doc.font,item.font.c_str()) || doc.length!=n || !doc.text || SDL_memcmp(doc.text,source->data(),n);
        if (changed) {
            if (doc.capacity < n+2) doc.text=(char*)SDL_realloc(doc.text,n+2);
            doc.begin(n,width,item.document_no_wrap);
            doc.size=item.size; doc.density=density; doc.spacing=item.spacing;
            SDL_strlcpy(doc.font,item.font.c_str(),sizeof(doc.font));
            SDL_memcpy(doc.text,source->c_str(),n+1);
            const int pixels=SDL_max(1,int(SDL_roundf(item.size*density)));
            FT_Face face=fonts.face(item.font);
            if (!face || FT_Set_Pixel_Sizes(face,0,pixels)) return false;
            // Measure each scalar once per reflow. Only visible glyphs enter the GPU atlas.
            float ascii[128]{};
            bool measured[128]{};
            doc.fold_version=item.fold_version;
            doc.shaped=item.shaped_text;
            doc.rtl=item.rtl;
            int hidden_until=-1;
            size_t fold=0;
#ifdef GOO_BIDI
            int paragraph=0;
#endif
            for (int at=0; at<n;) {
#ifdef GOO_BIDI
                if (at==paragraph && !item.styled_editor) {
                    int stop=at;
                    while (stop<n && doc.text[stop]!='\n') ++stop;
                    paragraph=stop+1;
                    if (doc.line>hidden_until && stop>at && item.should_shape(doc.text+at,stop-at)) {
                        const ShapedLine& run=shaped_lines.get(fonts,face,doc.text+at,stop-at,pixels,item.rtl,item.sensitive);
                        doc.advances=(float*)SDL_realloc(doc.advances,sizeof(float)*(stop-at));
                        for (int k=0;k<stop-at;++k) doc.advances[k]=-1;
                        for (const ShapedLine::Segment& seg:run.segments) doc.advances[seg.first]=(seg.right-seg.left)*item.size/pixels;
                        const int start=at;
                        while (at<stop) {
                            int next=at+1;
                            while (next<stop && doc.advances[next-start]<0) ++next;
                            doc.push(at,next,(unsigned char)doc.text[at],fmaxf(0,doc.advances[at-start]),true,true,false);
                            at=next;
                        }
                        continue;
                    }
                }
#endif
                int end=int(goo_scene::next(*source,at));
                uint32 cp=codepoint(*source,at,end);
                float advance=0;
                if (cp!='\n') {
                    if (cp<128 && measured[cp]) advance=ascii[cp];
                    else {
                        FT_Face glyph_face=face;
                        FT_UInt index=fonts.resolve_glyph(glyph_face,cp=='\t' ? ' ' : cp);
                        if ((glyph_face!=face && FT_Set_Pixel_Sizes(glyph_face,0,pixels)) ||
                            FT_Load_Glyph(glyph_face,index,FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP)) return false;
                        advance=glyph_face->glyph->linearHoriAdvance/65536.f*item.size/pixels+item.spacing;
                        if (cp=='\t') advance*=4;
                        if (cp<128) {ascii[cp]=advance; measured[cp]=true;}
                    }
                }
                const bool shown=doc.line>hidden_until;
                if (cp=='\n') {
                    while (fold<item.folds.size() && item.folds[fold].first<=doc.line) {
                        if (item.folds[fold].closed) hidden_until=SDL_max(hidden_until,item.folds[fold].last);
                        ++fold;
                    }
                }
                doc.push(at,end,cp,advance,shown,doc.line+1>hidden_until,true);
                at=end;
            }
        }
        int caret_row=doc.row_for(caret,focus && scene.caret_upstream);
        if (doc.no_wrap && focus && (doc.last_caret!=caret || changed)) {
            float current=doc.column(caret_row,caret);
            doc.horizontal_scroll=SDL_clamp(doc.horizontal_scroll,current-width+1,current);
        }
        doc.horizontal_scroll=SDL_clamp(doc.horizontal_scroll,0.f,doc.max_horizontal);
        doc.x-=doc.horizontal_scroll;
        if (!n && !item.placeholder.empty() && item.style=="component-input")
            if (!line(item,item.placeholder,doc.x,doc.y+item.size,-1,false,0,0,true,0x737373)) return false;
        if (focus && (doc.last_caret!=caret || changed)) {
            doc.reveal(caret_row);
            if (!item.scroll_group.empty())
                for (const auto& other:scene.items) if (other.id!=item.id && item.scroll_group==other.scroll_group)
                    if (auto* peer=scene.documents.find(other.id.c_str())) { peer->first=doc.first; peer->scroll(0); }
        }
        const bool active_caret = focus && item.document_caret && (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS);
        if (base_area && active_caret && (!scene.caret_wake_ms || doc.last_caret!=caret || changed)) {
            scene.caret_visible = true;
            scene.caret_wake_ms = SDL_GetTicks() + (doc.last_caret < 0 ? 500 : 300);
        }
        doc.last_caret=focus ? caret : -1;
        doc.scroll(0);
        if (focus) scene.selection_fits = doc.count <= doc.visible;
        for (int row=doc.first; row<SDL_min(doc.count,doc.first+doc.visible); ++row) {
            int start=doc.rows[row], end=doc.end(row),logical=doc.logical[row];
            float top=doc.y+(row-doc.first)*doc.pitch, base=top+item.size;
            const auto style=item.code_rows.find(logical);
            if (style!=item.code_rows.end() && style->second.fill>=0)
                box(list,item.x+2,top,item.w-4,doc.pitch,style->second.fill);
            const bool first_row=!row || doc.logical[row-1]!=logical;
            if (item.kind=="editor" && !item.styled_editor && first_row) {
                if (!line(item,std::to_string(logical+1),item.x+25,base,-1,false,0,0,true,0x737373)) return false;
            }
            bool directional=false;
#ifdef GOO_BIDI
            if (!item.styled_editor && end>start && item.should_shape(doc.text+start,end-start)) {
                directional=true;
                const int pixels=SDL_max(1,int(SDL_roundf(item.size*density)));
                FT_Face face=fonts.face(item.font);
                const ShapedLine& run=shaped_lines.get(fonts,face,doc.text+start,end-start,pixels,item.rtl,item.sensitive);
                const float scale=item.size/pixels;
                if (!doc.visual(row))
                    for (size_t j=0;j<run.stops.size();++j)
                        doc.record(row,start+int(run.stops[j].first),run.stops[j].second*scale);
                if (focus && anchor!=caret) {
                    for (const ShapedLine::Segment& seg:run.segments)
                        if (start+int(seg.first)>=SDL_min(anchor,caret) && start+int(seg.last)<=SDL_max(anchor,caret))
                            box(list,doc.x+seg.left*scale,top,(seg.right-seg.left)*scale,doc.pitch,0xc5d9ec);
                }
                if (!bidi_line(item,*source,face,doc.x,base,-1,false,0,0,true,-1,&run)) return false;
            }
#endif
            if (!directional && focus && anchor!=caret) {
                int lo=SDL_max(start,SDL_min(caret,anchor));
                int hi=SDL_min(end,SDL_max(caret,anchor));
                if (hi>lo) box(list,doc.x+doc.pos_x(row,lo),top,doc.pos_x(row,hi)-doc.pos_x(row,lo),doc.pitch,0xc5d9ec);
            }
            for (const auto& span:item.annotations) {
                int lo=SDL_max(start,span.begin), hi=SDL_min(end,span.end);
                if (hi<=lo) continue;
                float xx=doc.x+doc.pos_x(row,lo), w=doc.pos_x(row,hi)-doc.pos_x(row,lo);
                if (span.token) box(list,xx,top,w,doc.pitch,0xe2e8f0,3.f);
                else for (float dx=0; dx<w; dx+=4) box(list,xx+dx,base+2.f,SDL_min(2.f,w-dx),1.4f,0xcc3333);
            }
            int visible_start=start,visible_end=end;
            if (doc.no_wrap && !directional) {
                visible_start=int(goo_scene::previous(*source,doc.nearest(row,doc.horizontal_scroll)));
                visible_start=SDL_max(visible_start,start);
                visible_end=SDL_min(end,int(goo_scene::next(*source,doc.nearest(row,doc.horizontal_scroll+width))));
            }
            if (item.styled_editor) {
                auto span=std::lower_bound(item.code_spans.begin(),item.code_spans.end(),visible_start,
                    [](const goo_scene::Item::CodeSpan& s,int at){return s.end<=at;});
                for (int at=visible_start;at<visible_end;) {
                    while (span!=item.code_spans.end() && span->end<=at) ++span;
                    const bool styled=span!=item.code_spans.end() && at>=span->begin;
                    const int stop=span==item.code_spans.end() ? visible_end : SDL_min(visible_end,styled ? span->end : span->begin);
                    float x=doc.x+doc.pos_x(row,at), w=doc.pos_x(row,stop)-doc.pos_x(row,at);
                    if (styled && (span->fill>=0 || span->frame>=0))
                        box(list,x,top,w,doc.pitch,span->fill>=0 ? span->fill : 0xffffff,1,span->frame>=0 ? 1 : 0,span->frame>=0 ? span->frame : 0);
                    if (styled && span->underline) box(list,x,base+2,w,1.5f,0xf59e0b);
                    FT_Face styled_face=styled && !span->face.empty() ? fonts.face(item.font+"-"+span->face) : nullptr;
                    if (!line(item,source->substr(at,stop-at),x,base,-1,false,0,0,true,styled ? span->ink : -1,styled_face)) return false;
                    at=stop;
                }
                const float gutter=item.gutter_right ? item.x+item.w-55 : item.x+1;
                box(list,gutter,top,54,doc.pitch,style!=item.code_rows.end() && style->second.fill>=0 ? style->second.fill : 0xffffff);
                if (first_row) {
                    std::string number=std::to_string(item.document_row+logical+1);
                    float number_x=gutter+(item.gutter_icons_first || item.document_count ? 52.f : 33.f)-number.size()*item.size*.6f;
                    if (!line(item,number,number_x,base,-1,false,0,0,true,0x737373)) return false;
                    if (style!=item.code_rows.end() && !style->second.mark.empty())
                        if (!line(item,style->second.mark,gutter+(item.gutter_icons_first ? 16.f : 37.f),base,-1,false,0,0,true,style->second.ink)) return false;
                    auto f=std::lower_bound(item.folds.begin(),item.folds.end(),logical,[](const goo_scene::Item::Fold& f,int r){return f.first<r;});
                    if (f!=item.folds.end() && f->first==logical && (f->closed || focus))
                        if (!line(item,f->closed ? "›" : "⌄",gutter+3,base,-1,false,0,0,true,0x737373)) return false;
                }
            }
            // The optional editor keyword list is supplied by the language specimen.
            // The viewport shares advances between the plain text, colored runs and caret.
            for (int at=visible_start; !directional && !item.styled_editor && at<visible_end;) {
                int stop=at+1, ink=-1;
                unsigned char c=(unsigned char)doc.text[at];
                if (c=='\t') { ++at; continue; }
                if (item.kind=="editor" && c==' ') {
                    if (!line(item,"·",doc.x+doc.pos_x(row,at),base,-1,false,0,0,true,0xaaaaaa)) return false;
                    ++at; continue;
                }
                if (item.kind!="editor") {
                    while (stop<visible_end && doc.text[stop]!='\t') ++stop;
                } else if (SDL_isalpha(c) || c=='_') {
                    while (stop<end && (SDL_isalnum((unsigned char)doc.text[stop]) || doc.text[stop]=='_')) ++stop;
                    if (item.keywords.find(" "+source->substr(at,stop-at)+" ")!=std::string::npos) ink=0x0433ff;
                    else if (stop<end && doc.text[stop]=='(') ink=0x0000a2;
                } else if (SDL_isdigit(c)) {
                    while (stop<end && SDL_isdigit((unsigned char)doc.text[stop])) ++stop;
                    ink=0x0433ff;
                } else if (c=='"' || (c=='/' && stop<end && doc.text[stop]=='/')) {
                    if (c=='/') { stop=end; ink=0x007fff; }
                    else {
                        while (stop<end) {
                            char ch=doc.text[stop++];
                            if (ch=='\\' && stop<end) ++stop;
                            else if (ch=='"') break;
                        }
                        ink=0x036a07;
                    }
                } else {
                    stop=int(goo_scene::next(*source,at));
                }
                if (!line(item,source->substr(at,stop-at),doc.x+doc.pos_x(row,at),base,-1,false,0,0,true,ink)) return false;
                at=stop;
            }
            if (focus && item.document_caret && row==caret_row) {
                float x=doc.x+doc.column(row,caret);
                if (!base_area)
                    box(list,x,top,1,doc.pitch,0x171717);
                else if (active_caret && scene.caret_visible)
                    box(list,x,top-1.f,1,SDL_roundf(doc.pitch-2.f),0x171717);
                SDL_Rect area{int(x),int(top),1,int(doc.pitch)};
                SDL_SetTextInputArea(window,&area,0);
            }
        }
        return true;
    }

    // Text selection splices replace highlights while retaining most prepared lines.
    // The decoded item owns position and font. Recycled atlas pages invalidate cached UVs.
    bool prepared_line(const goo_scene::Item& item, const goo_scene::Line& l, bool retain)
    {
        if (retain && l.paint && l.paint->density == density && l.paint->atlas_generation == fonts.atlas_generation)
        {
            const auto& glyphs = l.paint->glyphs;
            list.items.insert(list.items.end(), glyphs.begin(), glyphs.end());
            return true;
        }
        const auto start = list.items.size();
        if (!line(item, l.text, l.x, l.baseline, l.width, false)) return false;
        if (retain && list.items.size() <= ResidentQuads::limit)
        {
            auto result = std::make_shared<goo_scene::LinePaint>();
            result->density = density;
            result->atlas_generation = fonts.atlas_generation;
            result->glyphs.assign(list.items.begin() + start, list.items.end());
            l.paint = std::move(result);
        }
        return true;
    }

    static Quad shader_quad(const goo_display::Tile& tile)
    {
        static_assert(sizeof(Quad) == sizeof(goo_display::Tile));
        Quad quad;
        SDL_memcpy(&quad, &tile, sizeof(quad));
        return quad;
    }

    bool paint()
    {
        viewport = {};
        scene.input_stops.clear();
        scene.selection_fits = false;
        scene.stable_selection_left = 1;
        scene.stable_selection_right = 0;
        const auto* field = scene.focused();
        const bool selecting_text = field && field->text_selection && field->id == scene.pressed;
        if (!field || field->kind != "textarea" || field->style != "base" ||
            !(SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS))
            scene.caret_wake_ms = 0;
        using Op = goo_display::Op;
        for (int index = 0; index < scene.display.count; ++index)
        {
            const goo_display::Command& cmd = scene.display.commands[index];
            const goo_scene::Item& i = scene.items[cmd.source];
            // Paint only the transient range. The host's prepared list is the
            // unchanged base for subsequent splices and for authoritative release.
            if (scene.preview && scene.preview->bounds.w > 0 && &i == &scene.items[scene.preview->before])
            {
                const auto& local = *scene.preview;
                const auto clip = scissor(local.clip);
                if (clip.width && clip.height)
                {
                    const auto& b = local.bounds;
                    runs.push_back({clip,list.items.size(),1});
                    box(list,b.x,b.y,b.w,b.h,local.fill,0,0,local.fill);
                }
            }
            const goo_display::Box& clip = cmd.clip;
            const goo_display::Box& visible = cmd.visible;
            const auto rect = scissor(i.kind == "wrapping-fields" || i.multiline() ? visible : clip);
            if (!rect.width || !rect.height) continue;
            const bool moving = scene.in_drawing(i);
            bool sampled = false;
            if (cmd.op == Op::image && i.style == "model")
            {
                const goo_scene::MeshView* source = scene.mesh ? scene.mesh(scene.workspace, i.id.c_str()) : nullptr;
                const ModelGeometry* mesh = banks.resolve(atlas.device, i.value.c_str(), next_use, source);
                if (source && !mesh) return false;
                if (mesh && moving && !source && !viewport.model)
                {
                    viewport = {rect, 0, 0, &i, mesh, image_rotation(i)};
                    sampled = true;
                }
                else if (mesh)
                {
                    const Scissor bounds = scissor(visible);
                    if (bounds.width && bounds.height)
                        runs.push_back({bounds, 0, 0, &i, mesh, image_rotation(i)});
                    continue;
                }
            }
            const auto first = list.items.size();
            bool focus = !scene.focus.empty() && i.id == scene.focus;
            if (i.kind == "wrapping-fields" && !column.draw(i, window, fonts, atlas, frame, list)) return false;
            const bool paints_focus = i.focus_for.empty() ? focus : i.focus_for == scene.focus;
            goo_display::Tile tile = cmd.resolve(paints_focus && scene.keyboard_focus_ring, !scene.pressed.empty() && i.id == scene.pressed);
            const double elapsed = i.effect.period > 0 ? double(sample_ns - scene.motion_epoch_ns) / SDL_NS_PER_MS : 0;
            if (i.effect.period > 0) local_animation = true;
            if (i.effect.mode && !i.effect.ink()) i.effect.apply(tile, cmd.box, elapsed);
            if (tile.fill.a || tile.stroke.a || tile.kind == atlasGlass)
                list.add(shader_quad(tile));
            if (i.outline) {
                SceneOutline& o = *i.outline;
                const float4 unit = {0, 0, 1, 1};
                if (o.first == ~0u) {
                    if (!atlas.paths.bands.cpu || !atlas.paths.append(o.path, unit, o.first, true)) return false;
                    o.epoch_ns = sample_ns;
                }
                const float side = fminf(i.w, i.h);
                float em = side;
                if (o.samples) {
                    local_animation = true;
                    const Uint64 tick = (sample_ns - o.epoch_ns) * o.hz / SDL_NS_PER_SECOND;
                    em *= o.scales[tick % o.samples];
                }
                path_quad(o.first, unit, i.x + (side-em)*.5f, i.y + (i.h+em)*.5f, em, o.ink == ~0u ? uint32(i.ink) : o.ink);
            }
            if (cmd.op == Op::image)
            {
                const int page = sampled ? int(model_page) : image_page(atlas, frame, i.value);
                if (page >= 0)
                {
                    float4 rotation{};
                    const float turns = i.style == "model" ? 0.f : image_rotation(i);
                    if (turns != 0 || i.spin != goo_scene::Item::Spin::none)
                    {
                        const float a = 6.28318530718f * turns;
                        rotation = {std::cos(a), std::sin(a), 0, 1};
                    }
                    list.add({ .bounds = { i.x, i.y, i.x + i.w, i.y + i.h }, .uv = { 0, 0, 1, 1 },
                               .fill = i.style == "image-mask" ? color(uint32(i.ink)) : float4{},
                               .stroke = rotation, .radius = i.radius, .page = uint32(page), .textured = atlasImage });
                }
                else
                    for (const auto& l : i.lines)
                        if (!line(i, l.text, l.x, l.baseline, l.width, false)) return false;
            }
            else if (cmd.op == Op::check)
            {
                const float4 c = color(uint32(i.ink));
                list.add({.bounds = {i.x, i.y, i.x+i.w, i.y+i.h},
                          .fill = {c.x*i.fill_opacity, c.y*i.fill_opacity, c.z*i.fill_opacity, i.fill_opacity},
                          .textured = atlasComponentCheck});
            }
            else if (cmd.op == Op::choice || cmd.op == Op::range)
            {
                goo_display::Tile parts[3];
                const int layers = cmd.parts(parts, i.kind == "switch", i.kind == "radio", i.value == "true", i.value == "mixed",
                                             SDL_atoi(i.value.c_str()), i.value.empty(), i.maximum, i.style == "base" || i.style == "component-slider",
                                             i.rtl, i.style == "base", i.enabled && i.ink >= 0 ? i.ink : 0x828882);
                for (int j = 0; j < layers; ++j) list.add(shader_quad(parts[j]));
            }
            else if (cmd.op == Op::skip) {}
            else if (i.boolean_input() || i.kind == "radio")
            {
                const bool checked = i.value == "true", sw = i.kind == "switch";
                const uint32 ink = i.enabled && i.ink >= 0 ? uint32(i.ink) : 0x808880;
                const float h = std::min({18.f, i.h, i.w / (sw ? 2.f : 1.f)});
                const float w = h * (sw ? 2.f : 1.f), pad = std::min(4.f, (i.w - w) / 2);
                const float x = i.rtl ? i.x + i.w - pad - w : i.x + pad, y = i.y + (i.h - h) / 2;
                const bool radio = i.kind == "radio", mixed = i.value == "mixed";
                box(list, x, y, w, h, ((checked && !radio) || mixed) ? ink : 0xffffff, sw || radio ? h / 2 : 3.f, 1, ink);
                if (sw && h > 4)
                    box(list, x + ((checked != i.rtl) ? w - h : 0) + 2, y + 2, h - 4, h - 4,
                        checked ? 0xffffff : ink, (h - 4) / 2);
                else if (radio && checked)
                    box(list, x + w * .25f, y + h * .25f, w * .5f, h * .5f, ink, h * .25f);
                else if (mixed)
                    box(list, x + w * .22f, y + h * .44f, w * .56f, h * .12f, 0xffffff, 1.f);
                else if (checked && h > 0 && !sw)
                    list.add({.bounds = {x, y, x + w, y + h}, .fill = color(0xffffff), .textured = atlasCheckMark});
                if (i.w > w + 2*pad + 8 && !i.label.empty())
                {
                    const float label_left = i.rtl ? i.x + pad : x + w + 6;
                    const float right_inset = i.rtl ? w + pad + 6 : pad;
                    if (!line(i, i.label, label_left, i.y + (i.h + i.size * .72f) / 2, -1, false, label_left - i.x, right_inset))
                        return false;
                }
            }
            else if (i.multiline()) {
                if (!document(i,focus)) return false;
            }
            else if (i.otp_cells)
            {
                // A single native input owns the grouped cells and their prepared paint.
            }
            else if (cmd.op == Op::field)
            {
                float x = i.lines.empty() ? i.x + 8 : i.lines.front().x;
                float base = i.lines.empty() ? i.y + (i.h + i.size * .72f) / 2 : i.lines.front().baseline;
                std::string text = i.value;
                if (focus && !scene.preedit.empty())
                    text.replace(std::min(scene.caret, scene.anchor), std::max(scene.caret, scene.anchor) - std::min(scene.caret, scene.anchor), scene.preedit);
                if (text.empty() && i.style == "component-input") {
                    if (!line(i, i.placeholder, x, base, -1, false, 0, 0, true, 0x737373)) return false;
                } else if (text.empty() && !focus) {
                    text = i.placeholder;
                }
                if (!line(i, text, x, base, -1, focus))
                    return false;
            }
            else
                for (const auto& l : i.lines)
                    if (!prepared_line(i, l, selecting_text || i.outline))
                        return false;
            if (i.effect.ink()) {
                for (size_t j = first; j < list.items.size(); ++j) {
                    Quad& q = list.items[j];
                    if (q.textured != atlasGlyph && q.textured != atlasPath) continue;
                    goo_display::Tile glyph;
                    SDL_memcpy(&glyph, &q, sizeof(glyph));
                    i.effect.apply(glyph, cmd.box, elapsed);
                    q = shader_quad(glyph);
                }
            }
            if (!i.surface_map.empty()) {
                const int page = i.surface_map == "prism" ? 0 : image_page(atlas, frame, i.surface_map, true);
                if (page >= 0) {
                    float angle = i.light_angle * .01745329252f;
                    if (i.light_period_ms > 0) {
                        local_animation = true;
                        const Uint64 period = Uint64(fminf(600000.f,fmaxf(i.light_period_ms,1.f))*SDL_NS_PER_MS);
                        angle += 6.28318530718f*float((sample_ns-scene.motion_epoch_ns)%period)/float(period);
                    }
                    const float4 pose{i.x,i.y,i.surface_scale,angle};
                    const float index = canvas_format == Format::bgra8_unorm ? float(page) : -fmaxf(.5f,float(page));
                    const float4 info{i.w,i.h,index,i.surface_ink ? 0.f : i.id == scene.pressed ? -1.f : i.id == scene.hover ? 1.f : 0.f};
                    // Decorate coverage after layout. Selection rectangles, carets and ordinary labels are untouched.
                    for (size_t j = first; j < list.items.size(); ++j) {
                        Quad& q = list.items[j];
                        if (i.surface_ink && q.textured == atlasPath) {
                            q.textured = atlasSurfacePath;
                            q.fill = pose;
                            q.radius = i.w;
                            q.border = i.h;
                            q.page |= uint32(page) << 20 | (index < 0 ? 0x80000000u : 0u);
                        } else if (i.surface_ink && q.textured == atlasGlyph) {
                            q.textured = atlasSurfaceGlyph;
                            q.fill = pose;
                            q.stroke = info;
                        } else if (!i.surface_ink && j == first && tile.fill.a && !q.textured) {
                            q.textured = atlasSurfaceBox;
                            q.fill = pose;
                            q.uv = info;
                        }
                    }
                }
            }
            if (list.items.size() > ResidentQuads::limit)
                return false;
            const auto count = list.items.size() - first;
            if (!count) continue;
            if (tile.kind == atlasGlass)
                runs.push_back({.clip = rect, .first = first, .count = count, .snapshot = true});
            else if (!runs.empty() && !runs.back().model && runs.back().moving == moving &&
                runs.back().clip.x == rect.x && runs.back().clip.y == rect.y &&
                runs.back().clip.width == rect.width && runs.back().clip.height == rect.height)
                runs.back().count += count;
            else
                runs.push_back({.clip=rect, .first=first, .count=count, .moving=moving});
        }
        scene.documents.sweep();
        return true;
    }
};

// This opt-in surface cursor keeps its hotspot and the selected range in one presented buffer.
struct SelectionCursor
{
    bool enabled, active = false;
    float x = 0, y = 0;

    ~SelectionCursor() { if (active) SDL_ShowCursor(); }

    bool stop()
    {
        if (!active) return false;
        SDL_ShowCursor();
        active = false;
        return true;
    }

    bool update(const SDL_Event& e, SDL_Window* window, goo_scene::View& view)
    {
        if (!enabled) return false;
        switch (e.type)
        {
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (e.button.button != SDL_BUTTON_LEFT || e.button.which == SDL_TOUCH_MOUSEID ||
                e.button.which == SDL_PEN_MOUSEID || SDL_GetMouseFocus() != window ||
                !SDL_CursorVisible()) return false;
            if (const goo_scene::Item* item = view.focused(); item && item->id == view.pressed &&
                (item->editable() || (item->text_selection && item->interaction == "drag")))
            {
                x = e.button.x;
                y = e.button.y;
                active = SDL_HideCursor();
                return active;
            }
            return false;
        case SDL_EVENT_MOUSE_MOTION:
            if (!active) return false;
            if (!(e.motion.state & SDL_BUTTON_LMASK) || e.motion.x < 0 || e.motion.y < 0 ||
                e.motion.x >= view.width || e.motion.y >= view.height) return stop();
            if (x == e.motion.x && y == e.motion.y) return false;
            x = e.motion.x;
            y = e.motion.y;
            return true;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            return e.button.button == SDL_BUTTON_LEFT && stop();
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        case SDL_EVENT_WINDOW_FOCUS_LOST:
        case SDL_EVENT_WINDOW_HIDDEN:
        case SDL_EVENT_WINDOW_MINIMIZED:
            return stop();
        default:
            return false;
        }
    }

    void paint(ScenePainter& painter) const
    {
        if (!active) return;
        const size_t first = painter.list.items.size();
        // Snap the outline to device pixels; keep its logical size under display scaling.
        const float scale = painter.density;
        const float cx = roundf(x*scale)/scale, cy = roundf(y*scale)/scale;
        const float stem_x = roundf((x-.5f)*scale)/scale;
        box(painter.list,stem_x-1.f,cy-8.f,3.f,16.f,0xffffff);
        box(painter.list,cx-4.f,cy-8.f,8.f,3.f,0xffffff);
        box(painter.list,cx-4.f,cy+5.f,8.f,3.f,0xffffff);
        box(painter.list,stem_x,cy-7.f,1.f,14.f,0x171717);
        box(painter.list,cx-3.f,cy-7.f,6.f,1.f,0x171717);
        box(painter.list,cx-3.f,cy+6.f,6.f,1.f,0x171717);
        painter.runs.push_back({ {0,0,painter.pixel_width,painter.pixel_height}, first, 6 });
    }
};

// Fast mice may supply several replaceable selection endpoints per refresh. Sample
// once near the compositor's next latch. Slow motion and gesture boundaries stay immediate.
struct SelectionCadence
{
    Uint64 period = 0, last_motion = 0, last_sample = 0, last_callback = 0, work = 0;
    void* surface = nullptr;
#ifdef GOO_WAYLAND_FRAME_CALLBACK
    wl_callback* callback = nullptr;
    ~SelectionCadence() { if (callback) wl_callback_destroy(callback); }
    static void ready(void* data, wl_callback* cb, Uint32)
    {
        auto& cadence = *static_cast<SelectionCadence*>(data);
        wl_callback_destroy(cb);
        cadence.callback = nullptr;
        cadence.last_callback = SDL_GetTicksNS();
    }
    void configure(SDL_Window* window, void* wl_surface)
    {
        surface = wl_surface;
        const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
        period = surface && mode && mode->refresh_rate > 0 ? Uint64(1e9 / mode->refresh_rate) : 0;
        last_motion = last_sample = last_callback = 0;
    }
    void submitting(Uint64 sample)
    {
        const Uint64 elapsed = SDL_GetTicksNS() - sample;
        work = std::max(elapsed, work - work / 8);
        if (!callback)
        {
            static constexpr wl_callback_listener listener{ ready };
            callback = wl_surface_frame(static_cast<struct wl_surface*>(surface));
            if (callback) wl_callback_add_listener(callback, &listener, this);
        }
        last_sample = sample;
    }
#else
    void configure(SDL_Window*, void*) {}
    void submitting(Uint64) {}
#endif
    Uint64 deadline(Uint64 timestamp) const
    {
        if (!period || !last_sample || timestamp <= last_motion || timestamp - last_motion >= period * 2 / 3)
            return 0;
        if (!last_callback || SDL_GetTicksNS() - last_callback > period * 3)
            return last_sample + period;
        // The callback timestamp is observed on SDL dispatch, after the output latch.
        // Reserve time for the compositor to import and latch the submitted buffer.
        const Uint64 lead = std::min(period * 2 / 3, work + SDL_NS_PER_MS + SDL_NS_PER_MS / 2);
        Uint64 next = last_callback + period - lead;
        while (next < last_sample + period / 2) next += period;
        return next;
    }
};

// Each slot owns the texture(s) sampled by that submission. Reuse and
// replacement occur only after the existing frame timeline wait.
struct Backdrop
{
    TextureHeap heap{};
    Texture* texture = nullptr;
    RenderView* view = nullptr;
    uint32x2 extent{};

    void release()
    {
        if (view) destroy_render_view(view);
        if (texture) destroy_texture(texture);
        if (heap.owner) destroy_texture_heap(heap);
        heap = {};
        view = nullptr;
        texture = nullptr;
    }
    ~Backdrop() { release(); }

    bool prepare(Atlas& atlas, CommandBuffer* cmd, uint32x2 size, uint32 index)
    {
        if (view && size.x == extent.x && size.y == extent.y) return true;
        release();
        extent = size;
        const TextureDesc desc{.extent = {size.x,size.y,1}, .format = canvas_format, .usage = TextureUsage::color_attachment | TextureUsage::sampled};
        heap = create_texture_heap(atlas.device, get_texture_size_align(atlas.device, desc).size);
        if (!heap.owner || !(texture = create_texture(atlas.device, desc, heap, 0))) return false;
        initialize_texture(cmd, texture);
        view = create_render_view(texture);
        if (!view) return false;
        write_texture_descriptor(atlas.descriptors, index, texture, TextureDescriptorType::sampled);
        return true;
    }
};

struct SceneWindow
{
    Device* device;
    SDL_Window* win;
    LinuxWindow& native;
    Swapchain* chain;
    WindowFrames frames;
    SceneModels models;
    Backdrop backdrops[scene_slots][2]{};
    Backdrop surface;
    struct Projection
    {
        char asset[65]{};
        float turns, pitch, scale, film;
        int ink;
    } projection{};
    // A replay only borrows a display. Advance the placement ring and
    // shape retirement clock together on a new recording. Four successors
    // require at least four submissions after the last replay.
    uint64 recordings = 0;
    struct Drawing
    {
        Span<ScenePainter::Run> runs;
        size_t capacity;
        uint64 epoch, generation, revision;
        size_t quads;
        uint32x2 extent;
        int origin;
        ~Drawing() { free(runs.data); }
        void capture(Span<const ScenePainter::Run> source)
        {
            if (source.size > capacity)
            {
                capacity = source.size;
                free(runs.data);
                runs.data = static_cast<ScenePainter::Run*>(malloc(capacity * sizeof(ScenePainter::Run)));
            }
            runs.size = source.size;
            memcpy(runs.data, source.data, runs.size * sizeof(ScenePainter::Run));
        }
    } drawing{};
    goo_scene::View view;
    petafab_perf::Session profile;
    petafab_perf::Report* perf = nullptr;
    SelectionCursor cursor{};
    SelectionCadence cadence;
    void* mailbox_surface = nullptr;
    const char* edit_trace_path = nullptr;
    FILE* page_output = nullptr;
    using TracePresent = void (*)(void*, void*, uint64);
    TracePresent trace_present = nullptr;
    const bool trace_all_frames = getenv("PETAFAB_PRESENT_ALL") != nullptr;
    const bool trace_paths = getenv("PETAFAB_PATH_TRACE") != nullptr;
    const bool trace_geometry = getenv("PETAFAB_GEOMETRY_TRACE") != nullptr;
    const char* trace_pane = getenv("PETAFAB_TRACE_PANE");
    petafab_perf::PageTrace sample{};
    uint64 page_sequence = 0, submitted = 0;
    SceneFonts fonts;
    ShapedLines shaped_lines;
    bool sent_component_fonts = false;
    goo_scene::MotionPreference motion_pref;
    Uint64 next_motion_ns = 0, next_tick = 0, selection_sample = 0;
    EmbeddedColumn column;
    bool dirty = true, closed = false;

    bool open(FT_Face face, const char* route, void* application)
    {
        if (!chain || !frames.open(face, true)) return false;
        const char* report = getenv("PETAFAB_PERF_REPORT");
        char sibling[4096];
        if (route && report)
        {
            if (SDL_snprintf(sibling, sizeof(sibling), "%s.second", report) >= int(sizeof(sibling))) return false;
            report = sibling;
        }
        if (!profile.open(report)) return false;
        view.perf = perf = profile.report;
        view.sdl_window = win;
        const char* mode = SDL_getenv("PETAFAB_SELECTION_CURSOR");
        cursor.enabled = mode && !strcmp(mode, "surface");
        const char* present = SDL_getenv("PETAFAB_PRESENT_MODE");
        if (present && !strcmp(present, "mailbox")) mailbox_surface = native.wayland_surface;
        cadence.configure(win, mailbox_surface);
        edit_trace_path = route ? nullptr : getenv("PETAFAB_EDIT_TRACE");
        const char* trace_path = route ? nullptr : edit_trace_path ? edit_trace_path : getenv("PETAFAB_PAGE_TRACE");
        if (trace_path && !(page_output = fopen(trace_path, "w"))) return false;
        if (page_output || trace_all_frames)
        {
            const char* path = getenv("PETAFAB_PRESENT_LIBRARY");
            if (path)
            {
                // Wayland may dispatch the final feedback listener during SDL teardown.
                void* hook = dlopen(path, RTLD_NOW | RTLD_LOCAL | RTLD_NODELETE);
                if (hook) trace_present = reinterpret_cast<TracePresent>(dlsym(hook, "petafab_trace_present"));
                if (hook) dlclose(hook);
                if (!trace_present)
                {
                    fprintf(stderr, "Could not load Wayland presentation diagnostic: %s\n", dlerror());
                    return false;
                }
            }
        }
        if (trace_present && native.wayland_surface) trace_present(native.display, native.wayland_surface, 0);
        if (!view.open_source(route, application) || !view.resize(win) || FT_Init_FreeType(&fonts.library))
        {
            fprintf(stderr, "Failed to open prepared scene or initial frame.\n");
            return false;
        }
        return true;
    }

    ~SceneWindow()
    {
        if (page_output) fclose(page_output);
        if (perf) perf->clean_exit = closed;
    }

    Uint64 deadline(Uint64 now)
    {
        if (!view.ticking) next_tick = 0;
        else if (!next_tick) next_tick = now + 8 * SDL_NS_PER_MS;
        if (next_motion_ns && (SDL_GetWindowFlags(win) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN))) next_motion_ns = 0;
        Uint64 due = dirty ? now : ~Uint64{0};
        if (next_tick && next_tick < due) due = next_tick;
        if (next_motion_ns && next_motion_ns < due) due = next_motion_ns;
        for (Uint64 ms : {view.wake_at_ms, view.caret_wake_ms, view.microphone.next_sample})
            if (ms && ms * SDL_NS_PER_MS < due) due = ms * SDL_NS_PER_MS;
        return due;
    }

    bool input(SDL_Event event, Uint64 deadline)
    {
        if (motion_pref.handles(event) && view.watches_motion)
        {
            if (!view.request({{"type","motionPreference"},{"reduced",motion_pref.reduced()},{"imageSpinVersion",1},{"shimmerGlyphVersion",1}})) return false;
            dirty = true;
        }
        if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && view.guard_window_close && !view.allow_window_close) {
            if (!view.request({{"type","windowCloseRequested"}})) return false;
            dirty = true;
        } else if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
        {
            closed = true;
            return true;
        }
        if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
            native.extent = { .x = uint32(event.window.data1), .y = uint32(event.window.data2) };
        if (event.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED || event.type == SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED)
            cadence.configure(win, mailbox_surface);
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP ||
            event.type == SDL_EVENT_WINDOW_FOCUS_LOST)
            cadence.last_motion = 0;
        switch (event.type)
        {
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_EXPOSED:
        case SDL_EVENT_WINDOW_SHOWN:
            if (!view.resize(win))
                return false;
            dirty = true;
            break;
        }
        if (edit_trace_path)
        {
            const char* action = nullptr;
            if (event.type == SDL_EVENT_TEXT_INPUT) action = "TextInput";
            else if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_BACKSPACE) action = "Backspace";
            else if (event.type == SDL_EVENT_MOUSE_MOTION && (event.motion.state & SDL_BUTTON_LMASK)) action = "Drag";
            if (action)
            {
                sample = { .seq = ++page_sequence, .dispatch = petafab_perf::monotonic_ns(), .edit_action = action };
                view.page_trace = &sample;
            }
        }
        else if (page_output && event.type == SDL_EVENT_KEY_DOWN && (event.key.key == SDLK_PAGEDOWN || event.key.key == SDLK_PAGEUP))
        {
            sample = { .seq = ++page_sequence, .dispatch = petafab_perf::monotonic_ns(), .down = event.key.key == SDLK_PAGEDOWN };
            view.page_trace = &sample;
        }
        uint64 text_start = 0, slider_start = 0, previous_changes = 0;
        petafab_perf::Traffic before;
        if (perf && event.type == SDL_EVENT_TEXT_INPUT && event.text.text)
        {
            const goo_scene::Item* field = view.focused();
            if (field && field->editable())
            {
                before = perf->ipc;
                text_start = SDL_GetTicksNS();
            }
        }
        if (perf && (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                     event.type == SDL_EVENT_MOUSE_BUTTON_UP || (event.type == SDL_EVENT_MOUSE_MOTION && (event.motion.state & SDL_BUTTON_LMASK))))
        {
            previous_changes = perf->local_changes;
            slider_start = SDL_GetTicksNS();
        }
        bool consumed = false;
        if (!column.input(event, consumed)) return false;
        if (consumed) { dirty = true; return true; }
        // Hover and absolute drag previews need the latest point. Never cross
        // a button, wheel, other device or a drag's autoscroll boundary.
        const bool hovering = event.type == SDL_EVENT_MOUSE_MOTION && !event.motion.state && view.pressed.empty();
        if (hovering || (event.type == SDL_EVENT_MOUSE_MOTION && (event.motion.state & SDL_BUTTON_LMASK) && !view.pressed.empty()))
        {
            const goo_scene::Item* active = view.focused();
            if (hovering || (active && active->id == view.pressed && view.latest_motion(*active, event.motion.x, event.motion.y)))
            {
                const bool selection = !hovering && cadence.period && (active->text_selection || active->editable()) &&
                                       !view.ticking && !active->edge_motion_on_tick;
                const Uint64 due = selection ? cadence.deadline(event.motion.timestamp) : 0;
                SDL_Event next;
                for (int n = 0; n < 256; ++n)
                {
                    int queued = SDL_PeepEvents(&next, 1, SDL_PEEKEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST);
                    if (queued < 0) return false;
                    if (!queued)
                    {
                        if (!due) break;
                        Uint64 now_ns = SDL_GetTicksNS();
                        Uint64 until = due < deadline ? due : deadline;
                        if (now_ns >= until) break;
                        const Sint32 wait_motion_ms = Sint32((until - now_ns) / SDL_NS_PER_MS);
                        if (!wait_motion_ms) break;
                        SDL_WaitEventTimeout(nullptr, wait_motion_ms);
                        continue;
                    }
                    if (next.type != SDL_EVENT_MOUSE_MOTION || next.motion.windowID != event.motion.windowID ||
                        next.motion.which != event.motion.which || next.motion.state != event.motion.state ||
                        (!hovering && !view.latest_motion(*active, next.motion.x, next.motion.y))) break;
                    if (SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) != 1) return false;
                }
                if (selection)
                {
                    cadence.last_motion = event.motion.timestamp;
                    selection_sample = SDL_GetTicksNS();
                }
            }
        }
        if (!view.event(event, dirty, true))
        {
            fprintf(stderr, "Prepared scene request or response failed.\n");
            return false;
        }
        if ((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP ||
             event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
             event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) &&
            !view.report_input_focus(event.type == SDL_EVENT_WINDOW_FOCUS_LOST)) return false;
        if ((event.type==SDL_EVENT_MOUSE_BUTTON_UP || event.type==SDL_EVENT_KEY_DOWN || event.type==SDL_EVENT_TEXT_INPUT) &&
            !view.report_editor_selection()) return false;
        if (event.type == SDL_EVENT_MOUSE_WHEEL && dirty && !view.hover.empty() && view.pressed.empty() &&
            !view.hover_event(event.wheel.mouse_x, event.wheel.mouse_y, dirty)) return false;
        dirty |= cursor.update(event, win, view);
        if (view.page_trace)
        {
            sample.handled = petafab_perf::monotonic_ns();
            if ((!sample.request && !sample.edit_action) || !dirty) view.page_trace = nullptr;
        }
        if (text_start) perf->text_handled(text_start, SDL_GetTicksNS(), before);
        if (slider_start && perf->local_changes != previous_changes)
        {
            const goo_scene::Item* active = view.focused();
            if (active && active->kind == "slider") perf->slider_dispatch.add(SDL_GetTicksNS() - slider_start);
        }
        return true;
    }

    bool rasterize(CommandBuffer* cmd, BumpAllocator& data, ScenePainter& paint)
    {
        const ScenePainter::Run& layer = paint.viewport;
        const goo_scene::Item& i = *layer.model;
        const uint32x2 size{uint32(ceilf(i.w * paint.pixel_width / view.width)),
                            uint32(ceilf(i.h * paint.pixel_height / view.height))};
        const bool resize = size.x != surface.extent.x || size.y != surface.extent.y;
        if (!resize && surface.view && !strcmp(projection.asset, layer.geometry->key) &&
            projection.turns == layer.turns && projection.pitch == i.model_pitch &&
            projection.scale == i.model_scale && projection.film == i.model_film && projection.ink == i.ink)
            return true;
        // The queue orders writes after every earlier sample. Replacing the
        // allocation or its descriptor additionally requires CPU retirement.
        if (resize && surface.view && submitted) wait_timeline({frames.timeline, submitted});
        if (!surface.prepare(paint.atlas, cmd, size, ScenePainter::model_page) ||
            !models.prepare(device, cmd, size, {frames.timeline, submitted}, *layer.geometry)) return false;
        barrier(cmd, Stage::fragment, Access::shader_read, Stage::color_output, Access::color_write);
        if (!models.draw_model(cmd, data, surface.view, *layer.geometry, i, {0,0,float(size.x),float(size.y)},
                               {0,0,size.x,size.y}, layer.turns, true)) return false;
        barrier(cmd, Stage::color_output, Access::color_write, Stage::fragment, Access::shader_read);
        projection = {{}, layer.turns, i.model_pitch, i.model_scale, i.model_film, i.ink};
        SDL_strlcpy(projection.asset, layer.geometry->key, sizeof(projection.asset));
        ++paint.rasterized;
        return true;
    }

    bool encode(CommandBuffer* cmd, BumpAllocator& data, const SwapchainFrame& target, ScenePainter& paint,
                PSO* pso, SamplerDescriptorHeap* samplers)
    {
        Atlas& atlas = *frames.atlas;
        Recording& recording = paint.frame;
        const goo_scene::ScrollPane* pane = view.drawing < 0 ? nullptr : &view.panes[view.drawing];
        const bool reusable = pane && !cursor.active && !view.preview && view.pressed.empty() && !view.caret_wake_ms &&
                              !view.keyboard_focus_ring && !view.phase;
        paint.replay = reusable && drawing.runs.size && drawing.epoch == view.drawing_epoch &&
            drawing.revision != view.revision && drawing.generation == fonts.atlas_generation &&
            drawing.extent.x == target.extent.x && drawing.extent.y == target.extent.y;
        if (!paint.replay && !paint.paint())
        {
            if (!fonts.full) return false;
            // A long session at one scale can accumulate an entire alphabet.
            // Nothing has drawn yet. Order the abandoned copies before refilling the visible set.
            barrier(cmd, Stage::transfer, Access::transfer_write, Stage::transfer, Access::transfer_write);
            fonts.reset_atlas(paint.density);
            paint.list.items.clear();
            paint.runs.clear();
            if (!paint.paint()) return false;
        }
        if (!paint.replay)
        {
            ++recordings;
            drawing.runs.size = 0;
            cursor.paint(paint);
            if (paint.viewport.model && !rasterize(cmd, data, paint)) return false;
        }
        paint.drawn = paint.replay ? drawing.quads : paint.list.items.size();
        if (recording.bytes)
            barrier(cmd, Stage::transfer, Access::transfer_write, Stage::fragment, Access::shader_read);
        const uint32 slot = uint32(submitted % scene_slots);
        const uint32 index = max_pages + max_scene_images + 2 * slot;
        Backdrop* scratch = backdrops[slot];
        uint32 count = 0;
        for (const ScenePainter::Run& run : paint.runs)
            if (run.snapshot) paint.list.items[run.first].page = index + (count++ & 1);
        for (uint32 i = 0; i < 2; ++i)
        {
            if (i >= count) scratch[i].release();
            else if (!scratch[i].prepare(atlas, cmd, target.extent, index+i)) return false;
        }
        const auto& quads = paint.list.items;
        ResidentQuads& resident = frames.resident;
        resident.written = 0;
        if (quads.size() > ResidentQuads::limit) return false;
        resident.moved = 0;
        GpuCpuRange<Quad> copies{};
        if (count) copies = data.allocate<Quad>(count > 1 ? 2 : 1);
        for (uint32 i = 0; i < count && i < 2; ++i)
            copies.cpu[i] = {.bounds={0,0,float(view.width),float(view.height)}, .uv={0,0,1,1}, .page=index+i, .textured=atlasImage};
        set_texture_descriptor_heap(cmd, atlas.descriptors);
        set_sampler_descriptor_heap(cmd, samplers);
        const auto bg = color(uint32(view.background));
        RenderView* output = count ? scratch[0].view : target.render_view;
        uint32 source = 0;
        begin_render_pass(cmd, { .colors = { { .render_view = output, .load = LoadOp::clear, .clear = { bg.x, bg.y, bg.z, 1 } } } });
        bind_pso(cmd, pso);
        Span<ScenePainter::Run> commands = paint.replay ? drawing.runs : Span<ScenePainter::Run>(paint.runs);
        bool retain = reusable && !paint.local_animation && !column.visible && !count && !view.caret_wake_ms;
        for (size_t j = 0; j < commands.size; ++j)
        {
            ScenePainter::Run& run = commands.data[j];
            if (run.snapshot)
            {
                end_render_pass(cmd);
                barrier(cmd, Stage::color_output | Stage::fragment, Access::color_write | Access::shader_read,
                        Stage::fragment | Stage::color_output, Access::shader_read | Access::color_write);
                output = --count ? scratch[source ^ 1].view : target.render_view;
                auto copy = data.allocate_root<AtlasRoot>();
                if (!copy.cpu) return false;
                *copy.cpu = {.quads=copies.gpu + source, .to_clip={2.f/view.width,2.f/view.height}, .first_sibling=0xffffffffu};
                begin_render_pass(cmd, {.colors={{.render_view=output, .load=LoadOp::clear}}});
                bind_pso(cmd, pso);
                set_scissor(cmd, {.width=target.extent.x, .height=target.extent.y});
                draw(cmd, copy.gpu, 6, 1);
                source ^= 1;
            }
            if (run.model)
            {
                retain = false;
                end_render_pass(cmd);
                const goo_scene::Item& item = *run.model;
                const float sx = float(target.extent.x) / view.width, sy = float(target.extent.y) / view.height;
                const Viewport viewport{item.x*sx, item.y*sy, item.w*sx, item.h*sy};
                if (!models.prepare(device, cmd, target.extent, {frames.timeline, submitted}, *run.geometry) ||
                    !models.draw_model(cmd, data, output, *run.geometry, item, viewport, run.clip, run.turns)) return false;
                begin_render_pass(cmd, {.colors={{.render_view=output, .load=LoadOp::load}}});
                bind_pso(cmd, pso);
                continue;
            }
            const uint32 offset = uint32((recordings - 1) % scene_slots) * ResidentQuads::limit + uint32(run.first);
            if (!paint.replay)
                run.shift = resident.group(offset, quads.data() + run.first, uint32(run.count), recordings);
            float2 shift = run.shift;
            if (run.moving)
            {
                ++paint.transforms;
                if (paint.replay) shift.y += float(drawing.origin - pane->offset);
            }
            auto root = data.allocate_root<AtlasRoot>();
            if (!root.cpu) { end_render_pass(cmd); return false; }
            *root.cpu = { .quads = resident.shapes.gpu, .to_clip = { 2.f / view.width, 2.f / view.height }, .first_sibling = 0xffffffffu,
                          .paths = atlas.paths.bands.gpu, .placements = resident.placements.gpu + offset, .translation = shift };
            set_scissor(cmd, run.clip);
            draw(cmd, root.gpu, 6, uint32(run.count));
        }
        end_render_pass(cmd);
        if (!paint.replay && retain && paint.transforms)
        {
            drawing.capture(commands);
            drawing.epoch = view.drawing_epoch;
            drawing.generation = fonts.atlas_generation;
            drawing.extent = target.extent;
            drawing.origin = pane->offset;
            drawing.quads = paint.drawn;
        }
        drawing.revision = view.revision;
        return true;
    }

    bool render(PSO* pso, SamplerDescriptorHeap* samplers, SceneBanks& banks)
    {
        if ((view.ticking && next_tick && SDL_GetTicksNS() >= next_tick) || (view.wake_at_ms && SDL_GetTicks() >= view.wake_at_ms))
        {
            next_tick = 0;
            if (!view.request({{"type","tick"}})) return false;
            dirty = true;
        }
        if (next_motion_ns && SDL_GetTicksNS() >= next_motion_ns) dirty = true;
        if (view.microphone.next_sample && SDL_GetTicks() >= view.microphone.next_sample) dirty = true;
        if (view.caret_wake_ms && SDL_GetTicks() >= view.caret_wake_ms) {
            view.caret_visible = !view.caret_visible;
            view.caret_wake_ms = SDL_GetTicks() + 500;
            dirty = true;
        }
        if (view.microphone.next_sample && SDL_GetTicks() >= view.microphone.next_sample) {
            float level = 0;
            const int samples = view.microphone.failed ? -1 : view.microphone.read(level);
            if (samples < 0) view.microphone.stop();
            if (!view.request({{"type","audioLevel"},{"samples",samples},{"peak",level}})) return false;
            dirty = true;
        }
        if (view.watches_motion && motion_pref.begin())
        {
            if (!view.request({{"type","motionPreference"},{"reduced",motion_pref.reduced()},{"imageSpinVersion",1},{"shimmerGlyphVersion",1}})) return false;
            dirty = true;
        }
        else if (!view.watches_motion) motion_pref.end_observation();
        // Probe once only for peers that actually prepare a styled component.
        // Send the metrics before drawing so the first visible frame agrees with native text widths.
        if (view.wants_component_fonts && !sent_component_fonts)
        {
            sent_component_fonts = true;
            if (!view.request({{"type","componentFonts"},{"faces",fonts.component_fonts()}})) return false;
            dirty = true;
        }
        if (!dirty || (SDL_GetWindowFlags(win) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)))
        {
            if (perf) perf->pending_text_ns = 0;
            dirty = false;
            return true;
        }
        const float density = view.pixel_density > 0 ? view.pixel_density : 1.0f;
        if (density != fonts.glyph_density) fonts.reset_atlas(density);
        TimelineSemaphore* timeline = frames.timeline;
        Atlas& atlas = *frames.atlas;
        const uint32 slot = uint32(submitted % scene_slots);
        if (submitted >= scene_slots)
        {
            const uint64 last_use = submitted - scene_slots + 1;
            if (timeline_completed_value(timeline) < last_use)
                wait_timeline({ .semaphore = timeline, .value = last_use });
        }
        if (view.page_trace) sample.waited = petafab_perf::monotonic_ns();
        reset_command_pool(frames.pools[slot]);
        CommandBuffer* cmd = begin_commands(frames.pools[slot]);
        const SwapchainFrame target = acquire_swapchain(cmd, chain);
        if (!target.render_view)
        {
            dirty = false; // A non-zero pixel extent wakes this window.
            return true;
        }
        if (view.page_trace) sample.acquired = petafab_perf::monotonic_ns();
        uint64 encode_start = perf ? SDL_GetTicksNS() : 0;
        BumpAllocator data(frames.slots[slot], get_device_caps(device).root_alignment);
        Recording recording{ cmd, data };
        column.visible = false;
        ++banks.frame;
        ScenePainter paint{ banks, {.semaphore=timeline,.value=submitted+1}, view, fonts, shaped_lines, column, atlas, recording, win, {}, density,
                            target.extent.x, target.extent.y, {} };
        const uint32 paths_before = atlas.paths.paths, curves_before = atlas.paths.used;
        const bool ok = encode(cmd, data, target, paint, pso, samplers);
        if (!ok) fprintf(stderr, "Window %u paint failed: %d/%d pages, %zu glyphs, %zu quads, %u upload bytes.\n",
                         SDL_GetWindowID(win), atlas.count, max_pages, fonts.cached.size(), paint.list.items.size(), recording.bytes);
        // Even a failed paint must release its acquired image.
        end_commands(cmd);
        if (perf) perf->frame_encode.add(SDL_GetTicksNS() - encode_start);
        if (view.page_trace)
        {
            if (trace_present && native.wayland_surface) trace_present(native.display, native.wayland_surface, sample.seq);
            sample.encoded = petafab_perf::monotonic_ns();
        }
        if (trace_all_frames && !view.page_trace && trace_present && native.wayland_surface)
            trace_present(native.display,native.wayland_surface,submitted+1);
        if (selection_sample) cadence.submitting(selection_sample);
        submit_and_present(device, { .commands = { cmd }, .completion = { .semaphore = timeline, .value = ++submitted } });
        selection_sample = 0;
        if (!ok) return false;
        if (trace_paths) {
            fprintf(stderr, "paths frame=%llu draws=%zu instances=%zu published=%u curves=%u transfers=%u",
                    (unsigned long long)submitted, paint.replay ? drawing.runs.size : paint.runs.size(), paint.drawn,
                    atlas.paths.paths, atlas.paths.used, recording.bytes);
            for (const Quad& q : paint.list.items)
                if (q.textured == atlasPath) fprintf(stderr, " %u@%.5f", q.page, q.radius);
            fprintf(stderr, " window=%u glyphs=%zu pages=%d generation=%llu density=%.5g\n",
                    SDL_GetWindowID(win), fonts.cached.size(), atlas.count, (unsigned long long)fonts.atlas_generation, density);
        }
        if (view.page_trace)
        {
            sample.write(page_output, petafab_perf::monotonic_ns());
            view.page_trace = nullptr;
        }
        if (trace_geometry)
        {
            const goo_scene::ScrollPane* pane = trace_pane ? view.find_pane(trace_pane) : nullptr;
            fprintf(stderr, "geometry frame=%llu quads=%zu writes=%u bytes=%zu placements=%zu atlas=%u paths=%u curves=%u offset=%d submit=%llu transforms=%u replay=%d raster=%u\n",
                    (unsigned long long)submitted, paint.drawn, frames.resident.written, frames.resident.written * sizeof(Quad),
                    frames.resident.moved * sizeof(QuadPlacement), recording.bytes, atlas.paths.paths - paths_before, atlas.paths.used - curves_before,
                    pane ? pane->offset : -1, (unsigned long long)petafab_perf::monotonic_ns(), paint.transforms, paint.replay, paint.rasterized);
        }
        if (perf) perf->submitted(SDL_GetTicksNS(), paint.drawn, recording.bytes);
        if (paint.local_animation) {
            const Uint64 period = Uint64(1e9 / (view.refresh_hz > 0 ? view.refresh_hz : 60.f));
            if (!next_motion_ns) next_motion_ns = paint.sample_ns;
            if (next_motion_ns <= paint.sample_ns)
                next_motion_ns += ((paint.sample_ns-next_motion_ns)/period+1)*period;
        } else next_motion_ns = 0;
        dirty = column.visible && column.editor.progress.active;
        if (!column.visible) column.active = column.editor.dragging = false;
        return true;
    }
};

void close_scene(SceneWindow*& window)
{
    SDL_Window* win = window->win;
    wait_idle(window->device);
    destroy_swapchain(window->chain);
    delete window;
    window = nullptr;
    SDL_StopTextInput(win);
    SDL_DestroyWindow(win);
}

struct SceneApplication
{
    SceneBanks banks;
    Uint32 inspect_wake = 0;
    void (*inspect)(void*) = nullptr;
    void* module = nullptr;
    void* shared = nullptr;
    void (*close)(void*) = nullptr;
    LinuxWindow peers[2]{};

    bool open()
    {
        if (!SDL_getenv("PETAFAB_SHARE_MODELS")) return true;
        const char* path = SDL_getenv("GOO_WINDOW_DRIVER");
        if (!path || !(module = dlopen(path, RTLD_NOW | RTLD_LOCAL))) return false;
        using Create = void* (*)();
        Create create = reinterpret_cast<Create>(dlsym(module, "goo_application_open"));
        close = reinterpret_cast<decltype(close)>(dlsym(module, "goo_application_close"));
        if (!create || !close || !(shared = create())) return false;
        using Observe = Uint32 (*)(void*, void*, petafab::MeshProbe);
        Observe observe = reinterpret_cast<Observe>(dlsym(module, "goo_application_memory_v2"));
        inspect = reinterpret_cast<decltype(inspect)>(dlsym(module, "goo_application_sample"));
        if (observe && inspect) inspect_wake = observe(shared, &banks, SceneBanks::inspect);
        return true;
    }

    ~SceneApplication()
    {
        if (shared) close(shared);
        if (module) dlclose(module);
    }

    bool attach(SceneWindow** windows, int slot, FT_Face face, const char* route)
    {
        SceneWindow& parent = *windows[1 - slot];
        SDL_Window* win = SDL_CreateWindow(SDL_GetWindowTitle(parent.win), int(width), int(height),
                                           SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
        if (!win) return false;
        LinuxWindow& peer = peers[slot];
        if (!init_linux_window(peer, win))
        {
            SDL_DestroyWindow(win);
            return false;
        }
        SDL_StartTextInput(win);
        Device* device = parent.device;
        windows[slot] = new SceneWindow{device, win, peer, create_swapchain(device, peer), {device}};
        return windows[slot]->open(face, route, shared);
    }
};


bool run_scenes(SceneWindow** windows, PSO*& pso, SamplerDescriptorHeap* samplers, SceneApplication& application, FT_Face face, const char* second)
{
    SceneBanks& banks = application.banks;
#if defined(__linux__)
    petafab::LiveShader shader;
    if (const char* library = SDL_getenv("GOO_SHADER_HOST"))
    {
        using Runtime = void* (*)(void*);
        Runtime runtime = application.module ? reinterpret_cast<Runtime>(dlsym(application.module, "goo_application_runtime")) : nullptr;
        if (!runtime || !shader.open(library, windows[0]->device, runtime(application.shared), SDL_getenv("GOO_ATLAS_FRAGMENT"), canvas_format, ATLAS_VERTEX)) return false;
        using Initial = PSO* (*)(void*);
        Initial initial = reinterpret_cast<Initial>(SDL_LoadFunction(shader.library, "shrine_pipeline_initial"));
        if (!initial) return false;
        pso = initial(shader.host);
    }
    else
#endif
        pso = pipeline(windows[0]->device, SDL_getenv("GOO_ATLAS_FRAGMENT"));
    if (!pso) return false;
    while (windows[0] || windows[1])
    {
        const Uint64 now = SDL_GetTicksNS();
        Uint64 due = ~Uint64{0};
        for (int i = 0; i < 2; ++i)
        {
            SceneWindow* w = windows[i];
            if (!w) continue;
            if (!w->view.send_chrome_state()) return false;
            const Uint64 next = w->deadline(now);
            if (next < due) due = next;
        }
        SDL_Event event;
        Sint32 ms = due == ~Uint64{0} ? -1 : due <= now ? 0 : Sint32((due - now) / SDL_NS_PER_MS);
#if defined(__linux__)
        if (shader.host)
        {
            TimelinePoint uses[2]{};
            for (int i = 0; i < 2; ++i)
                if (windows[i]) uses[i] = {windows[i]->frames.timeline, windows[i]->submitted};
            if (shader.poll(pso, uses[0], uses[1]))
            {
                for (SceneWindow* w : {windows[0], windows[1]}) if (w) w->dirty = true;
                continue;
            }
            if (shader.count && (ms < 0 || ms > 4)) ms = 4;
        }
#endif
        const bool received = ms ? SDL_WaitEventTimeout(&event, ms) : SDL_PollEvent(&event);
        if (!received && due != ~Uint64{0})
        {
            const Uint64 ns = SDL_GetTicksNS();
            if (ns < due && due - ns < SDL_NS_PER_MS) SDL_DelayNS(due - ns);
        }
        if (received)
        {
#if defined(__linux__)
            if (shader.host && event.type == shader.event) continue;
#endif
            // A resource observation belongs to the device owner, never a window update.
            if (application.inspect_wake && event.type == application.inspect_wake)
            {
                application.inspect(application.shared);
                continue;
            }
            if (application.shared && second && (!windows[0] || !windows[1]) && event.type == SDL_EVENT_KEY_DOWN &&
                !event.key.repeat && event.key.key == SDLK_N && (event.key.mod & SDL_KMOD_CTRL))
            {
                if (!application.attach(windows, windows[0] ? 1 : 0, face, second)) return false;
                continue;
            }
            SDL_Window* target = SDL_GetWindowFromEvent(&event);
            for (int i = 0; i < 2; ++i)
            {
                SceneWindow* w = windows[i];
                if (!w) continue;
                if (target == w->win || event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED ||
                    (!target && event.type >= SDL_EVENT_USER))
                {
                    if (!w->input(event, due)) return false;
                }
            }
            // Keep both presents adjacent when independent wheels are already queued.
            // Never wait for a peer or cross another event or a second update to the same pane.
            if (event.type == SDL_EVENT_MOUSE_WHEEL && target && windows[0] && windows[1])
            {
                SceneWindow* peer = target == windows[0]->win ? windows[1] : windows[0];
                SDL_Event next;
                if (SDL_PeepEvents(&next, 1, SDL_PEEKEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) == 1 &&
                    next.type == SDL_EVENT_MOUSE_WHEEL && SDL_GetWindowFromEvent(&next) == peer->win)
                {
                    if (SDL_PeepEvents(&next, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) != 1 || !peer->input(next, due))
                        return false;
                }
            }
        }
        for (int i = 0; i < 2; ++i)
        {
            SceneWindow* w = windows[i];
            if (!w) continue;
            if (w->closed)
            {
#if defined(__linux__)
                shader.drain();
#endif
                banks.detach(w->frames.timeline);
                close_scene(windows[i]);
            }
            else
            {
                const Uint64 time = SDL_GetTicksNS();
                if (w->deadline(time) <= time && !w->render(pso, samplers, banks)) return false;
            }
        }
    }
    return true;
}

bool scene_loop(Device* device, SDL_Window* win, LinuxWindow& native, FT_Face face, PSO*& pso,
                SamplerDescriptorHeap* samplers, const char* second)
{
    SceneWindow* windows[2]{new SceneWindow{device, win, native, get_swapchain(device), {device}}, nullptr};
    SceneApplication application;
    bool ok = application.open() && windows[0]->open(face, nullptr, application.shared);
    if (ok && second) ok = application.attach(windows, 1, face, second);
    if (ok) ok = run_scenes(windows, pso, samplers, application, face, second);
    for (SceneWindow*& w : windows) if (w)
    {
        application.banks.detach(w->frames.timeline);
        close_scene(w);
    }
    return ok;
}
