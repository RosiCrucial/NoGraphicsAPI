// Native host for the Foil column. All persistent editor state lives in the worker.
struct GuiView {
    GuiColumn column;
    PanelMotion progress;
    float zoom = 1, origin_x = 0, origin_y = 0, scroll = 0;
    int view_w = 0, view_h = 0;
    SDL_Rect pane{}; // Positioned by the scene host for an embedded column.
    bool dragging = false, reveal = false;
    bool paint_dirty = true, glyphs_dirty = true;
    std::string drag_id, preedit;
    SDL_Rect ime_rect{};
    std::string affinity_id;
    int affinity_row = -1;
    float preferred_x = -1;

    bool init() {
        return column.connect_to(getenv("GOO_GUI_SOCKET")) && getenv("GOO_MOTION_SOCKET") &&
               progress.connect_to(getenv("GOO_MOTION_SOCKET"), 1);
    }

    bool event(const char* op, unsigned field = 0, unsigned byte = 0, const char* text = nullptr) {
        bool changed;
        if (!column.event(op,field,byte,text,changed)) return false;
        paint_dirty = true;
        glyphs_dirty |= column.text_changed;
        if (changed) {
            progress.start = progress.value = 0;
            progress.target = 1;
            progress.started = SDL_GetTicksNS();
            progress.active = true;
        }
        preedit.clear();
        affinity_row = -1;
        preferred_x = -1;
        reveal = true;
        return true;
    }

    bool insert(const char* raw) {
        if (!raw || !*raw) return true;
        const GuiField& f = column.fields[column.focus];
        const size_t selected = f.anchor > f.caret ? f.anchor-f.caret : f.caret-f.anchor;
        std::string text;
        for (const char* p = raw; *p; ++p) {
            if (*p == '\r') {
                if (p[1] == '\n') ++p;
                text += '\n';
            } else if (*p == '\n' || (*p >= 32 && *p <= 126)) text += *p;
            else return true; // The checked Goo profile accepts ASCII and line breaks.
            if (f.text.size()-selected+text.size() > 4096) return true;
        }
        return event("insert",0,0,text.c_str());
    }

    void viewport(SDL_Window* win) {
        if (pane.w > 0) { view_w = pane.w; view_h = pane.h; }
        else SDL_GetWindowSize(win,&view_w,&view_h);
        float extent = 1, bottom = 0;
        for (const GuiField& f : column.fields) {
            extent = fmaxf(extent,f.box.x+f.box.w);
            bottom = fmaxf(bottom, fmaxf(f.displayed.y+f.displayed.h,f.box.y+f.box.h));
        }
        zoom = fmaxf(.25f,fminf(2, (view_w-24.f) / extent));
        origin_x = (view_w - zoom*extent)*.5f;
        const float margin = fminf(60.f, view_h*.1f);
        scroll = fminf(fmaxf(0, scroll),fmaxf(0, zoom*bottom+2*margin-view_h));
        origin_y = margin-scroll;
    }

    int caret_row(const GuiField& f) const {
        if (affinity_id == f.id && affinity_row >= 0 && size_t(affinity_row) < f.rows.size()) {
            const FieldRow& r = f.rows[affinity_row];
            if (r.start <= f.caret && f.caret <= r.start+r.length) return affinity_row;
        }
        for (int i = int(f.rows.size())-1; i >= 0; --i) if (f.rows[i].start <= f.caret) return i;
        return 0;
    }

    static unsigned gap_at_x(const FieldRow& r, float x) {
        if (!r.length || r.width <= 0) return r.start;
        return r.start + unsigned(fminf(float(r.length),fmaxf(0,roundf((x-r.x)*r.length/r.width))));
    }

    int hit_row(const GuiField& f, float y) const {
        if (f.rows.empty()) return -1;
        y += f.box.y - f.displayed.y;
        size_t row = 0;
        while (row+1 < f.rows.size() &&
               y > .5f*(f.rows[row].baseline+f.rows[row+1].baseline) - .35f*f.font) ++row;
        return int(row);
    }

    bool place(unsigned i, int row, unsigned gap, bool extend) {
        const std::string id=column.fields[i].id;
        if (!event(extend && i==column.focus ? "extend" : "focus",i,gap)) return false;
        affinity_row=row;
        affinity_id=id;
        return true;
    }

