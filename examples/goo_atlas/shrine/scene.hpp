// In-process preparation and interaction for positioned Goo scenes. Control IDs are opaque to this host.
#pragma once
#include <SDL3/SDL.h>
#ifdef GOO_BIDI
#include <hb-ft.h>
#include <fribidi.h>
#include <utf8proc.h>
#endif
#include "performance.hpp"
#include "input_mask.hpp"
#include <algorithm>
#include <cerrno>
#include <dlfcn.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <unistd.h>
#include <utility>
#include <vector>

#include "scene_items.hpp"

namespace goo_scene {
    #include "scene_document.hpp"

    inline size_t previous(const std::string& text, size_t pos)
    {
        if (!pos)
            return 0;
        --pos;
        while (pos && (static_cast<unsigned char>(text[pos]) & 0xc0) == 0x80)
            --pos;
        return pos;
    }
    inline size_t next(const std::string& text, size_t pos)
    {
        if (pos >= text.size())
            return text.size();
        ++pos;
        while (pos < text.size() && (static_cast<unsigned char>(text[pos]) & 0xc0) == 0x80)
            ++pos;
        return pos;
    }

#ifdef GOO_LIVE_ANNOUNCEMENTS
    #include "live_controls.h"
#endif

#include "audio_level.hpp"

    struct View
    {
        petafab_perf::Report* perf = nullptr;
        petafab_perf::PageTrace* page_trace = nullptr;
        int width = 0, height = 0, background = 0xffffff;
        float pixel_density = 0, refresh_hz = 0;
        bool keyboard_focus_ring = false;
        std::string focus, pressed, preedit, armed_space, hover, modal_origin, reported_input;
        std::vector<std::string> window_keys;
        std::string picked_paint;
        bool observes_input_focus = false, observes_editor = false;
        std::string reported_editor, requested_editor;
        size_t reported_caret=0, reported_anchor=0;
        int requested_version=0;
        bool modal = false, ticking = false;
#ifdef GOO_LIVE_ANNOUNCEMENTS
        void* live_channel = nullptr;
        bool live_started = false;
        Uint32 live_wake=0;
        uint64_t live_version=0;
        struct AccessibleRow { std::string id,name; int role,flags; };
        std::vector<AccessibleRow> accessible_rows;
        static int wake_accessibility(void* data) {
            SDL_Event e{};
            e.type=static_cast<View*>(data)->live_wake;
            return SDL_PushEvent(&e);
        }
        static int accessible_role(const Item& i) {
            if (i.kind=="button" && i.interaction!="drag" && i.interaction!="dismiss") return GOO_BUTTON;
            if (i.kind=="checkbox") return GOO_CHECKBOX;
            if (i.kind=="radio") return GOO_RADIO;
            if (i.kind=="switch") return GOO_SWITCH;
            return -1;
        }
        static const std::string& accessible_label(const Item& i) {
            if (!i.accessible_name.empty()) return i.accessible_name;
            if (!i.label.empty() || i.lines.empty()) return i.label;
            return i.lines.front().text;
        }
        int accessible_flags(const Item& i,bool window_focused) const {
            Rect visible=Rect{i.x,i.y,i.w,i.h}.intersect({0,0,float(width),float(height)});
            if (i.clip) visible=visible.intersect(*i.clip);
            return (i.enabled && i.action && (!i.boolean_input() || !inputs_locked) ? GOO_ENABLED : 0) |
                   (visible.w>0 && visible.h>0 ? GOO_SHOWING : 0) |
                   (window_focused && i.id==focus ? GOO_FOCUSED : 0) |
                   (i.value=="true" ? GOO_CHECKED : 0) | (i.value=="mixed" ? GOO_MIXED : 0);
        }
        void sync_accessibility() {
            if (!live_channel) return;
            if (!goo_live_enabled(live_channel)) {
                accessible_rows.clear();
                return;
            }
            const bool has_focus=sdl_window && (SDL_GetWindowFlags(sdl_window)&SDL_WINDOW_INPUT_FOCUS);
            size_t index=0;
            bool changed=false;
            for (const Item& i:items) {
                if (!i.action || i.id.empty() || (modal && !i.modal)) continue;
                const int role=accessible_role(i);
                if (role<0) continue;
                const int flags=accessible_flags(i,has_focus);
                const auto& name=accessible_label(i);
                if (index>=accessible_rows.size()) {
                    accessible_rows.push_back({i.id,name,role,flags});
                    changed=true;
                } else {
                    auto& row=accessible_rows[index];
                    if (row.id!=i.id || row.name!=name || row.role!=role || row.flags!=flags) {
                        row={i.id,name,role,flags};
                        changed=true;
                    }
                }
                ++index;
            }
            if (!changed && index==accessible_rows.size()) return;
            accessible_rows.resize(index);
            std::vector<GooControl> rows;
            rows.reserve(index);
            for (const auto& r:accessible_rows) rows.push_back({r.id.c_str(),r.name.c_str(),r.role,r.flags});
            goo_live_update(live_channel,rows.data(),rows.size(),++live_version);
        }
        bool handle_accessibility(bool& redraw) {
            sync_accessibility();
            GooControlAction a{};
            while (goo_live_take(live_channel,&a)) {
                if (!goo_live_enabled(live_channel) || a.version!=live_version || a.index>=accessible_rows.size()) continue;
                const auto& row=accessible_rows[a.index];
                for (Item& i:items) if (i.id==row.id) {
                    const auto flags=accessible_flags(i,true);
                    if (row.role==accessible_role(i) && accessible_label(i)==row.name &&
                        (!modal || i.modal) && (flags&(GOO_ENABLED|GOO_SHOWING))==(GOO_ENABLED|GOO_SHOWING)) {
                        keyboard_focus_ring = true;
                        focus_on(&i);
                        redraw=true;
                        if (!primary_action(i)) return false;
                        sync_accessibility();
                    }
                    break;
                }
            }
            return true;
        }
#endif
        SceneMicrophone microphone;
        SDL_Window* sdl_window=nullptr;
        bool app_menu_enabled=false, app_menu_saved=false;
        std::string app_menu_origin;
        size_t app_menu_caret=0,app_menu_anchor=0;
        Json app_menu_editor;

        void save_app_menu_focus() {
            if (app_menu_saved) return;
            app_menu_saved=true;
            const auto* i=focused();
            app_menu_origin=focus;
            app_menu_caret=caret;
            app_menu_anchor=anchor;
            app_menu_editor=Json::object();
            if (i && i->editable() && i->enabled) {
                app_menu_editor={{"field",true},{"writable",!inputs_locked && !i->read_only},
                    {"selection",caret!=anchor || i->document_count},{"masked",i->masked},{"keys",i->host_keys},
                    {"virtual",i->document_count!=0}};
            }
        }

        void restore_app_menu(bool restore) {
            if (app_menu_saved && restore) for (auto& i:items) if (i.id==app_menu_origin && i.enabled && (!modal || i.modal)) {
                focus_on(&i);
                caret=std::min(app_menu_caret,i.value.size());
                anchor=std::min(app_menu_anchor,i.value.size());
                break;
            }
            app_menu_saved=false;
            app_menu_origin.clear();
            app_menu_editor=Json::object();
        }

        bool apply_menu_edit(const std::string& cmd) {
            Item* i=focused();
            if (!i || !i->editable() || !i->enabled) return true;
            SDL_Event e{};e.type=SDL_EVENT_KEY_DOWN;e.key.mod=SDL_KMOD_CTRL;
            if (cmd=="copy") e.key.key=SDLK_C;
            else if (cmd=="cut") e.key.key=SDLK_X;
            else if (cmd=="paste") e.key.key=SDLK_V;
            else if (cmd=="select-all") e.key.key=SDLK_A;
            else if (cmd=="undo") e.key.key=SDLK_Z;
            else if (cmd=="redo") { e.key.key=SDLK_Z; e.key.mod|=SDL_KMOD_SHIFT; }
            else if (cmd=="find") e.key.key=SDLK_F;
            else if (cmd=="delete") { e.key.key=SDLK_DELETE;e.key.mod=SDL_KMOD_NONE; }
            else if (cmd=="delete-previous" || cmd=="delete-next") {
                if (i->read_only || inputs_locked || i->document_count) return true;
                bool after=cmd=="delete-next";
                if (anchor==caret) {
                    auto step=[&](size_t at){return adjacent_grapheme(*i,at,after);};
                    auto category=[&](size_t at) {
                        if ((!after && at==0) || (after && at>=i->value.size())) return -1;
                        unsigned char c=i->value[after?at:step(at)];
                        return SDL_isspace(c)?0:(c>=128 || SDL_isalnum(c) || c=='_')?1:2;
                    };
                    while (category(anchor)==0) anchor=step(anchor);
                    int cls=category(anchor);
                    while (cls>=0 && cls==category(anchor)) anchor=step(anchor);
                }
                return replace_selection(*i,"");
            } else return true;
            bool redraw=false;
            return event(e,redraw);
        }

        bool guard_window_close=false, allow_window_close=false;
        bool chrome_watch=false, chrome_client=false, chrome_hit=false, prior_bordered=true, report_chrome=false;
        std::string prior_title;
        SDL_WindowFlags reported_flags=0;

