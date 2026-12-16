#pragma once
#include <SDL3/SDL.h>
#include "display.h"
#include "../petafab/mesh.h"
#include <algorithm>
#include <cerrno>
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
#include <utility>
#include <vector>

struct SceneOutline;
namespace goo_scene {
    using Json = nlohmann::json;

    using petafab::MeshView;
    struct LinePaint;
    struct Line
    {
        std::string text;
        float x, baseline, width;
        mutable std::shared_ptr<const LinePaint> paint;
    };

    using Rect = goo_display::Box;

    struct ScrollPane
    {
        std::string id;
        Rect rect;
        int offset, maximum, step;
        double remainder = 0;
        int parent = -1;
        bool modal = false, batch_wheel = false, horizontal = false;
    };


    struct SelectionLine
    {
        Rect area;
        std::vector<float> stops;
        std::string before, highlight;
        float top, height;
        int anchor, fill;
    };

    struct LocalSelection
    {
        std::string owner;
        size_t before;
        float last_x, last_y;
        Rect bounds, clip;
        int fill;
    };

    struct Item
    {
        std::string accessible_name;
        std::string id, kind, font, value, placeholder, label, pane, group, interaction, style, dismiss_through, focus_for, surface_map;
        std::optional<Rect> clip;
        std::shared_ptr<const SelectionLine> selection_line;
        float x, y, w, h, size, radius, border, spacing;
        int fill, stroke, ink;
        int paint_op = -1, paint_brush = -1;
        goo_display::Effect effect{};
        int focus_stroke = 0x638052;
        int pressed_fill = -1;
        int end_fill = -1;
        float fill_stop = 0, fill_opacity = 1, shadow_sigma = 0;
        enum class Spin { none, linear, ease, bounce, quint };
        Spin spin = Spin::none;
        int spin_ms = 0;
        int shimmer_ms = 0, shimmer_ink = -1;
        float shimmer_half_width = 0;
        bool shimmer_reverse = false, shimmer_once = false;
        mutable Uint64 shimmer_start_ns = 0;
        float band_edges[4] = {0, 0, 1, 1};
        float band_end_opacity = 1;
        float arc_start = 0, arc_end = 1, image_turns = 0;
        float model_pitch = 0, model_scale = 1, model_film = 0;
        float surface_scale = 256, light_angle = 0, light_period_ms = 0;
        bool surface_ink = false;
        bool action, enabled, sensitive = false;
        bool context_menu = false, dismiss_on_blur = false, direct = false;
        bool observe_hover = false, pick_under_pointer = false, text_selection = false, latest_drag = false, edge_motion_on_tick = false;
        float drag_top_edge = 0, drag_bottom_edge = 0;
        int active_drag_edge = 0;
        // Prepared Goo sliders are integer ranges 0..maximum. An empty value means inherited.
        int maximum = 0;
        bool rtl = false, shaped_text = false, text_end = false;
        bool searchable = true;
        bool read_only = false, masked = false;
        unsigned char declared_role = 0;
        bool roving = false;
        int value_now = -1;
        std::string input_alignment, input_pattern;
        bool observe_input_focus = false;
        bool editing_model = false, document_no_wrap = false, paste_images = false;
        struct Annotation { int begin, end; bool token; };
        std::vector<Annotation> annotations;
        struct CodeSpan { int begin,end,ink,fill,frame; bool underline; std::string face; };
        struct CodeRow { int row,ink,fill; std::string mark; };
        struct Fold { int first,last; bool closed; };
        std::vector<CodeSpan> code_spans;
        std::map<int,CodeRow> code_rows;
        std::vector<Fold> folds;
        std::string scroll_group;
        int fold_version=0, document_row=0, document_count=0;
        bool stream_edits=false, document_caret=true, clipboard_last=true;
        std::string clipboard_piece;
        bool gutter_right=false, gutter_icons_first=false, styled_editor=false;
        int selection_version = 0, selection_anchor = 0, selection_caret = 0;
        int input_fraction = -1, otp_cells = 0;
        bool notify_tab_focus = false;
        bool dirty = false, live = false, expanded = false, modal = false, keys = false, tab_entry = true;
        float thumb_radius() const { return float(foil_input::thumbInset(w, h, foil_input::inset(style.c_str()))); }
        int slider_position(float x_pos) const
        {
            const float r = thumb_radius();
            return int(foil_input::track(x_pos, x + r, x + w - r, rtl, maximum));
        }
        std::vector<Line> lines;
        SceneOutline* outline = nullptr;
        std::string keywords;
        std::vector<std::string> host_keys;
        bool boolean_input() const { return foil_input::toggle(kind.c_str()); }
        bool should_shape(const char* text, size_t length) const
        {
            if (masked || surface_ink) return false;
            if (shaped_text || rtl) return true;
            for (size_t i=0; i<length; ++i)
                if ((unsigned char)text[i] >= 0xcc) return true;
            return false;
        }
        bool multiline() const { return foil_input::document(kind.c_str()); }
        bool editable() const
        {
            return foil_input::editable(foil_input::edit(kind.c_str()), foil_input::picker(kind.c_str()), searchable, expanded);
        }
        bool focusable() const
        {
            return foil_input::focusable(enabled, action, editable());
        }
    };