    bool navigate(SDL_Keycode key, bool extend) {
        const GuiField& f=column.fields[column.focus];
        if (f.rows.empty()) return true;
        int row=caret_row(f);
        const FieldRow& r=f.rows[row];
        if (key==SDLK_HOME || key==SDLK_END)
            return place(column.focus,row,r.start+(key==SDLK_END ? r.length : 0),extend);
        const float x=preferred_x >= 0 ? preferred_x : r.x+(r.length ? r.width*(f.caret-r.start)/r.length : 0);
        if (key==SDLK_UP && row>0) --row;
        if (key==SDLK_DOWN && size_t(row+1)<f.rows.size()) ++row;
        if (!place(column.focus,row,gap_at_x(f.rows[row],x),extend)) return false;
        preferred_x=x;
        return true;
    }

    bool pointer(float sx, float sy, bool extend, bool drag, bool word = false) {
        const float x=(sx-origin_x)/zoom, y=(sy-origin_y)/zoom;
        for (unsigned i=0; i<column.fields.size(); ++i) {
            const GuiField& f = column.fields[i];
            const FieldBox& b = f.displayed;
            if (drag) {
                if (f.id != drag_id) continue;
            } else if (x < b.x || y < b.y || x >= b.x+b.w || y >= b.y+b.h) continue;
            const int row = hit_row(f,y);
            const float line_x = x+f.box.x-f.displayed.x;
            const unsigned offset = row < 0 ? 0 : gap_at_x(f.rows[row], line_x);
            if (drag && row==affinity_row && offset==f.caret) return true;
            drag_id = f.id;
            dragging = true;
            if (word && row >= 0 && f.rows[row].length) {
                const FieldRow& r = f.rows[row];
                // A double click hits the character under the pointer, not the nearest gap.
                unsigned cell = 0;
                if (r.width > 0)
                    cell = unsigned(fminf(float(r.length-1), fmaxf(0.f, (line_x-r.x)*r.length/r.width)));
                if (!event("select-word", i, r.start + cell)) return false;
                affinity_row = row;
                affinity_id = drag_id;
                return true;
            }
            return place(i,row,offset,extend);
        }
        return true;
    }