        static SDL_HitTestResult SDLCALL window_hit(SDL_Window* window, const SDL_Point* point, void* context) {
            const auto& view=*static_cast<View*>(context);
            if (view.modal) return SDL_HITTEST_NORMAL;
            float x=float(point->x),y=float(point->y);
            for (auto it=view.items.rbegin(); it!=view.items.rend(); ++it) {
                if ((it->clip && !it->clip->contains(x,y)) || x<it->x || y<it->y || x>=it->x+it->w || y>=it->y+it->h) continue;
                const std::string& code=it->interaction;
                if (code=="window-drag") return SDL_HITTEST_DRAGGABLE;
                if (code.rfind("window-edge-",0)==0) {
                    if (SDL_GetWindowFlags(window)&(SDL_WINDOW_MAXIMIZED|SDL_WINDOW_FULLSCREEN)) return SDL_HITTEST_NORMAL;
                    if (code=="window-edge-top") return SDL_HITTEST_RESIZE_TOP;
                    if (code=="window-edge-bottom") return SDL_HITTEST_RESIZE_BOTTOM;
                    if (code=="window-edge-left") return SDL_HITTEST_RESIZE_LEFT;
                    if (code=="window-edge-right") return SDL_HITTEST_RESIZE_RIGHT;
                    if (code=="window-edge-tl") return SDL_HITTEST_RESIZE_TOPLEFT;
                    if (code=="window-edge-tr") return SDL_HITTEST_RESIZE_TOPRIGHT;
                    if (code=="window-edge-bl") return SDL_HITTEST_RESIZE_BOTTOMLEFT;
                    if (code=="window-edge-br") return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
                }
                if (it->focusable() || it->interaction=="dismiss") return SDL_HITTEST_NORMAL;
            }
            return SDL_HITTEST_NORMAL;
        }

        void set_chrome(bool watch, bool client) {
            if (!sdl_window || (watch==chrome_watch && client==chrome_client)) return;
            if (watch && !chrome_watch) {
                prior_bordered=!(SDL_GetWindowFlags(sdl_window)&SDL_WINDOW_BORDERLESS);
                prior_title=SDL_GetWindowTitle(sdl_window);
            }
            if (chrome_client && !client) SDL_SetWindowHitTest(sdl_window,nullptr,nullptr);
            chrome_watch=watch;chrome_client=client;report_chrome=watch;chrome_hit=false;
            SDL_SetWindowBordered(sdl_window,client ? false : prior_bordered);
            if (client) chrome_hit=SDL_SetWindowHitTest(sdl_window,window_hit,this);
            if (!watch && !prior_title.empty()) SDL_SetWindowTitle(sdl_window,prior_title.c_str());
        }

        bool send_chrome_state() {
            if (!chrome_watch) return true;
            SDL_WindowFlags flags=SDL_GetWindowFlags(sdl_window) &
                (SDL_WINDOW_MAXIMIZED|SDL_WINDOW_FULLSCREEN|SDL_WINDOW_MINIMIZED|SDL_WINDOW_INPUT_FOCUS|SDL_WINDOW_BORDERLESS);
            if (!report_chrome && flags==reported_flags) return true;
            report_chrome=false;reported_flags=flags;
            return request({{"type","windowState"},{"maximized",bool(flags&SDL_WINDOW_MAXIMIZED)},
                {"fullscreen",bool(flags&SDL_WINDOW_FULLSCREEN)},{"minimized",bool(flags&SDL_WINDOW_MINIMIZED)},
                {"focused",bool(flags&SDL_WINDOW_INPUT_FOCUS)},{"borderless",bool(flags&SDL_WINDOW_BORDERLESS)},
                {"hitTest",chrome_hit},{"title",SDL_GetWindowTitle(sdl_window)}});
        }

        bool window_command(const Json& cmd) {
            if (!cmd.is_object() || !cmd.contains("op") || !cmd["op"].is_string()) return false;
            const auto& op=cmd["op"];
            SDL_WindowFlags flags=SDL_GetWindowFlags(sdl_window);
            if (op=="maximize") SDL_MaximizeWindow(sdl_window);
            else if (op=="restore") {
                if (flags&SDL_WINDOW_FULLSCREEN) SDL_SetWindowFullscreen(sdl_window,false);
                SDL_RestoreWindow(sdl_window);
            }
            else if (op=="toggleZoom") {
                if (flags&SDL_WINDOW_MAXIMIZED) SDL_RestoreWindow(sdl_window);
                else SDL_MaximizeWindow(sdl_window);
            }
            else if (op=="fullscreen") SDL_SetWindowFullscreen(sdl_window,!(flags&SDL_WINDOW_FULLSCREEN));
            else if (op=="minimize") SDL_MinimizeWindow(sdl_window);
            else if (op=="raise") SDL_RaiseWindow(sdl_window);
            else if (op=="title" && cmd.contains("value") && cmd["value"].is_string()) {
                const auto& title=cmd["value"].get_ref<const std::string&>();
                if (title.size()>1024) return false;
                SDL_SetWindowTitle(sdl_window,title.c_str());
            }
            else if (op=="close") {
                allow_window_close=true;
                SDL_Event event{};event.type=SDL_EVENT_WINDOW_CLOSE_REQUESTED;event.window.windowID=SDL_GetWindowID(sdl_window);
                SDL_PushEvent(&event);
            } else return false;
            report_chrome=true;
            return true;
        }

        bool wants_component_fonts = false, watches_motion = false;
        Uint64 motion_epoch_ns = SDL_GetTicksNS();
        Uint64 wake_at_ms = 0;
        Uint64 caret_wake_ms = 0;
        bool caret_visible = true;
        float pointer_x = 0, pointer_y = 0, drag_left = 0, drag_top = 0;
        SDL_Keycode armed_key = SDLK_UNKNOWN;
        size_t caret = 0, anchor = 0;
        DocumentCache documents;
        float scroll_x = 0;
        std::optional<float> caret_affinity;
        bool selection_fits = false;
        float stable_selection_left = 1, stable_selection_right = 0;
        bool preview_armed = false;
        std::optional<Json> edge_motion;
        std::optional<LocalSelection> preview;
        std::vector<Item> items;
        std::vector<ScrollPane> panes;
        // A virtualized editor keeps its input target, selection and local value while unmounted.
        // Only one control owns keyboard focus. Other draft values live in the pane's draft batch.
        std::optional<Item> parked;
        std::map<std::string, std::pair<std::string, std::string>> unmounted_drafts;
        bool batch_drafts = false, inputs_locked = false;
        std::map<std::string, std::vector<std::pair<size_t, float>>> input_stops;
        void* workspace_module = nullptr;
        void* workspace = nullptr;
        bool (*workspace_step)(void*, const Json*, Json*, decltype(items)*, decltype(panes)*, Item*, size_t) = nullptr;
        bool (*surface_take)(void*, const Surface*, Command*) = nullptr;
        void (*surface_finish)(void*, bool) = nullptr;
        Uint32 surface_wake = 0;
        Uint64 revision = 0;
        void (*workspace_close)(void*) = nullptr;

        ~View()
        {
            if (chrome_hit && sdl_window) SDL_SetWindowHitTest(sdl_window,nullptr,nullptr);
#ifdef GOO_LIVE_ANNOUNCEMENTS
            goo_live_stop(live_channel);
#endif
            if (workspace_close && workspace) workspace_close(workspace);
            if (workspace_module) dlclose(workspace_module);
        }

        Item* focused()
        {
            for (Item& i : items)
                if (!focus.empty() && i.id == focus && i.focusable())
                    return &i;
            return parked && parked->id == focus ? &*parked : nullptr;
        }

        ScrollPane* find_pane(const std::string& id)
        {
            for (auto& pane : panes)
                if (pane.id == id) return &pane;
            return nullptr;
        }

        bool open_source(const char* route = nullptr)
        {
            if (const char* path = getenv("GOO_WINDOW_DRIVER"))
            {
                workspace_module = dlopen(path, RTLD_NOW | RTLD_LOCAL);
                if (!workspace_module)
                {
                    fprintf(stderr, "Goo window driver: %s\n", dlerror());
                    return false;
                }
                typedef void* (*Open)(int, size_t, size_t, Uint32);
                Open open_workspace = reinterpret_cast<Open>(dlsym(workspace_module, "goo_window_open"));
                workspace_step = reinterpret_cast<decltype(workspace_step)>(dlsym(workspace_module, "goo_window_step"));
                workspace_close = reinterpret_cast<decltype(workspace_close)>(dlsym(workspace_module, "goo_window_close"));
                if (!open_workspace || !workspace_step || !workspace_close) return false;
                if (getenv("PETAFAB_LIVE"))
                {
                    surface_wake = SDL_RegisterEvents(1);
                    surface_take = reinterpret_cast<decltype(surface_take)>(dlsym(workspace_module, "goo_surface_take"));
                    surface_finish = reinterpret_cast<decltype(surface_finish)>(dlsym(workspace_module, "goo_surface_finish"));
                    if (!surface_wake || !surface_take || !surface_finish) return false;
                }
                constexpr int version = NLOHMANN_JSON_VERSION_MAJOR * 10000 + NLOHMANN_JSON_VERSION_MINOR * 100 + NLOHMANN_JSON_VERSION_PATCH;
                if (route)
                {
                    typedef void* (*OpenAt)(int, size_t, size_t, Uint32, const char*);
                    OpenAt open_at = reinterpret_cast<OpenAt>(dlsym(workspace_module, "goo_window_open_at"));
                    if (!open_at) { fprintf(stderr, "The window driver has no route entry point.\n"); return false; }
                    workspace = open_at(version, sizeof(Json), sizeof(Item), surface_wake, route);
                }
                else workspace = open_workspace(version, sizeof(Json), sizeof(Item), surface_wake);
                return workspace != nullptr;
            }
            return false;
        }

        static bool web_url(const std::string& url)
        {
            const size_t scheme = url.starts_with("https://") ? 8 : url.starts_with("http://") ? 7 : 0;
            if (!scheme || url.size() <= scheme || url.find_first_of("/?#", scheme) == scheme)
                return false;
            return std::none_of(url.begin(), url.end(), [](unsigned char c) {
                return c <= 0x20 || c == 0x7f || c == '\\';
            });
        }

        bool flush_preview()
        {
            const auto local = std::move(*preview);
            preview.reset();
            preview_armed = false;
            return prepare({{"type","drag"},{"phase","move"},{"id",local.owner},
                                 {"x",local.last_x-drag_left},{"y",local.last_y-drag_top},
                                 {"dx",local.last_x-pointer_x},{"dy",local.last_y-pointer_y}});
        }

