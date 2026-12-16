// The native and WASM adapters supply SceneFonts::resolve_glyph for their installed faces.
// Shape each directional, single-face run in logical order, then emit it in visual order.
// Grapheme stops stay in UTF-8 source bytes for SDL input and clipboard operations.
struct ShapedLine {
    struct Glyph { FT_Face face; uint32_t id; float x,y; };
    struct Segment { size_t first,last; float left,right; };
    std::vector<Glyph> glyphs;
    std::vector<std::pair<size_t,float>> stops;
    std::vector<Segment> segments;
    float width=0;
};

// Owned by the window, after SceneFonts so HarfBuzz releases its faces first.
// Only relative glyph metrics and caret stops survive. Atlas locations are resolved at paint time.
struct ShapedLines {
    struct Font {
        FT_Face face;
        int pixels;
        hb_font_t* handle;
    } handles[8]{};
    uint32 next_font = 0;
    hb_buffer_t* buffer = nullptr;

    struct Entry {
        char* text;
        size_t length;
        FT_Face face;
        int pixels;
        bool rtl;
        uint64 used;
        ShapedLine line;
    } entries[256]{};
    uint64 clock = 0;
    unsigned shape_count = 0;
    size_t key_bytes = 0;
    ShapedLine scratch;

    ShapedLines() = default;
    ShapedLines(const ShapedLines&) = delete;
    ShapedLines& operator=(const ShapedLines&) = delete;

    ~ShapedLines() {
        for (Entry& entry : entries) free(entry.text);
        for (Font& font : handles) if (font.handle) hb_font_destroy(font.handle);
        if (buffer) hb_buffer_destroy(buffer);
    }

    hb_font_t* font_for(FT_Face face, int pixels) {
        // FreeType's active size is shared with rasterization and measurement.
        if (FT_Set_Pixel_Sizes(face, 0, pixels)) return nullptr;
        for (Font& font : handles) if (font.face == face && font.pixels == pixels) return font.handle;
        Font& slot = handles[next_font++ % (sizeof(handles)/sizeof(handles[0]))];
        if (slot.handle) hb_font_destroy(slot.handle);
        slot = {face, pixels, hb_ft_font_create_referenced(face)};
        hb_ft_font_set_load_flags(slot.handle, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP);
        return slot.handle;
    }

    const ShapedLine& get(SceneFonts& scene, FT_Face face, const char* text, size_t length, int pixels, bool rtl, bool sensitive) {
        if (sensitive || length > 4096) {
            scratch = shape(scene, face, text, length, pixels, rtl);
            return scratch;
        }
        Entry* victim = entries;
        for (Entry& entry : entries) {
            if (entry.face == face && entry.pixels == pixels && entry.rtl == rtl && entry.length == length && !memcmp(entry.text, text, length)) {
                entry.used = ++clock;
                return entry.line;
            }
            if (entry.used < victim->used) victim = &entry;
        }
        // Bound both entry count and total retained UTF-8. All shape arrays scale with the byte count.
        while (key_bytes - victim->length + length > 65536) {
            key_bytes -= victim->length;
            free(victim->text);
            *victim = {};
            victim = entries;
            for (Entry& entry : entries) if (entry.used && (!victim->used || entry.used < victim->used)) victim = &entry;
        }
        key_bytes = key_bytes - victim->length + length;
        victim->text = static_cast<char*>(realloc(victim->text, length + 1));
        memcpy(victim->text, text, length);
        victim->text[length] = 0;
        victim->length = length;
        victim->face = face;
        victim->pixels = pixels;
        victim->rtl = rtl;
        victim->used = ++clock;
        victim->line = shape(scene, face, text, length, pixels, rtl);
        return victim->line;
    }

    ShapedLine shape(SceneFonts& fonts, FT_Face base, const char* text, size_t size, int pixels, bool rtl);
};

// Resolve a whole editing cluster before splitting runs by face. Selecting
// the digit and its enclosing keycap separately loses the keycap's advance.
static bool covers_cluster(FT_Face face, const FriBidiChar* text, size_t length) {
    if (!face) return false;
    for (size_t i=0;i<length;++i) {
        const FriBidiChar cp=text[i];
        if (cp==0x200c || cp==0x200d || (cp>=0xfe00 && cp<=0xfe0f) || (cp>=0xe0100 && cp<=0xe01ef)) continue;
        if (!FT_Get_Char_Index(face,cp)) return false;
    }
    return true;
}

static FT_Face cluster_face(SceneFonts& fonts, FT_Face base, const FriBidiChar* text, size_t length) {
    fonts.resolve_glyph(base,text[0]=='\t' ? ' ' : text[0]);
    if (length==1) return base;
    for (size_t i=1;i<length;++i) {
        if (text[i]!=0xfe0f && text[i]!=0x20e3 && (text[i]<0x1f3fb || text[i]>0x1f3ff)) continue;
        FT_Face emoji=fonts.fallback_face(foil_input::emojiFace);
        if (covers_cluster(emoji,text,length)) return emoji;
        break;
    }
    if (covers_cluster(base,text,length)) return base;
    for (int i=0;i<foil_input::fallbackCount;++i) {
        FT_Face face=fonts.fallback_face(i);
        if (face!=base && covers_cluster(face,text,length)) return face;
    }
    return base;
}