    bool handle(const SDL_Event& e, bool& quit) {
        switch (e.type) {
        case SDL_EVENT_QUIT: quit=true; break;
        case SDL_EVENT_WINDOW_FOCUS_LOST: dragging=false; paint_dirty |= !preedit.empty(); preedit.clear(); break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (e.button.button == SDL_BUTTON_LEFT) {
                const bool shift = SDL_GetModState() & SDL_KMOD_SHIFT;
                return pointer(e.button.x,e.button.y,shift,false,!shift && e.button.clicks == 2);
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (dragging) return pointer(e.motion.x,e.motion.y,true,true);
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP: dragging=false; break;
        case SDL_EVENT_MOUSE_WHEEL: paint_dirty=true; scroll -= 40*e.wheel.y*(e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1); break;
        case SDL_EVENT_TEXT_EDITING:
            paint_dirty=glyphs_dirty=true;
            preedit.clear();
            // One placeholder per unsupported codepoint in the local composition preview.
            for (const unsigned char* p=(const unsigned char*)e.edit.text; p && *p; ++p)
                if ((*p & 0xc0) != 0x80 && preedit.size()<80) preedit += *p>=32 && *p<=126 ? char(*p) : '?';
            break;
        case SDL_EVENT_TEXT_INPUT:
            paint_dirty |= !preedit.empty();
            preedit.clear();
            return insert(e.text.text);
        case SDL_EVENT_KEY_DOWN: {
            const auto key=e.key.key;
            if (key == SDLK_ESCAPE) { if (preedit.empty()) quit=true; else { paint_dirty=true; preedit.clear(); } break; }
            if (!preedit.empty()) break;
            const bool shift = e.key.mod & SDL_KMOD_SHIFT;
#ifdef __APPLE__
            const bool word = e.key.mod & SDL_KMOD_ALT;
#else
            const bool word = e.key.mod & SDL_KMOD_CTRL;
#endif
            if (word) {
                if (key == SDLK_LEFT) return event(shift ? "shift-word-left" : "word-left");
                if (key == SDLK_RIGHT) return event(shift ? "shift-word-right" : "word-right");
                if (key == SDLK_BACKSPACE) return event("delete-word-left");
                if (key == SDLK_DELETE) return event("delete-word-right");
            }
            if (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) {
                if (key == SDLK_A) return event("select-all");
                if (key == SDLK_V) {
                    char* clipboard = SDL_GetClipboardText();
                    bool ok = insert(clipboard);
                    SDL_free(clipboard);
                    return ok;
                }
                if (key == SDLK_C || key == SDLK_X) {
                    const GuiField& f = column.fields[column.focus];
                    const unsigned first = f.anchor < f.caret ? f.anchor : f.caret;
                    const unsigned last = f.anchor > f.caret ? f.anchor : f.caret;
                    if (last == first) return true;
                    if (SDL_SetClipboardText(f.text.substr(first,last-first).c_str()) && key == SDLK_X) return event("backspace");
                }
                return true;
            }
            if (key == SDLK_TAB) return event(shift ? "backtab" : "tab");
            if (key == SDLK_BACKSPACE) return event("backspace");
            if (key == SDLK_DELETE) return event("delete");
            if (key == SDLK_RETURN || key == SDLK_KP_ENTER) return insert("\n");
            if (key == SDLK_LEFT) return event(shift ? "shift-left" : "left");
            if (key == SDLK_RIGHT) return event(shift ? "shift-right" : "right");
            if (key==SDLK_UP || key==SDLK_DOWN || key==SDLK_HOME || key==SDLK_END) return navigate(key,shift);
            break;
        }
        }
        return true;
    }

    bool layout(SDL_Window* win) {
        const bool moving=progress.active;
        if (!progress.advance(SDL_GetTicksNS(),1)) return false;
        paint_dirty |= moving;
        const int old_width=view_w, old_height=view_h;
        for (GuiField& f : column.fields) {
            if (!progress.active) { f.displayed=f.box; continue; }
            const float t=progress.value;
            f.displayed={f.start.x+t*(f.box.x-f.start.x),f.start.y+t*(f.box.y-f.start.y),
                         f.start.w+t*(f.box.w-f.start.w),f.start.h+t*(f.box.h-f.start.h)};
        }
        viewport(win);
        paint_dirty |= old_width!=view_w || old_height!=view_h;
        const GuiField& f = column.fields[column.focus];
        if (f.rows.empty()) return true;
        const FieldRow& r = f.rows[caret_row(f)];
        float baseline = origin_y + zoom*(r.baseline+f.displayed.y-f.box.y);
        if (reveal) {
            const float old = scroll;
            scroll += fminf(0,baseline-zoom*f.font-6) + fmaxf(0,baseline+6-view_h);
            viewport(win);
            baseline += old-scroll;
            reveal=false;
        }
        const float cx=r.x+f.displayed.x-f.box.x+(r.length ? r.width*(f.caret-r.start)/r.length : 0);
        SDL_Rect rect{pane.x + int(origin_x+zoom*cx),pane.y + int(baseline-zoom*f.font),1,int(ceilf(zoom*f.font))};
        if (memcmp(&rect,&ime_rect,sizeof(rect))) {
            SDL_SetTextInputArea(win,&rect,0);
            ime_rect=rect;
        }
        return true;
    }
};

struct GuiQuads {
    std::vector<Quad> items;
    void add(const Quad& quad) { items.push_back(quad); }
};

// Draw prepared text and bounds in the same coordinate system used for pointing.
void paint_column(GuiQuads& list, const GuiView& view, const Atlas& atlas) {
    const float scale=view.zoom;
    for (unsigned i=0; i<view.column.fields.size(); ++i) {
        const GuiField& f=view.column.fields[i];
        const FieldBox& b=f.displayed;
        const float left=view.origin_x+scale*b.x, top=view.origin_y+scale*b.y;
        if (top+scale*b.h < 0 || top > view.view_h) continue;
        const bool focus=i==view.column.focus;
        box(list,left,top,scale*b.w,scale*b.h,f.fill,scale*f.radius,scale*(focus ? fmaxf(1.25f,f.border) : f.border),focus ? 0x78885a : f.stroke);
        const int caret_row=view.caret_row(f);
        for (size_t n=0; n<f.rows.size(); ++n) {
            const FieldRow& r=f.rows[n];
            const float x=left+scale*(r.x-f.box.x), y=top+scale*(r.baseline-f.box.y);
            if (y < -f.font*scale || y-f.font*scale > view.view_h) continue;
            const float advance=r.length ? (scale*r.width)/r.length : 0;
            const unsigned a=f.anchor<f.caret ? f.anchor : f.caret, z=f.anchor>f.caret ? f.anchor : f.caret;
            const unsigned lo=a>r.start ? a : r.start, hi=z<r.start+r.length ? z : r.start+r.length;
            if (focus && hi>lo)
                box(list,x+(lo-r.start)*advance,y-f.font*scale,(hi-lo)*advance,f.font*scale*1.2f,0xc6d8b2);
            label(list,atlas,f.text.substr(r.start,r.length).c_str(),x,y,scale*f.font/atlas.text_pixels,f.ink,false,-1e6f,advance);
            if (focus && caret_row==int(n)) {
                const float cx=x+advance*(f.caret-r.start);
                if (!view.preedit.empty()) {
                    const float pre_width=scale*f.font*.60f*view.preedit.size();
                    box(list,cx,y-f.font*scale,pre_width,f.font*scale*1.2f,f.fill);
                    label(list,atlas,view.preedit.c_str(),cx,y,scale*f.font/atlas.text_pixels,f.ink,false,-1e6f,scale*f.font*.60f);
                    box(list,cx,y+2,pre_width,1,f.ink);
                } else box(list,cx,y-f.font*scale,1.3f,f.font*scale*1.2f,0x486140);
            }
        }
    }
}

struct GuiReplay {
    unsigned stage=0, handled=0;
    Uint64 queued_at=0;
    std::string upper,lower;
    float click_y=0, visible_top=0, goal_top=0;
    bool tick(GuiView& view, bool& done) {
        // SDL may leave our event queued beyond this frame's polling sentinel.
        if (handled!=stage) return SDL_GetTicksNS()-queued_at < 2000000000;
        if (view.column.fields.size()!=2) return false;
        const GuiField& a=view.column.fields[0];
        const GuiField& b=view.column.fields[1];
        SDL_Event e{};
        if (!stage) {
            upper=a.text;
            lower=b.text;
            e.type=SDL_EVENT_TEXT_INPUT; e.text.text="x";
        } else if (stage==1) {
            if (a.text!=upper+"x" || b.text!=lower || !view.progress.active) return false;
            const float moved=b.displayed.y-b.start.y, left=b.box.y-b.displayed.y;
            if (moved<.03f) return true;
            if (left<.1f) return false;
            visible_top=b.displayed.y;
            goal_top=b.box.y;
            click_y=visible_top+fminf(1,left/2);
            e.type=SDL_EVENT_MOUSE_BUTTON_DOWN; e.button.button=SDL_BUTTON_LEFT;
            e.button.x=view.origin_x+view.zoom*(b.displayed.x+1);
            e.button.y=view.origin_y+view.zoom*click_y;
        } else if (stage==2) {
            if (view.column.focus!=1 || b.caret!=0) return false;
            e.type=SDL_EVENT_TEXT_INPUT; e.text.text="Z";
        } else if (stage==3) {
            if (a.text!=upper+"x" || b.text!="Z"+lower || b.caret!=1 || view.column.focus!=1) {
                fprintf(stderr,"GUI replay state: upper=%s lower=%s focus=%u caret=%u\n",
                        a.text.c_str(),b.text.c_str(),view.column.focus,b.caret);
                return false;
            }
            if (view.progress.active) return true;
            printf("GUI replay passed: displayed y=%.4f, click y=%.4f, target y=%.4f; focused %s, caret=%u.\n",
                   visible_top,click_y,goal_top,b.id.c_str(),b.caret);
            e.type=SDL_EVENT_TEXT_INPUT; e.text.text=" foo ";
        } else if (stage==4) {
            if (b.text!="Z foo "+lower || b.rows.empty()) return false;
            const FieldRow& r=b.rows[0];
            if (r.length<6) return false;
            // The right side of the final 'o' is closer to the gap before the space.
            e.type=SDL_EVENT_MOUSE_BUTTON_DOWN; e.button.button=SDL_BUTTON_LEFT; e.button.clicks=2;
            e.button.x=view.origin_x+view.zoom*(r.x+b.displayed.x-b.box.x+4.8f*r.width/r.length);
            e.button.y=view.origin_y+view.zoom*(r.baseline+b.displayed.y-b.box.y-.4f*b.font);
        } else if (stage==5) {
            if (b.anchor!=2 || b.caret!=5) return false;
            e.type=SDL_EVENT_TEXT_INPUT; e.text.text="Q";
        } else {
            if (a.text!=upper+"x" || b.text!="Z Q "+lower || b.caret!=3 || b.anchor!=3) return false;
            puts("GUI word selection passed: double click selected foo and typing replaced it.");
            done=true;
            return true;
        }
        ++stage;
        queued_at=SDL_GetTicksNS();
        return SDL_PushEvent(&e);
    }
};