        bool request(Json msg, bool* repaint = nullptr)
        {
            preview_armed = false;
            if (preview)
            {
                if (repaint) *repaint = true;
                // Release carries its own absolute endpoint. Every other operation must
                // observe the most recent selection before it changes or reads the scene.
                if (msg["type"] == "drag" && msg.value("phase", "") == "end" && msg["id"] == preview->owner)
                    preview.reset();
                else if (!flush_preview()) return false;
            }
            if (edge_motion)
            {
                Json move = std::move(*edge_motion);
                edge_motion.reset();
                if (msg["type"] == "tick")
                    msg["edgeMotion"] = std::move(move);
                else if (msg["type"] != "drag" || msg["id"] != move["id"] || msg["phase"] == "begin")
                {
                    // A copy or navigation must observe the last sampled position. Moves
                    // and releases on the same owner already carry a newer absolute point.
                    if (!prepare(std::move(move), repaint)) return false;
                }
            }
            return prepare(std::move(msg), repaint);
        }

        bool prepare(Json msg, bool* repaint = nullptr)
        {
            if (page_trace && msg["type"] == "scroll")
            {
                page_trace->request = petafab_perf::monotonic_ns();
                page_trace->offset = msg["offset"].get<int>();
            }
            if ((msg["type"] == "scroll" || msg["type"] == "viewport") && !panes.empty())
                if (const auto* active = focused(); active && active->editable() && !active->pane.empty())
                    msg["focus"] = active->id;
            if (batch_drafts)
            {
                for (const auto& [id, draft] : unmounted_drafts)
                    msg["drafts"][id] = draft.second;
                for (const Item& i : items)
                    if (i.dirty)
                        msg["drafts"][i.id] = i.value;
                if (parked && parked->dirty)
                    msg["drafts"][parked->id] = parked->value;
            }
            if (app_menu_enabled && app_menu_saved && (msg["type"]=="appMenu" ||
                (msg["type"]=="activate" && msg.value("id","").rfind("app-menu/open/",0)==0)))
                msg["menuEditor"]=app_menu_editor;
            Json body;
            decltype(items) decoded;
            decltype(panes) next_panes;
            if (page_trace) page_trace->sent = petafab_perf::monotonic_ns();
            if (!workspace_step || !workspace_step(workspace, &msg, &body, &decoded, &next_panes, items.data(), items.size())) return false;
            ++revision;
            if (page_trace) page_trace->received = petafab_perf::monotonic_ns();
            if (!body.is_object())
                return false;
            wants_component_fonts = body.value("requestComponentFonts", false);
            const bool watch_motion = body.value("watchMotionPreference", false);
            if (watch_motion && !watches_motion) motion_epoch_ns = SDL_GetTicksNS();
            watches_motion = watch_motion;
            if (repaint) *repaint = true;
            if ((body.contains("draftBatchVersion") && !body["draftBatchVersion"].is_number_integer()) ||
                (body.contains("draftsApplied") && !body["draftsApplied"].is_boolean()) ||
                (body.contains("inputsLocked") && !body["inputsLocked"].is_boolean()))
                return false;
            const bool supports_drafts = body.value("draftBatchVersion", 0) == 1;
            const bool keep_dirty = msg.contains("drafts") && !body.value("draftsApplied", false);
            inputs_locked = body.value("inputsLocked", false);
            batch_drafts = supports_drafts;
            if (body.contains("error") && body["error"].is_string())
            {
                fprintf(stderr, "Prepared Goo scene: %s\n", body["error"].get_ref<const std::string&>().c_str());
            }
            std::vector<std::string> next_window_keys;
            if (auto keys=body.find("windowKeys"); keys!=body.end()) {
                if (!keys->is_array() || keys->size()>32) return false;
                for (const auto& k:*keys) {
                    if (!k.is_string() || k.get_ref<const std::string&>().size()>40) return false;
                    next_window_keys.emplace_back(k.get_ref<const std::string&>());
                }
            }
            int next_background;
            if (decoded.size() > 8192 || next_panes.size() > 8192 || !color(body, "background", next_background, 0xffffff)) return false;
            std::set<std::string> targets;
            std::map<std::string, int> pane_indices;
            for (ScrollPane& p : next_panes)
            {
                if (!pane_indices.emplace(p.id, int(&p - next_panes.data())).second) return false;
                if (ScrollPane* old = find_pane(p.id)) p.remainder = old->remainder;
            }
            for (Item& item : decoded)
            {
                if (item.focusable() && !targets.insert(item.id).second) return false;
                if (item.shimmer_once) {
                    auto before = std::find_if(items.begin(),items.end(),[&](const Item& old) {
                        return old.shimmer_once && old.id == item.id;
                    });
                    if (before != items.end()) item.shimmer_start_ns=before->shimmer_start_ns;
                }
                if (!item.pane.empty())
                {
                    decltype(pane_indices)::const_iterator pane = pane_indices.find(item.pane);
                    if (pane == pane_indices.end()) return false;
                    const Rect& clip = next_panes[pane->second].rect;
                    item.clip = item.clip ? item.clip->intersect(clip) : clip;
                }
                if (keep_dirty && msg["drafts"].contains(item.id))
                {
                    item.value = msg["drafts"][item.id].get<std::string>();
                    item.dirty = true;
                }
            }
            // Scroll and resize may unmount a row while its record still belongs to this pane.
            // Actions that change the source and removed or disabled controls retire the editor.
            auto* active = focused();
            const bool moving = msg["type"] == "scroll" || msg["type"] == "viewport";
            if (!keep_dirty)
                unmounted_drafts.clear();
            else
            {
                for (const auto& i : items)
                    if (i.dirty && pane_indices.count(i.pane) && !targets.count(i.id))
                        unmounted_drafts[i.id] = {i.pane, i.value};
                for (auto it = unmounted_drafts.begin(); it != unmounted_drafts.end();)
                    if (targets.count(it->first) || !pane_indices.count(it->second.first))
                        it = unmounted_drafts.erase(it);
                    else
                        ++it;
            }
            if (active && active->editable() && moving && pane_indices.count(active->pane) &&
                std::none_of(decoded.begin(), decoded.end(), [&](const Item& i) { return i.id == focus; }))
            {
                if (!parked) parked = std::move(*active);
                if (!keep_dirty) parked->dirty = false;
            }
            else
                parked.reset();
            bool was_modal = modal;
            modal = false;
            observes_input_focus = false; observes_editor = false;
            for (const auto& item : decoded) {
                modal |= item.modal;
                observes_input_focus |= item.observe_input_focus;
                observes_editor |= item.editing_model;
            }
            if (modal && !was_modal) modal_origin = focus;
            panes = std::move(next_panes);
            items = std::move(decoded);
            if (modal && (!focused() || !focused()->modal))
            {
                for (const Item& item : items)
                    if (item.modal && item.tab_entry && item.focusable()) { focus_on(&item); break; }
            }
            else if (!modal && was_modal)
            {
                for (const Item& item : items)
                    if (item.id == modal_origin && item.focusable()) { focus_on(&item); break; }
                modal_origin.clear();
            }
            if (body.contains("focusTarget") && body["focusTarget"].is_string())
            {
                const auto& target = body["focusTarget"].get_ref<const std::string&>();
                if (target.empty() && !modal)
                    focus_on(nullptr);
                else
                    for (const Item& item : items)
                        if (item.id == target && item.focusable() && (!modal || item.modal)) { focus_on(&item); break; }
            }
            if (const Item* item=focused(); item && item->selection_version &&
                (requested_editor!=item->id || requested_version!=item->selection_version)) {
                requested_editor=item->id; requested_version=item->selection_version;
                anchor=size_t(item->selection_anchor); caret=size_t(item->selection_caret);
            }
            window_keys=std::move(next_window_keys);
            ticking = body.contains("tick") && body["tick"] == true;
            int wake_after = 0;
            if (body.contains("wakeAfterMs") && !scroll_integer(body, "wakeAfterMs", wake_after))
                return false;
            wake_at_ms = wake_after ? SDL_GetTicks() + Uint64(wake_after) : 0;
#ifdef GOO_LIVE_ANNOUNCEMENTS
            if (!live_started)
            {
                live_wake=SDL_RegisterEvents(1);
                if (live_wake) live_channel=goo_live_start(wake_accessibility,this);
                live_started = true;
            }
            if (const auto note = body.find("announcement"); live_channel && note != body.end() && note->is_object())
            {
                auto value = note->find("text");
                if (value != note->end() && value->is_string())
                    goo_live_say(live_channel, value->get_ref<const decltype(focus)&>().c_str(), note->value("assertive", false));
            }
#endif
            if (microphone.next_sample && !body.value("captureAudioLevel", false))
                microphone.stop();
            else if (msg["type"] == "activate" && body.contains("startAudioLevel") && body["startAudioLevel"] == msg["id"])
                microphone.start();
            const auto chrome=body.find("windowChrome");
            const bool watch=chrome!=body.end() && chrome->is_object();
            guard_window_close = watch && chrome->value("guardClose",false);
            set_chrome(watch,watch && chrome->value("client",false));
            app_menu_enabled=body.value("appMenuBar",false);
            if ((chrome_watch || (app_menu_enabled && body.value("windowCommand",Json::object()).value("op","")=="close")) && body.contains("windowCommand") &&
                (msg["type"]=="activate" || (msg["type"]=="key" && msg.value("key","")=="Return")) &&
                !window_command(body["windowCommand"])) return false;
            if (body.contains("copyText") && body["copyText"].is_string())
                SDL_SetClipboardText(body["copyText"].get_ref<const std::string&>().c_str());
            if (auto link = body.find("openUrl"); link != body.end() && link->is_string())
            {
                const bool activate = msg["type"] == "activate" ||
                    (msg["type"] == "drag" && msg.value("phase", "") == "end") ||
                    (msg["type"] == "key" && (msg.value("key", "") == "Return" || msg.value("key", "") == "Space"));
                const std::string& url = link->get_ref<const std::string&>();
                if (activate && web_url(url) && !SDL_OpenURL(url.c_str()))
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Open URL: %s", SDL_GetError());
            }
            if (app_menu_saved) {
                bool restore=body.value("restoreAppMenuFocus",false);
                if (restore || !app_menu_enabled || body.value("forgetAppMenuFocus",false)) restore_app_menu(restore);
                if (restore && body.contains("editorCommand") && body["editorCommand"].is_string() &&
                    (msg["type"]=="activate" || (msg["type"]=="key" && msg.value("key","")=="Return")))
                    return apply_menu_edit(body["editorCommand"].get<std::string>());
            }
            background = next_background >= 0 ? next_background : 0xffffff;
            if (const auto* item = focused(); item && item->editable())
            {
                caret = std::min(caret, item->value.size());
                anchor = std::min(anchor, item->value.size());
            }
            else
            {
                if (!item)
                    focus.clear();
                clear_text_state();
            }
#ifdef GOO_LIVE_ANNOUNCEMENTS
            sync_accessibility();
#endif
            return true;
        }