inline ShapedLine ShapedLines::shape(SceneFonts& fonts, FT_Face base, const char* text, size_t size, int pixels, bool rtl) {
    ++shape_count;
    ShapedLine out;
    if (!size) { out.stops.emplace_back(0,0); return out; }
    std::vector<FriBidiChar> chars;
    std::vector<size_t> bytes,graphemes{0};
    utf8proc_int32_t state=0,prior=0;
    for (size_t at=0;at<size;) {
        utf8proc_int32_t cp;
        auto length=utf8proc_iterate(reinterpret_cast<const uint8_t*>(text+at),size-at,&cp);
        if (length<=0) {cp=0xfffd;length=1;}
        bool starts=!at || utf8proc_grapheme_break_stateful(prior,cp,&state);
        if (at && starts) graphemes.push_back(at);
        prior=cp;bytes.push_back(at);chars.push_back(cp);
        at+=length;
    }
    bytes.push_back(size);graphemes.push_back(size);
    int n=int(chars.size());
    std::vector<FriBidiLevel> levels(n);
    std::vector<FriBidiStrIndex> visual(n);
    FriBidiParType direction=rtl ? FRIBIDI_PAR_RTL : FRIBIDI_PAR_LTR;
    if (!fribidi_log2vis(chars.data(),n,&direction,nullptr,visual.data(),nullptr,levels.data()))
        for (int i=0;i<n;++i) {visual[i]=i;levels[i]=0;}
    struct Run { int first,last,visual; size_t cluster; FT_Face face; };
    std::vector<Run> runs;
    for (int at=0,cluster=0;at<n;++cluster) {
        int end=at+1;
        while (bytes[end]<graphemes[cluster+1]) ++end;
        FT_Face face=cluster_face(fonts,base,chars.data()+at,end-at);
        if (runs.empty() || runs.back().face!=face || levels[runs.back().first]!=levels[at])
            runs.push_back({at,end,visual[at],size_t(cluster),face});
        Run& run=runs.back();
        run.last=end;
        for (;at<end;++at) if (visual[at]<run.visual) run.visual=visual[at];
    }
    std::sort(runs.begin(),runs.end(),[](const Run& a,const Run& b){return a.visual<b.visual;});
    for (const auto& run:runs) {
        FT_Face face=run.face;
        hb_font_t* font = font_for(face, pixels);
        if (!font) continue;
        if (!buffer) buffer = hb_buffer_create();
        else hb_buffer_reset(buffer);
        hb_buffer_set_cluster_level(buffer,HB_BUFFER_CLUSTER_LEVEL_MONOTONE_GRAPHEMES);
        const bool reverse=(levels[run.first]&1)!=0;
        hb_buffer_set_direction(buffer,reverse ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
        hb_buffer_add_utf8(buffer,text,int(size),unsigned(bytes[run.first]),int(bytes[run.last]-bytes[run.first]));
        // Use the same extended grapheme boundaries for shaping and editing.
        // Never split an Indic conjunct into two independently selectable marks.
        unsigned units=0;
        hb_glyph_info_t* input=hb_buffer_get_glyph_infos(buffer,&units);
        size_t cluster=run.cluster;
        for (unsigned j=0;j<units;++j) {
            if (input[j].codepoint=='\t') input[j].codepoint=' ';
            while (graphemes[cluster+1]<=input[j].cluster) ++cluster;
            input[j].cluster=unsigned(graphemes[cluster]);
        }
        hb_buffer_guess_segment_properties(buffer);hb_shape(font,buffer,nullptr,0);
        unsigned length=0;
        auto* info=hb_buffer_get_glyph_infos(buffer,&length);
        auto* positions=hb_buffer_get_glyph_positions(buffer,&length);
        struct Cluster { size_t start; float x1,x2; };
        std::vector<Cluster> clusters;
        for (unsigned j=0;j<length;++j) {
            float x=out.width;
            out.glyphs.push_back({face,info[j].codepoint,x+positions[j].x_offset/64.f,-positions[j].y_offset/64.f});
            out.width+=positions[j].x_advance*(text[info[j].cluster]=='\t' ? 4.f : 1.f)/64.f;
            if (!clusters.empty() && clusters.back().start==info[j].cluster) clusters.back().x2=out.width;
            else clusters.push_back({info[j].cluster,x,out.width});
        }
        std::sort(clusters.begin(),clusters.end(),[](const Cluster& a,const Cluster& b){return a.start<b.start;});
        for (size_t j=0;j<clusters.size();++j) {
            auto c=clusters[j];size_t end=j+1<clusters.size() ? clusters[j+1].start : bytes[run.last];
            auto from=std::lower_bound(graphemes.begin(),graphemes.end(),c.start);
            auto to=std::upper_bound(from,graphemes.end(),end);
            if (to-from<2) continue;
            float leading=reverse ? c.x2 : c.x1,trailing=reverse ? c.x1 : c.x2;
            for (auto it=from;it!=to;++it) {
                float at=leading+(trailing-leading)*float(it-from)/float(to-from-1);
                out.stops.emplace_back(*it,at);
                if (it+1!=to) {
                    float next=leading+(trailing-leading)*float(it-from+1)/float(to-from-1);
                    out.segments.push_back({*it,*(it+1),std::min(at,next),std::max(at,next)});
                }
            }
        }
    }
    std::sort(out.stops.begin(),out.stops.end(),[](auto a,auto b){return a.second!=b.second ? a.second<b.second : a.first<b.first;});
    out.stops.erase(std::unique(out.stops.begin(),out.stops.end()),out.stops.end());
    return out;
}