    // The same validation reads borrowed PLAN fields and serialized fixtures.
    template<class Record>
    inline bool number(const Record& obj, const char* key, float& out, float fallback, bool required = false)
    {
        auto it = obj.find(key);
        if (it == obj.end())
        {
            out = fallback;
            return !required;
        }
        if (!it->is_number())
            return false;
        out = it->template get<float>();
        return std::isfinite(out) && std::abs(out) <= 1000000;
    }

    template<class Record>
    inline bool string(const Record& obj, const char* key, std::string& out, const char* fallback = "")
    {
        auto it = obj.find(key);
        if (it == obj.end())
        {
            out = fallback;
            return true;
        }
        if (!it->is_string())
            return false;
        out = it->template get<std::string>();
        return out.size() <= 65536;
    }

    template<class Record>
    inline bool rect(const Record& obj, Rect& r)
    {
        return obj.is_object() && number(obj, "x", r.x, 0, true) && number(obj, "y", r.y, 0, true) &&
               number(obj, "w", r.w, 0, true) && number(obj, "h", r.h, 0, true) && r.w >= 0 && r.h >= 0;
    }

    template<class Record>
    inline bool scroll_integer(const Record& obj, const char* key, int& out)
    {
        const auto it = obj.find(key);
        if (it == obj.end() || !it->is_number_integer() || *it < 0 || *it > INT32_MAX)
            return false;
        out = it->template get<int>();
        return true;
    }

    template<class Record>
    inline bool color(const Record& obj, const char* key, int& out, int fallback)
    {
        auto it = obj.find(key);
        if (it == obj.end() || it->is_null())
        {
            out = fallback;
            return true;
        }
        if (!it->is_string())
            return false;
        const std::string s = it->template get<std::string>();
        if (s == "transparent" || s == "none")
        {
            out = -1;
            return true;
        }
        if (s.size() != 7 || s[0] != '#' || s.find_first_not_of("0123456789abcdefABCDEF", 1) != s.npos)
            return false;
        out = int(std::strtol(s.c_str() + 1, nullptr, 16));
        return true;
    }