        bool resize(SDL_Window* win)
        {
            int w, h;
            if (!SDL_GetWindowSize(win, &w, &h))
                return false;
            const float density = SDL_GetWindowPixelDensity(win);
            const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(win));
            const float rate = mode && mode->refresh_rate > 0 ? mode->refresh_rate : 0;
            if (w < 1 || h < 1 || (width == w && height == h && density == pixel_density && refresh_hz == rate))
                return true;
            width = w;
            height = h;
            pixel_density = density;
            refresh_hz = rate;
            return request({ { "type", "viewport" }, { "width", w }, { "height", h },
                             { "pixelDensity", density }, { "refreshHz", rate }, { "componentFontVersion", 1 } });
        }
        void clear_text_state()
        {
            caret = anchor = 0;
            scroll_x = 0;
            caret_affinity.reset();
            preedit.clear();
        }
        void focus_on(const Item* i)
        {
            if (!i || focus != i->id)
            {
                ++revision;
                clear_text_state();
                armed_space.clear();
                if (parked && parked->dirty)
                    unmounted_drafts[parked->id] = {parked->pane, parked->value};
                parked.reset();
                focus = i ? i->id : "";
                if (i && i->editable() && !(i->kind == "textarea" && i->style == "base"))
                    caret = anchor = i->value.size();
#ifdef GOO_LIVE_ANNOUNCEMENTS
                sync_accessibility();
#endif
            }
        }
        bool tab_stop(const Item& item) const
        {
            if (!item.tab_entry || item.kind == "combo-option") return false;
            if (item.kind != "radio" || item.value == "true") return true;
            const Item* first = nullptr;
            for (const Item& peer : items)
                if (peer.kind == "radio" && peer.group == item.group && peer.focusable())
                {
                    if (peer.value == "true") return false;
                    if (!first) first = &peer;
                }
            return first == &item;
        }

        bool move_radio(Item& item, int direction)
        {
            int pos = int(&item - items.data()), count = int(items.size());
            for (int n = 0; n < count; ++n)
            {
                pos = (pos + direction + count) % count;
                Item& peer = items[pos];
                if (peer.kind != "radio" || peer.group != item.group || !peer.focusable()) continue;
                focus_on(&peer);
                return peer.value == "true" || request({{"type", "activate"}, {"id", peer.id}});
            }
            return true;
        }

        bool combo_action(const Item& item, const char* action)
        {
            return request({{"type", "combo"}, {"id", item.id}, {"action", action}});
        }

        bool tab(bool backwards, bool members = false)
        {
            int count = int(items.size());
            int index = backwards ? 0 : count - 1;
            const Item* current = focused();
            if (current && !parked) index = int(current - items.data());
            for (int n = 0; n < count; ++n) {
                index = (index + (backwards ? count - 1 : 1)) % count;
                const Item& next = items[index];
                if (!next.focusable() || (modal && !next.modal) || (members && next.kind != "member") || !tab_stop(next)) continue;
                if (current && !current->tab_entry && !current->group.empty() && next.kind == current->kind && next.group == current->group) continue;
                if (next.clip) {
                    Rect visible = next.clip->intersect({next.x, next.y, next.w, next.h});
                    if (!visible.w || !visible.h) continue;
                }
                const bool notify = next.notify_tab_focus && focus != next.id;
                focus_on(&next);
                return !notify || request({{"type", "focus"}, {"id", next.id}});
            }
            return true;
        }

        bool input_changed(Item& i)
        {
            if (!batch_drafts || i.live)
                return request({ { "type", "input" }, { "id", i.id }, { "value", i.value } });
            ++revision;
            i.dirty = true;
            if (perf)
                ++perf->local_changes;
            return true;
        }

        bool set_input(Item& i, std::string value)
        {
            if (inputs_locked || i.value == value)
                return true;
            i.value = std::move(value);
#ifdef GOO_LIVE_ANNOUNCEMENTS
            if (i.boolean_input() && batch_drafts && !i.live) sync_accessibility();
#endif
            return input_changed(i);
        }

        bool report_editor_selection() {
            if (!observes_editor && reported_editor.empty()) return true;
            const Item* item=focused();
            if (!item || !item->editing_model) { reported_editor.clear(); return true; }
            if (reported_editor==item->id && reported_caret==caret && reported_anchor==anchor) return true;
            reported_editor=item->id; reported_caret=caret; reported_anchor=anchor;
            return request({{"type","editor-selection"},{"id",item->id},{"anchor",anchor},{"caret",caret}});
        }

        bool report_input_focus(bool lost)
        {
            if (!observes_input_focus && reported_input.empty()) return true;
            const auto* item = lost ? nullptr : focused();
            if (item && item->observe_input_focus) {
                if (reported_input == item->id) return true;
                reported_input = item->id;
            } else {
                if (reported_input.empty()) return true;
                reported_input.clear();
            }
            return request({{"type","input-focus"},{"id",reported_input}});
        }

        bool replace_selection(Item& i, const std::string& data)
        {
            if (inputs_locked || i.read_only)
                return true;
            caret_affinity.reset();
            size_t lo = std::min(anchor, caret), hi = std::max(anchor, caret);
            if (i.multiline() && data.find('\r') != std::string::npos) {
                std::string normalized;
                for (size_t n=0; n<data.size(); ++n) {
                    if (data[n]=='\r' && n+1<data.size() && data[n+1]=='\n') continue;
                    normalized.push_back(data[n]=='\r' ? '\n' : data[n]);
                }
                return replace_selection(i,normalized);
            }
            if (i.stream_edits && (i.document_count || i.value.size()-(hi-lo)+data.size()>65536)) {
                // Publishing the final piece commits one edit. Coordinate packets refer to the
                // same prepared viewport even while the host re-prepares between responses.
                const std::string id=i.id;
                const int row=i.document_row;
                size_t at=0;
                do {
                    size_t end=std::min(data.size(),at+32768);
                    while (end<data.size() && (static_cast<unsigned char>(data[end])&0xc0)==0x80) --end;
                    if (!request({{"type","document-edit"},{"id",id},{"windowRow",row},{"begin",lo},{"end",hi},
                                  {"anchor",anchor},{"caret",caret},{"first",!at},{"last",end==data.size()},{"text",data.substr(at,end-at)}})) return false;
                    at=end;
                } while (at<data.size());
                return true;
            }
            if (i.otp_cells && !data.empty()) {
                if (data.size() > 65536 || i.value.size() >= size_t(i.otp_cells)) return true;
                std::string result = i.value;
                for (char c : normalize_mask_input(data, true)) {
                    if (c >= '0' && c <= '9') result.push_back(c);
                    if (result.size() == size_t(i.otp_cells)) break;
                }
                if (result == i.value) return true;
                i.value = std::move(result);
                caret = anchor = i.value.size();
                preedit.clear();
                return input_changed(i);
            }
            if (!i.input_pattern.empty() || i.input_fraction >= 0)
            {
                if (data.size() > 65536) return true;
                const bool numeric = i.input_fraction >= 0;
                const std::string inserted = normalize_mask_input(data, numeric);
                if (i.value.size() - (hi-lo) + inserted.size() > 65536) return true;
                std::string pending = i.value, formatted;
                pending.replace(lo, hi-lo, inserted);
                size_t mapped;
                const bool valid = numeric ? mask_number(pending, lo+inserted.size(), i.input_fraction, formatted, mapped) :
                                             mask_pattern(i.input_pattern, pending, lo+inserted.size(), formatted, mapped);
                if (!valid || formatted.size() > 65536) return true;
                caret = anchor = mapped;
                preedit.clear();
                if (formatted == i.value) return true;
                i.value = std::move(formatted);
                return input_changed(i);
            }
            for (const auto& span:i.annotations) if (span.token) {
                if (lo==hi && lo>size_t(span.begin) && lo<size_t(span.end)) { lo=hi=size_t(span.end); break; }
                if (lo<size_t(span.end) && hi>size_t(span.begin)) {
                    lo=std::min(lo,size_t(span.begin)); hi=std::max(hi,size_t(span.end));
                }
            }
            if (i.value.size() - (hi - lo) + data.size() > 65536 || (!i.multiline() && data.find_first_of("\r\n") != std::string::npos))
                return true;
            caret = anchor = lo + data.size();
            preedit.clear();
            if (!i.value.compare(lo, hi - lo, data))
                return true;
            i.value.replace(lo, hi - lo, data);
            if (i.editing_model) {
                reported_editor=i.id; reported_caret=caret; reported_anchor=anchor;
                return request({{"type","input"},{"id",i.id},{"value",i.value},{"anchor",anchor},{"caret",caret},
                                {"editBegin",lo},{"editEnd",hi}});
            }
            return input_changed(i);
        }

        Item* hit(float x, float y)
        {
            for (auto it = items.rbegin(); it != items.rend(); ++it)
                if ((it->focusable() || it->observe_hover || it->interaction == "hover") && (!modal || it->modal || it->interaction == "dismiss") && (!it->clip || it->clip->contains(x, y)) &&
                    it->hit_bounds(x, y))
                    return &*it;
            return nullptr;
        }

        // Only batch vertical notches with the same input source and hit point. Stop as
        // soon as the target reaches an edge: the next notch may belong to a parent.
        static double wheel_target(const SDL_MouseWheelEvent& first, double notches, double position, int limit, int step, bool batch)
        {
            position = SDL_clamp(position + notches * step, 0.0, double(limit));
            if (!batch || first.x != 0) return position;
            for (int n = 0; n < 255 && position > 0 && position < limit; ++n)
            {
                SDL_Event next;
                if (SDL_PeepEvents(&next, 1, SDL_PEEKEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) != 1 || next.type != SDL_EVENT_MOUSE_WHEEL) break;
                const SDL_MouseWheelEvent& w = next.wheel;
                if (w.windowID != first.windowID || w.which != first.which || w.direction != first.direction ||
                    w.mouse_x != first.mouse_x || w.mouse_y != first.mouse_y || w.x != 0 || !std::isfinite(w.y) || !w.y ||
                    (w.y > 0) != (first.y > 0)) break;
                if (SDL_PeepEvents(&next, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) != 1) break;
                const double delta = w.direction == SDL_MOUSEWHEEL_FLIPPED ? w.y : -w.y;
                position = SDL_clamp(position + delta * step, 0.0, double(limit));
            }
            return position;
        }

        bool scroll_to(ScrollPane& pane, double target, bool& redraw)
        {
            const int offset = int(std::lround(target));
            pane.remainder = target - offset;
            if (offset == pane.offset) return true;
            const uint64 start = perf ? SDL_GetTicksNS() : 0;
            if (!request({{"type", "scroll"}, {"id", pane.id}, {"offset", offset}})) return false;
            if (perf) perf->scroll_dispatch.add(SDL_GetTicksNS() - start);
            redraw = true;
            return true;
        }

        size_t adjacent_grapheme(const Item& item,size_t byte,bool forward) const {
#ifdef GOO_BIDI
            if (item.shaped_text) {
                utf8proc_int32_t prior=0,cp=0,state=0;
                size_t last=0;
                for (size_t at=0;at<item.value.size();) {
                    auto len=utf8proc_iterate(reinterpret_cast<const uint8_t*>(item.value.data()+at),item.value.size()-at,&cp);
                    if (len<=0) {len=1;cp=0xfffd;}
                    if (!at || utf8proc_grapheme_break_stateful(prior,cp,&state)) {
                        if (forward && at>byte) return at;
                        if (!forward && at>=byte) return last;
                        last=at;
                    }
                    prior=cp;at+=len;
                }
                return forward ? item.value.size() : last;
            }
#endif
            return forward ? next(item.value,byte) : previous(item.value,byte);
        }
        size_t visual_step(const Item& item,bool right,bool collapse) {
            const auto it=input_stops.find(item.id);
            if (!item.shaped_text || it==input_stops.end())
                return collapse ? (right ? std::max(anchor,caret) : std::min(anchor,caret)) : adjacent_grapheme(item,caret,right);
            const auto& stops=it->second;
            auto from=stops.end();
            if (collapse) {
                for (auto stop=stops.begin();stop!=stops.end();++stop) {
                    if (stop->first!=caret && stop->first!=anchor) continue;
                    if (from==stops.end() || right) from=stop;
                }
                if (from!=stops.end()) {caret_affinity=from->second;return from->first;}
            }
            for (auto stop=stops.begin();stop!=stops.end();++stop) {
                if (stop->first!=caret) continue;
                if (from==stops.end() || (caret_affinity && std::abs(stop->second-*caret_affinity)<std::abs(from->second-*caret_affinity))) from=stop;
            }
            auto move=[&](auto stop){caret_affinity=stop->second;return stop->first;};
            if (from==stops.end()) return adjacent_grapheme(item,caret,right!=item.rtl);
            const float start=from->second;
            if (right) {
                for (++from;from!=stops.end();++from) if (from->second>start+.01f) return move(from);
            } else {
                while (from!=stops.begin()) {--from;if (from->second<start-.01f) return move(from);}
            }
            return caret;
        }
        void point_caret(const Item& i, float x, float y, bool extend)
        {
            if (i.kind == "otp-input") {
                caret = anchor = i.value.size();
                return;
            }
            if (i.multiline()) {
                DocumentLayout* doc=documents.find(i.id.c_str());
                if (!doc || !doc->count) return;
                int row=SDL_clamp(int(SDL_floorf((y-doc->y)/doc->pitch))+doc->first,0,doc->count-1);
                caret=SDL_min(i.value.size(),size_t(doc->nearest(row,x-doc->x)));
                for (const auto& span:i.annotations) if (span.token && caret>size_t(span.begin) && caret<size_t(span.end)) {
                    caret=(2*caret<size_t(span.begin+span.end)) ? size_t(span.begin) : size_t(span.end); break;
                }
                if (!extend) anchor=caret;
                doc->desired_x=-1;
                return;
            }
            auto it = input_stops.find(i.id);
            if (it == input_stops.end() || it->second.empty())
                return;
            auto nearest = std::min_element(it->second.begin(), it->second.end(), [&](const auto& a, const auto& b) {
                return std::abs(a.second - x) < std::abs(b.second - x);
            });
            if (i.shaped_text) caret_affinity=nearest->second;
            caret = std::min(i.value.size(), nearest->first);
            if (!extend)
                anchor = caret;
        }

        bool inside_preview(const Item& item, float x, float y) const
        {
            return item.selection_line && item.selection_line->area.contains(x - drag_left, y - drag_top) &&
                   x >= 0 && y >= 0 && x < width && y < height &&
                   (!item.clip || item.clip->contains(x, y));
        }

        bool preview_move(const Item& item, float x, float y, bool& redraw)
        {
            if (!preview_armed || !inside_preview(item,x,y) || !latest_motion(item,x,y)) return false;
            const auto& line = *item.selection_line;
            if (!preview)
            {
                size_t before = items.size();
                for (size_t n=0; n<items.size(); ++n)
                {
                    const auto& target = items[n];
                    if (target.id == line.highlight) return false;
                    if (target.id == line.before)
                    {
                        if (before != items.size() || target.kind != "text" || target.pane != item.pane ||
                            target.action || !target.interaction.empty()) return false;
                        before = n;
                    }
                }
                if (before == items.size()) return false;
                const Rect viewport{0,0,float(width),float(height)};
                const Rect clip = item.clip ? viewport.intersect(*item.clip) : viewport;
                preview = LocalSelection{item.id, before, x, y, {}, clip, line.fill};
            }
            const float px = x - drag_left;
            auto stop = std::lower_bound(line.stops.begin(),line.stops.end(),px);
            if (stop == line.stops.end() || (stop != line.stops.begin() && px - stop[-1] < *stop - px)) --stop;
            const float a = line.stops[line.anchor], b = *stop;
            const Rect bounds{drag_left + std::min(a,b),drag_top + line.top,std::abs(a-b),line.height};
            redraw |= bounds.x != preview->bounds.x || bounds.w != preview->bounds.w;
            preview->bounds = bounds;
            preview->last_x = x;
            preview->last_y = y;
            return true;
        }

        bool latest_motion(const Item& item, float x, float y)
        {
            if (item.interaction == "drag")
            {
                if (!item.latest_drag || (preview_armed && item.selection_line && !inside_preview(item,x,y))) return false;
                // The host arms its timer on entering an edge. Once armed, only the
                // latest pointer controls its velocity. Exits are delivered in order.
                const float local_y = y - drag_top;
                if (item.drag_bottom_edge > 0 && local_y > item.h - item.drag_bottom_edge)
                    return item.active_drag_edge == 1;
                if (item.drag_top_edge > 0 && local_y < item.drag_top_edge)
                    return item.active_drag_edge == -1;
                return item.active_drag_edge == 0;
            }
            if (item.maximum) return batch_drafts && !item.live;
            if (!item.editable() || !preedit.empty()) return false;
            if (selection_fits) return true;
            if (item.multiline())
            {
                // A wrap boundary on the last visible row can reveal the next row.
                const DocumentLayout* doc = documents.find(item.id.c_str());
                return doc && y >= doc->y && y < doc->y + (doc->visible - 1) * doc->pitch;
            }
            return x >= stable_selection_left && x <= stable_selection_right;
        }

        bool drag_event(const Item& item, const char* phase, float x, float y, bool* repaint = nullptr)
        {
            Json move = {{"type","drag"},{"id",item.id},{"phase",phase},{"x",x-drag_left},{"y",y-drag_top},
                         {"dx",x-pointer_x},{"dy",y-pointer_y}};
            if (item.edge_motion_on_tick && item.active_drag_edge && wake_at_ms &&
                move["phase"] == "move" && latest_motion(item, x, y))
            {
                edge_motion = std::move(move);
                return true;
            }
            return request(std::move(move),repaint);
        }

        bool hover_event(float x, float y, bool& redraw)
        {
            Item* target = hit(x, y);
            if (target && target->pick_under_pointer) {
                // Inspect only underlying paint. A boundary crossing is one event even
                // if a mouse sends hundreds of samples over the same element.
                std::string picked;
                const auto end=items.begin()+(target-items.data());
                for (auto it=std::make_reverse_iterator(end);it!=items.rend();++it) {
                    if (it->clip && !it->clip->contains(x,y)) continue;
                    if (x>=it->x && x<it->x+it->w && y>=it->y && y<it->y+it->h) {picked=it->id;break;}
                }
                if (picked_paint==picked) return true;
                picked_paint=picked;redraw=true;
                return request({{"type","pick-hover"},{"id",target->id},{"under",picked}});
            }
            if (!picked_paint.empty()) {
                picked_paint.clear();
                for (const auto& item:items) if (item.pick_under_pointer) {
                    redraw=true;
                    return request({{"type","pick-hover"},{"id",item.id},{"under",""}});
                }
            }
            std::string next = target && (target->observe_hover || target->interaction == "hover") ? target->id : "";
            if (next == hover) return true;
            if (!hover.empty() && !request({{"type","hover"},{"id",hover},{"inside",false}})) return false;
            hover.clear();
            target = hit(x,y);
            if (target && (target->observe_hover || target->interaction == "hover"))
            {
                hover = target->id;
                if (!request({{"type","hover"},{"id",hover},{"inside",true},{"x",x-target->x},{"y",y-target->y}})) return false;
            }
            redraw = true;
            return true;
        }