    template<class Record>
    inline bool decode_item(const Record& obj, Item& i)
    {
        if (!obj.is_object() || !string(obj, "id", i.id) || !string(obj, "kind", i.kind) || !string(obj, "font", i.font, "goo-Sans400") ||
            !string(obj, "value", i.value) || !string(obj, "placeholder", i.placeholder))
            return false;
        if constexpr (requires { obj.paint(i); })
        {
            if (!obj.paint(i)) return false;
        }
        else if (!number(obj, "x", i.x, 0, true) ||
            !number(obj, "y", i.y, 0, true) || !number(obj, "w", i.w, 0, true) || !number(obj, "h", i.h, 0, true) || !number(obj, "size", i.size, 14) ||
            !number(obj, "radius", i.radius, 0) || !number(obj, "border", i.border, 0) || !number(obj, "letterSpacing", i.spacing, 0) ||
            !number(obj, "fillOpacity", i.fill_opacity, 1) || i.fill_opacity < 0 || i.fill_opacity > 1 ||
            !color(obj, "fill", i.fill, -1) || !color(obj, "stroke", i.stroke, -1) || !color(obj, "ink", i.ink, 0x273128) || !color(obj, "focusStroke", i.focus_stroke, 0x638052))
            return false;
        if (obj.contains("effectMode")) {
            goo_display::Effect& e = i.effect;
            if (!number(obj,"effectMode",e.mode,0) || e.mode < 1 || e.mode > 9 || floorf(e.mode) != e.mode ||
                !number(obj,"effectProgram",e.program,0) || e.program < 0 || e.program > 29 || floorf(e.program) != e.program ||
                !number(obj,"effectWidth",e.width,0) || !number(obj,"effectStop",e.stop,0) || !number(obj,"effectOpacity",e.opacity,0) ||
                !number(obj,"effectAngle",e.angle,0) || !number(obj,"effectPeriod",e.period,0) ||
                !color(obj,"effectFrom",e.from,0) || !color(obj,"effectVia",e.via,0) || !color(obj,"effectTo",e.to,0)) return false;
            if (e.mode == 9) i.fill_opacity = fminf(1, fmaxf(0, e.opacity * .001f));
        }
        if (obj.contains("surfaceMap")) {
            if (!string(obj,"surfaceMap",i.surface_map) || !number(obj,"surfaceScale",i.surface_scale,256) || i.surface_scale < 1 ||
                !number(obj,"lightAngle",i.light_angle,0) || !number(obj,"lightPeriodMs",i.light_period_ms,0) || i.light_period_ms < 0 ||
                (obj.contains("surfaceInk") && !obj["surfaceInk"].is_boolean())) return false;
            i.surface_ink = obj.value("surfaceInk",false);
        }
        if (obj.contains("shadowSigma") && (!number(obj,"shadowSigma",i.shadow_sigma,0) ||
            i.shadow_sigma<=0 || i.shadow_sigma>64)) return false;
        if (obj.contains("pressedFill") && !color(obj, "pressedFill", i.pressed_fill, -1))
            return false;
        if (obj.contains("shimmer")) {
            const auto& spec = obj["shimmer"];
            if (i.kind != "text" || !spec.is_object() ||
                !spec.contains("periodMs") || !spec["periodMs"].is_number_integer() ||
                !color(spec, "highlight", i.shimmer_ink, -1) || i.shimmer_ink < 0 ||
                !number(spec, "halfWidth", i.shimmer_half_width, 0, true) || i.shimmer_half_width <= 0 ||
                (spec.contains("reverse") && !spec["reverse"].is_boolean()) ||
                (spec.contains("once") && !spec["once"].is_boolean())) return false;
            i.shimmer_ms = spec["periodMs"].template get<int>();
            if (i.shimmer_ms < 1 || i.shimmer_ms > 600000) return false;
            i.shimmer_reverse = spec.value("reverse", false);
            i.shimmer_once = spec.value("once", false);
        }
        if (i.kind == "image" && !number(obj, "rotateTurns", i.image_turns, 0)) return false;
        if (i.kind == "image" && obj.contains("modelScale") &&
            (!number(obj, "modelScale", i.model_scale, 1) || i.model_scale <= 0 || i.model_scale > 8 ||
             !number(obj, "modelPitch", i.model_pitch, 0) || !number(obj, "modelFilm", i.model_film, 0))) return false;
        if (i.kind == "image" && obj.contains("spin")) {
            const auto& spin = obj["spin"];
            if (!spin.is_object() || !spin.contains("curve") || !spin.contains("periodMs") ||
                !spin["periodMs"].is_number_integer()) return false;
            const auto& curve = spin["curve"];
            i.spin_ms = spin["periodMs"].template get<int>();
            if (i.spin_ms < 1 || i.spin_ms > 600000) return false;
            if (curve == "ease") i.spin = Item::Spin::ease;
            else if (curve == "linear") i.spin = Item::Spin::linear;
            else if (curve == "bounce") i.spin = Item::Spin::bounce;
            else if (curve == "quint") i.spin = Item::Spin::quint;
            else return false;
        }
        if (i.kind == "arc" && (!number(obj, "startTurn", i.arc_start, 0) || !number(obj, "endTurn", i.arc_end, 1) ||
                                i.arc_start < 0 || i.arc_end < i.arc_start || i.arc_end > 1))
            return false;
        if (i.kind == "band")
        {
            if (!number(obj, "endOpacity", i.band_end_opacity, 1) || i.band_end_opacity < 0 || i.band_end_opacity > 1) return false;
            const char* keys[] = {"topLeft", "topRight", "bottomLeft", "bottomRight"};
            for (int n = 0; n < 4; ++n)
                if (!number(obj, keys[n], i.band_edges[n], n < 2 ? 0.f : 1.f) || i.band_edges[n] < 0.f || i.band_edges[n] > 1.f)
                    return false;
            if (i.band_edges[0] > i.band_edges[2] || i.band_edges[1] > i.band_edges[3]) return false;
        }
        if (obj.contains("endFill") || obj.contains("fillStop"))
        {
            if (i.fill < 0 || !color(obj, "endFill", i.end_fill, -1) || i.end_fill < 0 ||
                !number(obj, "fillStop", i.fill_stop, 0, true) || i.fill_stop < 0 || i.fill_stop > 1)
                return false;
        }
        if (!string(obj, "focusFor", i.focus_for) || !string(obj, "pane", i.pane) || !string(obj, "group", i.group) || !string(obj, "interaction", i.interaction) || !string(obj, "style", i.style))
            return false;
        if (auto clip = obj.find("clip"); clip != obj.end() && !rect(*clip, i.clip.emplace()))
            return false;
        if (i.size <= 0 || i.size > 256 || i.w < 0 || i.h < 0 || i.radius < 0 || i.border < 0 || i.font.empty() || i.font.size() > 80 ||
            i.font.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != i.font.npos)
            return false;
        if ((obj.contains("enabled") && !obj["enabled"].is_boolean()) || (obj.contains("action") && !obj["action"].is_boolean()))
            return false;
        i.enabled = obj.value("enabled", true);
        i.sensitive = obj.value("sensitive", false) || obj.value("secure", false) || obj.value("password", false) || obj.value("masked", false);
        if (obj.contains("contextMenu") && !obj["contextMenu"].is_boolean()) return false;
        i.context_menu = obj.value("contextMenu", false);
        if (obj.contains("dismissOnBlur") && !obj["dismissOnBlur"].is_boolean()) return false;
        if (obj.contains("activateOnClick") && !obj["activateOnClick"].is_boolean()) return false;
        i.dismiss_on_blur = obj.value("dismissOnBlur", false);
        i.direct = obj.value("activateOnClick", false);
        if (!string(obj, "dismissThrough", i.dismiss_through) ||
            (!i.dismiss_through.empty() && i.interaction != "dismiss")) return false;
        i.action = obj.value("action", false);
        if (obj.contains("observeHover") && !obj["observeHover"].is_boolean()) return false;
        i.observe_hover=obj.value("observeHover",false);
        if (obj.contains("pickUnderPointer") && !obj["pickUnderPointer"].is_boolean()) return false;
        i.pick_under_pointer=obj.value("pickUnderPointer",false);
        if (obj.contains("textSelection") && !obj["textSelection"].is_boolean()) return false;
        i.text_selection = obj.value("textSelection", false);
        if (obj.contains("latestDrag") && !obj["latestDrag"].is_boolean()) return false;
        i.latest_drag = i.interaction == "drag" && obj.value("latestDrag", false);
        if (obj.contains("edgeMotionOnTick") && !obj["edgeMotionOnTick"].is_boolean()) return false;
        i.edge_motion_on_tick = i.latest_drag && i.text_selection && obj.value("edgeMotionOnTick", false);
        if (i.latest_drag)
        {
            std::string edge;
            if (!number(obj, "dragTopEdge", i.drag_top_edge, 0) || i.drag_top_edge < 0 ||
                !number(obj, "dragBottomEdge", i.drag_bottom_edge, 0) || i.drag_bottom_edge < 0 ||
                !string(obj, "activeDragEdge", edge)) return false;
            if (edge == "top") i.active_drag_edge = -1;
            else if (edge == "bottom") i.active_drag_edge = 1;
            else if (!edge.empty()) return false;
        }
        if (auto hint = obj.find("selectionPreview"); hint != obj.end())
        {
            auto line = std::make_shared<SelectionLine>();
            if (!i.text_selection || !i.latest_drag || !rect(*hint, line->area) ||
                !number(*hint, "top", line->top, 0, true) || !number(*hint, "height", line->height, 0, true) ||
                line->height <= 0 || !scroll_integer(*hint, "anchor", line->anchor) ||
                !string(*hint, "before", line->before) || line->before.empty() ||
                !string(*hint, "highlight", line->highlight) || line->highlight.empty() || line->highlight == line->before ||
                !color(*hint, "fill", line->fill, -1) || line->fill < 0)
                return false;
            auto stops = hint->find("stops");
            if (stops == hint->end() || !stops->is_array() || stops->empty() || stops->size() > 1024 ||
                size_t(line->anchor) >= stops->size()) return false;
            for (const auto& stop : *stops)
            {
                if (!stop.is_number()) return false;
                const float x = stop.template get<float>();
                if (!std::isfinite(x) || std::abs(x) > 1000000 || (!line->stops.empty() && x < line->stops.back()))
                    return false;
                line->stops.push_back(x);
            }
            i.selection_line = std::move(line);
        }
        if ((obj.contains("live") && !obj["live"].is_boolean()) || (obj.contains("expanded") && !obj["expanded"].is_boolean()))
            return false;
        if (obj.contains("modal") && !obj["modal"].is_boolean()) return false;
        if (obj.contains("tabStop") && !obj["tabStop"].is_boolean()) return false;
        i.tab_entry = obj.value("tabStop",true);
        if (obj.contains("notifyTabFocus") && !obj["notifyTabFocus"].is_boolean()) return false;
        i.notify_tab_focus = obj.value("notifyTabFocus", false);
        i.modal = obj.value("modal", false);
        if (auto keys = obj.find("keys"); keys != obj.end())
        {
            if (keys->is_boolean()) i.keys = keys->template get<bool>();
            else if (keys->is_array() && keys->size() <= 32)
            {
                for (const auto& key : *keys)
                {
                    if (!key.is_string()) return false;
                    i.host_keys.push_back(key.template get<std::string>());
                    if (i.host_keys.back().size() > 16) return false;
                }
            }
            else return false;
        }
        for (const char* attr:{"shapeText","textEnd","rtl"})
            if (obj.contains(attr) && !obj[attr].is_boolean()) return false;
        i.shaped_text=obj.value("shapeText",false);
        i.text_end=obj.value("textEnd",false);
        i.rtl=obj.value("rtl",false);
        if (i.action && obj.contains("role")) {
            decltype(i.id) role;
            if (!string(obj,"role",role)) return false;
            i.declared_role = foil_input::roleIndex(role.c_str()) + 1;
            i.roving = foil_input::roving(role.c_str());
            if (role == "slider" && i.kind != "slider" && obj.contains("valueNow")) {
                if (!scroll_integer(obj,"maximum",i.maximum) || !scroll_integer(obj,"valueNow",i.value_now) ||
                    i.maximum < 1 || i.value_now > i.maximum) return false;
            }
        }
        if (auto name=obj.find("accessibleName"); name!=obj.end()) {
            if (!name->is_string()) return false;
            i.accessible_name=name->template get<std::string>();
            if (i.accessible_name.size()>65536) return false;
        }
        if (obj.contains("label") && obj["label"].is_string() && !string(obj,"label",i.label)) return false;
        i.live = obj.value("live", false);
        i.expanded = obj.value("expanded", false);
        if (obj.contains("searchable") && !obj["searchable"].is_boolean()) return false;
        i.searchable = obj.value("searchable", true);
        if ((foil_input::exclusive(i.kind.c_str()) || foil_input::option(i.kind.c_str())) && i.group.empty()) return false;
        if (i.focusable() && i.id.empty())
            return false;
        if (i.boolean_input() || foil_input::exclusive(i.kind.c_str()))
        {
            if ((i.value != "true" && i.value != "false" && !(i.kind == "checkbox" && i.value == "mixed")) || !string(obj, "label", i.label) ||
                (obj.contains("rtl") && !obj["rtl"].is_boolean()))
                return false;
            i.rtl = obj.value("rtl", false);
        }
        if (i.kind == "input" || i.multiline()) {
            for (const char* attr : {"editingModel", "documentNoWrap", "pasteImages", "readOnly"})
                if (obj.contains(attr) && !obj[attr].is_boolean()) return false;
            i.editing_model = obj.value("editingModel", false);
            i.document_no_wrap = obj.value("documentNoWrap", false);
            i.paste_images = obj.value("pasteImages", false);
            i.read_only = obj.value("readOnly", false);
            if (obj.contains("selectionVersion") && (!scroll_integer(obj,"selectionVersion",i.selection_version) ||
                !scroll_integer(obj,"selectionCaret",i.selection_caret) || !scroll_integer(obj,"selectionAnchor",i.selection_anchor) ||
                size_t(std::max(i.selection_caret,i.selection_anchor))>i.value.size())) return false;
            if (obj.contains("annotations")) {
                const auto& spans=obj["annotations"];
                if (!spans.is_array() || spans.size()>8192) return false;
                int previous_end=0;
                for (const auto& span:spans) {
                    int a,b;
                    if (!span.is_object() || !scroll_integer(span,"begin",a) || !scroll_integer(span,"end",b) ||
                        a<previous_end || b<=a || size_t(b)>i.value.size() || !span.contains("kind") ||
                        (span["kind"]!="spelling" && span["kind"]!="token")) return false;
                    i.annotations.push_back({a,b,span["kind"]=="token"}); previous_end=b;
                }
            }
        }
        if (i.kind=="editor" && obj.contains("codeEditor")) {
            const auto& code=obj["codeEditor"];
            if (!code.is_object() || !string(code,"syncGroup",i.scroll_group)) return false;
            i.styled_editor=true;
            for (const char* flag:{"streamEdits","caretVisible"}) if (code.contains(flag) && !code[flag].is_boolean()) return false;
            i.stream_edits=code.value("streamEdits",false);
            i.document_caret=code.value("caretVisible",true);
            if (!string(code,"clipboardPiece",i.clipboard_piece) ||
                (code.contains("clipboardLast") && !code["clipboardLast"].is_boolean())) return false;
            i.clipboard_last=code.value("clipboardLast",true);
            if (code.contains("windowRow") && !scroll_integer(code,"windowRow",i.document_row)) return false;
            if (code.contains("documentRows") && (!scroll_integer(code,"documentRows",i.document_count) || i.document_count<=i.document_row)) return false;
            for (const char* key:{"gutterRight","iconsFirst"}) if (code.contains(key) && !code[key].is_boolean()) return false;
            i.gutter_right=code.value("gutterRight",false);
            i.gutter_icons_first=code.value("iconsFirst",false);
            if (code.contains("foldVersion") && !scroll_integer(code,"foldVersion",i.fold_version)) return false;
            if (code.contains("folds")) {
                const auto& folds=code["folds"];
                if (!folds.is_array() || folds.size()>8192) return false;
                int previous=-1;
                for (const auto& f:folds) {
                    int first,last;
                    if (!f.is_object() || !scroll_integer(f,"first",first) || !scroll_integer(f,"last",last) ||
                        first<=previous || last<=first || last>65536 || !f.contains("closed") || !f["closed"].is_boolean()) return false;
                    i.folds.push_back({first,last,f["closed"].template get<bool>()}); previous=first;
                }
            }
            if (code.contains("rows")) {
                const auto& rows=code["rows"];
                if (!rows.is_array() || rows.size()>8192) return false;
                for (const auto& r:rows) {
                    Item::CodeRow row{};
                    if (!r.is_object() || !scroll_integer(r,"row",row.row) || !color(r,"ink",row.ink,0x737373) ||
                        !color(r,"fill",row.fill,-1) || !string(r,"mark",row.mark) || row.mark.size()>8) return false;
                    i.code_rows.emplace(row.row,std::move(row));
                }
            }
            if (code.contains("spans")) {
                const auto& spans=code["spans"];
                if (!spans.is_array() || spans.size()>65536) return false;
                int previous=0;
                for (const auto& data:spans) {
                    Item::CodeSpan span{};
                    if (!data.is_object() || !scroll_integer(data,"begin",span.begin) || !scroll_integer(data,"end",span.end) ||
                        span.begin<previous || span.end<=span.begin || size_t(span.end)>i.value.size() ||
                        !color(data,"ink",span.ink,-1) || !color(data,"fill",span.fill,-1) || !color(data,"frame",span.frame,-1) || !string(data,"face",span.face) ||
                        (span.face!="" && span.face!="bold" && span.face!="italic" && span.face!="italic-bold") ||
                        (data.contains("underline") && !data["underline"].is_boolean())) return false;
                    span.underline=data.value("underline",false); previous=span.end; i.code_spans.push_back(span);
                }
            }
        }
        if (i.kind == "otp-input" && obj.contains("otpCells")) {
            if (!obj["otpCells"].is_number_integer() || obj["otpCells"] < 1 || obj["otpCells"] > 64 ||
                (obj.contains("observeInputFocus") && !obj["observeInputFocus"].is_boolean())) return false;
            i.otp_cells = obj["otpCells"].template get<int>();
            i.observe_input_focus = obj.value("observeInputFocus", false);
        }
        if (i.kind == "input") {
            if ((obj.contains("readOnly") && !obj["readOnly"].is_boolean()) ||
                (obj.contains("masked") && !obj["masked"].is_boolean()) ||
                !string(obj, "inputAlignment", i.input_alignment) ||
                !(i.input_alignment.empty() || i.input_alignment == "center" || i.input_alignment == "right")) return false;
            if (!string(obj, "inputPattern", i.input_pattern) || i.input_pattern.size() > 128 ||
                std::any_of(i.input_pattern.begin(), i.input_pattern.end(), [](unsigned char c) { return c < 32 || c > 126; }) ||
                (obj.contains("inputFraction") && (!obj["inputFraction"].is_number_integer() ||
                   obj["inputFraction"] < 0 || obj["inputFraction"] > 12 || !i.input_pattern.empty())) ||
                (obj.contains("observeInputFocus") && !obj["observeInputFocus"].is_boolean())) return false;
            i.input_fraction = obj.value("inputFraction", -1);
            i.observe_input_focus = obj.value("observeInputFocus", false);
            i.read_only = obj.value("readOnly", false);
            i.masked = obj.value("masked", false);
        }
        if (i.kind=="editor" && !string(obj,"keywords",i.keywords)) return false;
        if (i.kind == "slider")
        {
            auto limit = obj.find("maximum");
            if (limit == obj.end() || !limit->is_number_integer() || *limit < 1 || *limit > 65535 ||
                (obj.contains("rtl") && !obj["rtl"].is_boolean()))
                return false;
            i.maximum = limit->template get<int>();
            i.rtl = obj.value("rtl", false);
            // Decimal strings preserve inherited ("") and explicit zero.
            unsigned value = 0;
            for (char ch : i.value)
            {
                if (ch < '0' || ch > '9') return false;
                value = value * 10 + unsigned(ch - '0');
                if (value > unsigned(i.maximum)) return false;
            }
        }
        auto lines = obj.find("lines");
        if (lines == obj.end())
            return true;
        if (!lines->is_array())
            return false;
        for (const auto& record : *lines)
        {
            Line line{};
            if (!record.is_object() || !string(record, "text", line.text) || !number(record, "x", line.x, 0, true) ||
                !number(record, "baseline", line.baseline, 0, true) || !number(record, "width", line.width, -1))
                return false;
            i.lines.push_back(std::move(line));
        }
        return true;
    }

    // Borrowed for the duration of one inspection on the window thread.
    struct Surface
    {
        const Item* items;
        size_t count;
        const char* focus;
        size_t anchor, caret;
        int width, height;
        Uint64 revision;
        bool modal, locked, composing;
    };

    struct Command
    {
        enum Operation { None, Focus, Activate, Input, Replace, Dismiss } op;
        size_t index;
        const char* value;
    };
}