        bool primary_action(Item& i)
        {
            if (i.kind=="combobox") return combo_action(i,"open");
            if (i.kind=="radio" && i.value=="true") return true;
            if (i.boolean_input()) return set_input(i,i.value=="true" ? "false" : "true");
            return request({{"type","activate"},{"id",i.id}});
        }

        bool operate(Command cmd)
        {
            if (cmd.index >= items.size()) return false;
            Item& item = items[cmd.index];
            switch (cmd.op)
            {
                case Command::Focus:
                    focus_on(&item);
                    return !item.notify_tab_focus || request({{"type","focus"},{"id",item.id}});
                case Command::Activate: return primary_action(item);
                case Command::Dismiss: return request({{"type","dismiss"},{"id",item.id},{"focus",focus}});
                case Command::Input:
                    if (!item.editable()) return set_input(item,cmd.value);
                    focus_on(&item);
                    anchor = 0;
                    caret = item.value.size();
                    return replace_selection(item,cmd.value);
                case Command::Replace: return replace_selection(item,cmd.value);
                default: return false;
            }
        }

        bool event(const SDL_Event& e, bool& redraw, bool batch_wheel = false)
        {
            if (!surface_wake) return local_event(e,redraw,batch_wheel);
            if (e.type == surface_wake)
            {
                Surface view{items.data(),items.size(),focus.c_str(),anchor,caret,width,height,revision,modal,inputs_locked,!preedit.empty()};
                Command command{};
                if (!surface_take(workspace,&view,&command)) return true;
                bool ok = operate(command) && report_input_focus(false) && report_editor_selection();
                ++revision;
                redraw = true;
                surface_finish(workspace,ok);
                return ok;
            }
            size_t a = anchor, c = caret;
            bool changed = false;
            bool ok = local_event(e,changed,batch_wheel);
            if (changed || a != anchor || c != caret) ++revision;
            redraw |= changed;
            return ok;
        }

        bool local_event(const SDL_Event& e, bool& redraw, bool batch_wheel)
        {
#ifdef GOO_LIVE_ANNOUNCEMENTS
            if (live_channel && e.type==live_wake) return handle_accessibility(redraw);
            if (e.type==SDL_EVENT_WINDOW_FOCUS_LOST || e.type==SDL_EVENT_WINDOW_FOCUS_GAINED) sync_accessibility();
#endif
            if (preview && (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_KEY_DOWN ||
                            e.type == SDL_EVENT_MOUSE_WHEEL || e.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                            e.type == SDL_EVENT_WINDOW_MOUSE_LEAVE))
            {
                if (!flush_preview()) return false;
                redraw = true;
            }
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && (e.button.button == SDL_BUTTON_LEFT || e.button.button == SDL_BUTTON_RIGHT))
            {
                if (keyboard_focus_ring) {
                    keyboard_focus_ring = false;
                    redraw = true;
                }
                // Nonmodal popovers can dismiss and deliver the same press to
                // the surface behind them. A press on the opener only closes it.
                if (auto* backdrop = hit(e.button.x, e.button.y); backdrop && !backdrop->dismiss_through.empty()) {
                    const std::string opener = backdrop->dismiss_through;
                    if (!request({{"type","dismiss"},{"id",backdrop->id},{"focus",focus}})) return false;
                    redraw = true;
                    if (auto* next = hit(e.button.x, e.button.y); next && next->id == opener) return true;
                }
            }
            if (e.type == SDL_EVENT_MOUSE_WHEEL)
            {
                // Dual-axis native lists publish a second scroll pane over the same bounds.
                // Lock a diagonal gesture to its dominant axis, as the upstream list does.
                if (std::isfinite(e.wheel.x) && e.wheel.x && std::abs(e.wheel.x) > std::abs(e.wheel.y)) {
                    if (Item* hit_item=hit(e.wheel.mouse_x,e.wheel.mouse_y); hit_item && hit_item->document_no_wrap) {
                        if (DocumentLayout* doc=documents.find(hit_item->id.c_str()); doc && doc->max_horizontal>0) {
                            float dx=e.wheel.direction==SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.x : e.wheel.x;
                            doc->horizontal_scroll=SDL_clamp(doc->horizontal_scroll+dx*32,0.f,doc->max_horizontal);
                            redraw=true; return true;
                        }
                    }
                    for (auto it = panes.rbegin(); it != panes.rend(); ++it) {
                        if (!it->horizontal || (modal && !it->modal) || !it->rect.contains(e.wheel.mouse_x, e.wheel.mouse_y)) continue;
                        const double dx = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.x : e.wheel.x;
                        const double target = it->offset + it->remainder + dx * it->step;
                        return scroll_to(*it, SDL_clamp(target, 0.0, double(it->maximum)), redraw);
                    }
                }
                double notches = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? e.wheel.y : -e.wheel.y;
                if (!std::isfinite(notches) || !notches) return true;
                Item* item = hit(e.wheel.mouse_x, e.wheel.mouse_y);
                if (item && item->document_count && std::isfinite(notches) && notches) {
                    redraw=true;
                    return request({{"type","document-scroll"},{"id",item->id},{"rows",int(std::copysign(std::max(1.,std::abs(notches)*3.),notches))}});
                }
                if (item && item->multiline()) {
                    DocumentLayout* doc = documents.find(item->id.c_str());
                    if (doc) {
                        int limit = SDL_max(0, doc->count - doc->visible);
                        double position = doc->first + doc->wheel_remainder;
                        if ((notches > 0 && position < limit) || (notches < 0 && position > 0)) {
                            double target = wheel_target(e.wheel, notches, position, limit, 3, batch_wheel);
                            int next = int(SDL_round(target));
                            redraw |= next != doc->first;
                            doc->first = next;
                            doc->wheel_remainder = float(target - next);
                            if (!item->scroll_group.empty())
                                for (const auto& other:items) if (other.id!=item->id && other.scroll_group==item->scroll_group) {
                                    if (auto* peer=documents.find(other.id.c_str())) {
                                        peer->first=next; peer->scroll(0); peer->wheel_remainder=doc->wheel_remainder;
                                    }
                                }
                            return true;
                        }
                    }
                }
                int index = int(panes.size()) - 1;
                while (index >= 0 && (panes[index].horizontal || (modal && !panes[index].modal) || !panes[index].rect.contains(e.wheel.mouse_x, e.wheel.mouse_y))) --index;
                const int hit_pane = index;
                while (index >= 0) {
                    ScrollPane& pane = panes[index];
                    if (modal && !pane.modal) break;
                    double position = pane.offset + pane.remainder;
                    if ((notches > 0 && position < pane.maximum) || (notches < 0 && position > 0)) {
                        const bool batch = batch_wheel && pane.batch_wheel && index == hit_pane && !(item && item->multiline());
                        return scroll_to(pane, wheel_target(e.wheel, notches, position, pane.maximum, pane.step, batch), redraw);
                    }
                    index = pane.parent;
                }
            }
            else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT)
            {
                auto* i = hit(e.button.x, e.button.y);
                Item* active = focused();
                if (active && active->kind == "combobox" && active->expanded && i != active)
                {
                    if (i && i->kind == "combo-option" && i->group == active->id)
                    {
                        pressed = i->id;
                        return true;
                    }
                    if (!combo_action(*active, "dismiss")) return false;
                    i = hit(e.button.x, e.button.y);
                }
                if (modal && (!i || !i->modal) && (!i || i->interaction != "dismiss")) return true;
                // Clicking modal chrome can close the overlay on release. A press in
                // the chrome does not take keyboard focus away from its controls.
                if (modal && i && !i->tab_entry &&
                    ((i->interaction == "dismiss" && !i->modal) || i->interaction == "modal-padding"))
                {
                    pressed = i->id;
                    return true;
                }
                if (i && i->styled_editor && !i->folds.empty()) {
                    const float gutter=i->gutter_right ? i->x+i->w-55 : i->x;
                    if (e.button.x>=gutter && e.button.x<gutter+16) {
                        auto* doc=documents.find(i->id.c_str());
                        if (doc && doc->count) {
                            int row=int(SDL_floorf((e.button.y-doc->y)/doc->pitch))+doc->first;
                            if (row>=0 && row<doc->count) {
                                const int logical=doc->logical[row];
                                auto f=std::lower_bound(i->folds.begin(),i->folds.end(),logical,[](const Item::Fold& f,int r){return f.first<r;});
                                if (f!=i->folds.end() && f->first==logical) {
                                    redraw=true; return request({{"type","editor-fold"},{"id",i->id},{"row",logical}});
                                }
                            }
                        }
                    }
                }
                if (app_menu_enabled && i && i->interaction=="app-menu") {
                    save_app_menu_focus();
                    pressed=i->id;
                    return true;
                }
                bool extend = i && i->id == focus && (SDL_GetModState() & SDL_KMOD_SHIFT);
                focus_on(i);
                pressed = focus;
                if (i && i->interaction == "drag")
                {
                    pointer_x = e.button.x; pointer_y = e.button.y;
                    drag_left = i->x; drag_top = i->y;
                    redraw = true;
                    const bool reading = i->text_selection;
                    Json begin = {{"type","drag"},{"id",i->id},{"phase","begin"},{"x",e.button.x-drag_left},
                                  {"y",e.button.y-drag_top},{"dx",0},{"dy",0}};
                    if (reading) begin["selectionPreviewVersion"] = 1;
                    if (!request(std::move(begin))) return false;
                    const auto* active = focused();
                    preview_armed = reading && active && active->id == pressed && active->selection_line;
                    return true;
                }
                if (i && i->maximum)
                {
                    redraw = true;
                    return set_input(*i, std::to_string(i->slider_position(e.button.x)));
                }
                if (i && i->editable()) {
                    if (!i->annotations.empty()) { pointer_x=e.button.x; pointer_y=e.button.y; }
                    point_caret(*i, e.button.x, e.button.y, extend);
                }
                redraw = true;
            }
            else if (e.type == SDL_EVENT_MOUSE_MOTION && (e.motion.state & SDL_BUTTON_LMASK))
            {
                if (Item* i = focused(); i && i->interaction == "drag" && i->id == pressed)
                {
                    if (preview_move(*i,e.motion.x,e.motion.y,redraw)) return true;
                    return drag_event(*i,"move",e.motion.x,e.motion.y,&redraw);
                }
                if (auto* i = focused(); i && i->maximum && i->id == pressed)
                {
                    const std::string value = std::to_string(i->slider_position(e.motion.x));
                    if (i->value == value || inputs_locked) return true;
                    redraw = true;
                    return set_input(*i, value);
                }
                if (const auto* i = focused(); i && i->editable() && i->id == pressed)
                {
                    const auto previous_caret = caret, previous_anchor = anchor;
                    point_caret(*i, e.motion.x, e.motion.y, true);
                    redraw |= caret != previous_caret || anchor != previous_anchor;
                }
            }
            else if (e.type == SDL_EVENT_MOUSE_MOTION)
                return hover_event(e.motion.x, e.motion.y, redraw);
            else if (e.type == SDL_EVENT_WINDOW_MOUSE_LEAVE && !hover.empty())
                return hover_event(-1000001.f, -1000001.f, redraw);
            else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT)
            {
                Item* i = hit(e.button.x, e.button.y);
                bool invoke = i && i->action && !i->editable() && !i->maximum && i->id == pressed;
                auto* dragged = focused();
                bool finish_slider = dragged && dragged->maximum && dragged->id == pressed;
                bool finish_drag = dragged && dragged->interaction == "drag" && dragged->id == pressed;
                pressed.clear();
                redraw = true;
                if (i && i==dragged && i->editing_model && !i->annotations.empty() && anchor==caret &&
                    std::abs(e.button.x-pointer_x)<3 && std::abs(e.button.y-pointer_y)<3) {
                    auto* doc=documents.find(i->id.c_str());
                    if (doc && doc->count) {
                        int row=SDL_clamp(int(SDL_floorf((e.button.y-doc->y)/doc->pitch))+doc->first,0,doc->count-1);
                        const float x=e.button.x-doc->x;
                        for (const auto& span:i->annotations) if (span.token && span.begin>=doc->rows[row] && span.begin<doc->end(row) &&
                            x>=doc->pos_x(row,span.begin) && x<doc->pos_x(row,SDL_min(span.end,doc->end(row))))
                            return request({{"type","activate-token"},{"id",i->id},{"begin",span.begin}});
                    }
                }
                if (finish_drag) return drag_event(*dragged,"end",e.button.x,e.button.y);
                if (finish_slider)
                    return set_input(*dragged, std::to_string(dragged->slider_position(e.button.x)));
                if (invoke) return primary_action(*i);
            }
            else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_RIGHT)
            {
                auto* i = hit(e.button.x, e.button.y);
                if (i && i->enabled && i->context_menu)
                {
                    focus_on(i);
                    redraw = true;
                    if (i->editing_model) point_caret(*i,e.button.x,e.button.y,false);
                    return request({{"type","contextMenu"},{"id",i->id},{"caret",caret},{"x",e.button.x-i->x},{"y",e.button.y-i->y},
                                    {"windowX",e.button.x},{"windowY",e.button.y}});
                }
                if (i && i->maximum)
                {
                    focus_on(i);
                    redraw = true;
                    return set_input(*i, "");
                }
            }
            else if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED)
                redraw = true;
            else if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST)
            {
                armed_space.clear();
                pressed.clear();
                preedit.clear();
                redraw = true;
                Item* active = focused();
                if (active && active->kind == "combobox" && active->expanded) return combo_action(*active, "dismiss");
                if (modal)
                    for (const Item& item : items)
                        if (item.dismiss_on_blur && item.interaction == "dismiss")
                            return request({{"type","dismiss"},{"id",item.id},{"focus",focus}});
            }
            else if (e.type == SDL_EVENT_TEXT_EDITING)
            {
                if (const auto* i = focused(); i && i->editable() && !i->read_only)
                {
                    preedit = e.edit.text ? e.edit.text : "";
                    redraw = true;
                }
            }
            else if (e.type == SDL_EVENT_TEXT_INPUT)
            {
                if (auto* i = focused(); i && i->editable() && e.text.text)
                {
                    redraw = true;
                    return replace_selection(*i, e.text.text);
                }
            }
            else if (e.type == SDL_EVENT_KEY_UP && (e.key.key == SDLK_SPACE || e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER))
            {
                auto* i = focused();
                if (armed_key != e.key.key) return true;
                const bool toggle = i && i->boolean_input() && i->id == armed_space;
                armed_space.clear();
                if (toggle)
                {
                    redraw = true;
                    return set_input(*i, i->value == "true" ? "false" : "true");
                }
            }
            else if (e.type == SDL_EVENT_KEY_DOWN)
            {
                auto* i = focused();
                auto key = e.key.key;
                // Typing and moving a caret in a pointer-focused editor keep its pointer styling.
                const bool navigates_control = i && !i->editable() &&
                    (key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_UP || key == SDLK_DOWN ||
                     key == SDLK_SPACE || key == SDLK_RETURN || key == SDLK_KP_ENTER ||
                     key == SDLK_HOME || key == SDLK_END || key == SDLK_PAGEUP || key == SDLK_PAGEDOWN);
                if (!keyboard_focus_ring && (key == SDLK_TAB || key == SDLK_F10 || navigates_control)) {
                    keyboard_focus_ring = true;
                    redraw = true;
                }
                bool shift = e.key.mod & SDL_KMOD_SHIFT, ctrl = e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI);
                if (!window_keys.empty() && key>=SDLK_A && key<=SDLK_Z && (ctrl || (e.key.mod & SDL_KMOD_ALT))) {
                    std::string chord;
                    if (e.key.mod&SDL_KMOD_GUI) chord+="Cmd+";
                    if (e.key.mod&SDL_KMOD_CTRL) chord+="Ctrl+";
                    if (e.key.mod&SDL_KMOD_ALT) chord+="Alt+";
                    if (shift) chord+="Shift+";
                    chord+=char('A'+key-SDLK_A);
                    if (std::find(window_keys.begin(),window_keys.end(),chord)!=window_keys.end()) {
                        if (e.key.repeat) return true;
                        redraw=true;
                        return request({{"type","window-key"},{"key",chord},{"focus",focus}});
                    }
                }
                if (!preedit.empty())
                    return true;
                if (app_menu_enabled && !e.key.repeat && (!modal || focus.rfind("app-menu/",0)==0)) {
                    const bool alt=e.key.mod&SDL_KMOD_ALT;
                    const char* menu=key==SDLK_F10 || (alt && key==SDLK_A) ? "app" :
                        alt && key==SDLK_E ? "edit" : alt && key==SDLK_G ? "go" : alt && key==SDLK_H ? "help" :
                        ctrl && shift && key==SDLK_P ? "routes" : ctrl && key==SDLK_K ? "themes" :
                        ctrl && key==SDLK_O ? "routes" : nullptr;
                    if (menu) { save_app_menu_focus();redraw=true;return request({{"type","appMenu"},{"id","app-menu/open/"+std::string(menu)}}); }
                }
                if (i && i->document_count && ctrl && (key==SDLK_C || key==SDLK_X)) {
                    const std::string id=i->id;
                    std::string copied;
                    do {
                        if (!request({{"type","document-copy"},{"id",id},{"offset",copied.size()},{"cut",key==SDLK_X && !inputs_locked}}))
                            return false;
                        const Item* source=focused();
                        if (!source || source->id!=id) return true;
                        copied+=source->clipboard_piece;
                        if (source->clipboard_last || source->clipboard_piece.empty()) break;
                    } while (true);
                    if (!copied.empty()) SDL_SetClipboardText(copied.c_str());
                    redraw=true;return true;
                }
                // An inner control can consume Escape before the surrounding popup.
                const bool child_escape = i && std::find(i->host_keys.begin(), i->host_keys.end(), "Escape") != i->host_keys.end();
                if (key == SDLK_ESCAPE && !child_escape)
                    for (const Item& item : items)
                        if (item.interaction == "dismiss") { redraw = true; return request({{"type","dismiss"},{"id",item.id},{"focus",focus}}); }
                if (i && (i->keys || !i->host_keys.empty() || i->interaction == "key" || i->interaction == "drag"))
                {
                    const char* name = nullptr;
                    switch (key)
                    {
                    case SDLK_UP: name="Up"; break;
                    case SDLK_DOWN: name="Down"; break;
                    case SDLK_LEFT: name="Left"; break;
                    case SDLK_RIGHT: name="Right"; break;
                    case SDLK_HOME: name="Home"; break;
                    case SDLK_TAB: if (!shift && !i->host_keys.empty()) name="Tab"; break;
                    case SDLK_END: name="End"; break;
                    case SDLK_BACKSPACE: if (!i->host_keys.empty()) name="Backspace"; break;
                    case SDLK_DELETE: if (!i->host_keys.empty()) name="Delete"; break;
                    case SDLK_PAGEUP: if (!i->host_keys.empty()) name="PageUp"; break;
                    case SDLK_PAGEDOWN: if (!i->host_keys.empty()) name="PageDown"; break;
                    case SDLK_ESCAPE: name="Escape"; break;
                    case SDLK_RETURN: case SDLK_KP_ENTER: name="Return"; break;
                    case SDLK_SPACE: name="Space"; break;
                    case SDLK_A: if (ctrl && !i->host_keys.empty()) name="Ctrl+A"; break;
                    case SDLK_C: if (ctrl) name="Ctrl+C"; break;
                    case SDLK_X: if (ctrl && !i->host_keys.empty()) name="Ctrl+X"; break;
                    case SDLK_V: if (ctrl && !i->host_keys.empty()) name="Ctrl+V"; break;
                    case SDLK_F:
                        if (ctrl) {
                            const auto& keys=i->host_keys;
                            const bool wants_shift=shift && std::find(keys.begin(),keys.end(),"Ctrl+Shift+F")!=keys.end();
                            name=wants_shift ? "Ctrl+Shift+F" : "Ctrl+F";
                        }
                        break;
                    case SDLK_T:
                        if (ctrl && shift && (e.key.mod & SDL_KMOD_ALT) && !i->host_keys.empty()) name="Ctrl+Alt+Shift+T";
                        break;
                    case SDLK_Z: if (ctrl) name=shift ? "Ctrl+Shift+Z" : "Ctrl+Z"; break;
                    }
                    char shortcut_name[2]{};
                    if (!name && !ctrl && !shift && !(e.key.mod & SDL_KMOD_ALT) && !i->editable() && !i->host_keys.empty()) {
                        if (key>=SDLK_A && key<=SDLK_Z) shortcut_name[0]=char('A'+key-SDLK_A);
                        if (key>=SDLK_0 && key<=SDLK_9) shortcut_name[0]=char('0'+key-SDLK_0);
                        if (shortcut_name[0]) name=shortcut_name;
                    }
                    if (name && (i->host_keys.empty() || std::find(i->host_keys.begin(), i->host_keys.end(), name) != i->host_keys.end()))
                    {
                        redraw = true;
                        return request({{"type","key"},{"id",i->id},{"key",name},{"shift",shift},{"ctrl",ctrl}});
                    }
                }
                if (i && i->multiline()) {
                    DocumentLayout* doc=documents.find(i->id.c_str());
                    if (doc && doc->count) {
                        int row=doc->row_for(int(caret));
                        if (key==SDLK_UP || key==SDLK_DOWN || key==SDLK_PAGEUP || key==SDLK_PAGEDOWN) {
                            if (doc->desired_x<0) doc->desired_x=doc->pos_x(row,int(caret));
                            int step=key==SDLK_UP || key==SDLK_DOWN ? 1 : doc->visible;
                            int target=SDL_clamp(row+(key==SDLK_UP || key==SDLK_PAGEUP ? -step : step),0,doc->count-1);
                            caret=doc->nearest(target,doc->desired_x);
                            if (!shift) anchor=caret;
                            doc->last_caret=-1;
                            redraw=true;
                            return true;
                        }
                        doc->desired_x=-1;
                        if (!ctrl && (key==SDLK_HOME || key==SDLK_END)) {
                            caret=key==SDLK_HOME ? doc->rows[row] : doc->end(row);
                            if (!shift) anchor=caret;
                            doc->last_caret=-1;
                            redraw=true;
                            return true;
                        }
                    }
                    if (key==SDLK_RETURN || key==SDLK_KP_ENTER) {
                        redraw=true;
                        return replace_selection(*i,"\n");
                    }
                }
                if ((!i || !i->maximum) && (key == SDLK_PAGEUP || key == SDLK_PAGEDOWN))
                {
                    auto* pane = i ? find_pane(i->pane) : (panes.size() == 1 ? &panes.front() : nullptr);
                    if (pane)
                        return scroll_to(*pane, SDL_clamp(pane->offset + pane->remainder + (key == SDLK_PAGEUP ? -pane->rect.h : pane->rect.h),
                            0.0, double(pane->maximum)), redraw);
                }
                // A textbox receives printable key-down before the committed text.
                // Leave the frame available for the SDL_TEXT_INPUT that changes it.
                if (!i || !i->editable() || key == SDLK_TAB)
                    redraw = true;
                if (key == SDLK_TAB)
                {
                    if (i && i->kind == "combobox" && i->expanded && !combo_action(*i, "dismiss")) return false;
                    return tab(shift);
                }
                else if (i && i->kind == "radio")
                {
                    if (e.key.mod & (SDL_KMOD_SHIFT | SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) return true;
                    if (key == SDLK_UP || key == SDLK_DOWN || key == SDLK_LEFT || key == SDLK_RIGHT)
                        return move_radio(*i, key == SDLK_UP || key == (i->rtl ? SDLK_RIGHT : SDLK_LEFT) ? -1 : 1);
                    if ((key == SDLK_SPACE || key == SDLK_RETURN) && i->value != "true" && !e.key.repeat)
                        return request({{"type", "activate"}, {"id", i->id}});
                }
                else if (i && i->kind == "combobox" && (key == SDLK_UP || key == SDLK_DOWN ||
                         key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_ESCAPE))
                {
                    redraw = true;
                    if (key == SDLK_ESCAPE) return !i->expanded || combo_action(*i, "dismiss");
                    if (!i->expanded) return combo_action(*i, "open");
                    return combo_action(*i, key == SDLK_UP ? "previous" : key == SDLK_DOWN ? "next" : "confirm");
                }
                else if (i && i->boolean_input())
                {
                    if ((key == SDLK_SPACE || (i->kind == "checkbox" && (key == SDLK_RETURN || key == SDLK_KP_ENTER))) && !e.key.repeat)
                    {
                        armed_space = i->id;
                        armed_key = key;
                    }
                    return true;
                }
                else if (i && i->maximum)
                {
                    int value = std::atoi(i->value.c_str());
                    switch (key)
                    {
                    case SDLK_HOME: value = 0; break;
                    case SDLK_END: value = i->maximum; break;
                    case SDLK_UP: ++value; break;
                    case SDLK_DOWN: --value; break;
                    case SDLK_RIGHT: value += i->rtl ? -1 : 1; break;
                    case SDLK_LEFT: value += i->rtl ? 1 : -1; break;
                    case SDLK_PAGEUP: value += std::max(1, i->maximum / 10); break;
                    case SDLK_PAGEDOWN: value -= std::max(1, i->maximum / 10); break;
                    case SDLK_BACKSPACE: case SDLK_DELETE: return set_input(*i, "");
                    default: return true;
                    }
                    return set_input(*i, std::to_string(std::clamp(value, 0, i->maximum)));
                }
                else if ((key == SDLK_UP || key == SDLK_DOWN) && i && i->kind == "member")
                    return tab(key == SDLK_UP, true);
                else if (i && !i->editable() && i->action && (key == SDLK_SPACE || key == SDLK_RETURN || key == SDLK_KP_ENTER))
                    return request({ { "type", "activate" }, { "id", i->id } });
                else if (i && i->kind == "otp-input")
                {
                    // OtpState accepts the next digit or removes the last one, regardless
                    // of the clicked cell. The text input event delivers layout-aware digits.
                    caret = anchor = i->value.size();
                    if (ctrl && key == SDLK_V && i->otp_cells && !inputs_locked) {
                        char* data = SDL_GetClipboardText();
                        std::string paste = data ? data : "";
                        SDL_free(data);
                        redraw = true;
                        return paste.empty() || replace_selection(*i, paste);
                    }
                    if (key == SDLK_BACKSPACE && caret) {
                        anchor = previous(i->value, caret);
                        redraw = true;
                        return replace_selection(*i, "");
                    }
                }
                else if (i && i->editable())
                {
                    const size_t old_caret = caret, old_anchor = anchor;
                    const auto old_affinity=caret_affinity;
                    if (key==SDLK_HOME || key==SDLK_END || (ctrl && key==SDLK_A)) caret_affinity.reset();
                    if (ctrl && key == SDLK_A)
                    {
                        anchor = 0;
                        caret = i->value.size();
                    }
                    else if (key == SDLK_HOME || key == SDLK_END || key == SDLK_LEFT || key == SDLK_RIGHT)
                    {
                        if (key == SDLK_HOME)
                            caret = 0;
                        if (key == SDLK_END)
                            caret = i->value.size();
                        if (key == SDLK_LEFT)
                            caret = visual_step(*i,false,!shift && caret!=anchor);
                        if (key == SDLK_RIGHT)
                            caret = visual_step(*i,true,!shift && caret!=anchor);
                        if (!shift)
                            anchor = caret;
                    }
                    else if (key == SDLK_BACKSPACE || key == SDLK_DELETE)
                    {
                        if (i->read_only) return true;
                        if (inputs_locked)
                            return true;
                        if (caret == anchor)
                            anchor = adjacent_grapheme(*i,caret,key==SDLK_DELETE);
                        if (caret != anchor)
                        {
                            redraw = true;
                            return replace_selection(*i, "");
                        }
                    }
                    else if (ctrl && (key == SDLK_C || key == SDLK_X) && caret != anchor)
                    {
                        if (i->masked) return true;
                        SDL_SetClipboardText(i->value.substr(std::min(caret, anchor), std::max(caret, anchor) - std::min(caret, anchor)).c_str());
                        if (key == SDLK_X && !inputs_locked && !i->read_only)
                        {
                            redraw = true;
                            return replace_selection(*i, "");
                        }
                    }
                    else if (ctrl && key == SDLK_V && !inputs_locked)
                    {
                        if (i->paste_images && !i->read_only) {
                            for (const char* mime:{"image/png","image/jpeg","image/webp","image/gif","image/bmp","image/tiff"}) {
                                if (!SDL_HasClipboardData(mime)) continue;
                                size_t bytes=0; void* image=SDL_GetClipboardData(mime,&bytes);
                                if (!image) continue;
                                SDL_free(image); redraw=true;
                                return request({{"type","paste-image"},{"id",i->id},{"mime",mime},{"bytes",bytes}});
                            }
                        }
                        char* data = SDL_GetClipboardText();
                        std::string paste = data ? data : "";
                        SDL_free(data);
                        redraw = true;
                        return replace_selection(*i, paste);
                    }
                    if (key==SDLK_LEFT || key==SDLK_RIGHT) {
                        for (const auto& span:i->annotations) if (span.token && caret>size_t(span.begin) && caret<size_t(span.end)) {
                            caret=key==SDLK_LEFT ? size_t(span.begin) : size_t(span.end);
                            if (!shift) anchor=caret;
                            break;
                        }
                    }
                    if (i->styled_editor && !i->folds.empty() && caret!=old_caret)
                        if (auto* doc=documents.find(i->id.c_str()); doc && doc->count) {
                            int row=doc->row_for(int(caret));
                            if (int(caret)>doc->end(row)) {
                                caret=caret>old_caret && row+1<doc->count ? doc->rows[row+1] : doc->end(row);
                                if (!shift) anchor=caret;
                            }
                        }
                    if (caret != old_caret || anchor != old_anchor || old_affinity!=caret_affinity)
                        redraw = true;
                }
            }
            return true;
        }
    };
} // namespace goo_scene
