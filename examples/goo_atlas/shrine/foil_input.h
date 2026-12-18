// Generated from goo_app/placement.
#pragma once
#include <math.h>
#include <string.h>
namespace foil_input {
    inline constexpr int primaryCount = 14;
    inline constexpr int faceCount = 20;
    inline constexpr int fallbackCount = 6;
    inline constexpr int emojiFace = 5;
    inline constexpr const char* fallback[] = { "inter-fallback", "NotoSansHebrew", "NotoNaskhArabic", "NotoSansDevanagari", "NotoSansSymbols", "NotoEmoji" };
    enum Key
    {
        Left,
        Right,
        Up,
        Down,
        PageUp,
        PageDown,
        Home,
        End,
        Return,
        Space,
        Escape,
        Tab,
        F10,
        Other
    };
    enum class Role
    {
        none,
        role_button,
        role_checkbox,
        role_radio,
        role_switch,
        role_tab,
        role_treeitem,
        role_option,
        role_menuitem,
        role_slider,
        role_combobox,
        role_textbox
    };
    enum class Edit
    {
        device,
        block,
        left,
        right,
        start,
        end,
        back,
        erase,
        all,
        copy,
        cut,
        paste
    };
    enum class Event
    {
        down,
        motion,
        release,
        key,
        project,
        blur,
        keyUp
    };
    struct Transition
    {
        double phase, action, focus, close;
    };
    enum class Command
    {
        device,
        binding,
        tab,
        move,
        peer,
        combo,
        adjust,
        activate,
        previous,
        next,
        consume,
        dismiss,
        window,
        select,
        slide,
        drag,
        read,
        hover,
        capture,
        vertical,
        horizontal,
        complete,
        cancel,
        retain,
        first,
        clear,
        restore,
        target,
        closeCombo,
        arm,
        members
    };
    inline bool checked(const char* v)
    {
        return !strcmp(v, "checkbox") || !strcmp(v, "switch") || !strcmp(v, "radio");
    }
    inline bool roving(const char* v)
    {
        return !strcmp(v, "tab") || !strcmp(v, "treeitem");
    }
    inline bool silent(const char* v)
    {
        return !strcmp(v, "drag") || !strcmp(v, "dismiss");
    }
    inline bool segmented(const char* v)
    {
        return !strcmp(v, "otp-input");
    }
    inline bool toggle(const char* v)
    {
        return !strcmp(v, "checkbox") || !strcmp(v, "switch");
    }
    inline bool edit(const char* v)
    {
        return !strcmp(v, "input") || !strcmp(v, "otp-input") || !strcmp(v, "editor") || !strcmp(v, "textarea");
    }
    inline bool document(const char* v)
    {
        return !strcmp(v, "textarea") || !strcmp(v, "editor");
    }
    inline bool picker(const char* v)
    {
        return !strcmp(v, "combobox");
    }
    inline bool option(const char* v)
    {
        return !strcmp(v, "combo-option");
    }
    inline bool exclusive(const char* v)
    {
        return !strcmp(v, "radio");
    }
    inline bool entry(const char* v)
    {
        return !strcmp(v, "member");
    }
    inline bool keepFocus(const char* v)
    {
        return !strcmp(v, "dismiss") || !strcmp(v, "modal-padding");
    }
    inline bool inset(const char* v)
    {
        return !strcmp(v, "base") || !strcmp(v, "component-slider");
    }
    inline int roleIndex(const char* v)
    {
        if (!strcmp(v, "button"))
            return 0;
        if (!strcmp(v, "checkbox"))
            return 1;
        if (!strcmp(v, "radio"))
            return 2;
        if (!strcmp(v, "switch"))
            return 3;
        if (!strcmp(v, "tab"))
            return 4;
        if (!strcmp(v, "treeitem"))
            return 5;
        if (!strcmp(v, "option"))
            return 6;
        if (!strcmp(v, "menuitem"))
            return 7;
        if (!strcmp(v, "slider"))
            return 8;
        if (!strcmp(v, "combobox"))
            return 9;
        if (!strcmp(v, "textbox"))
            return 10;
        return 11;
    }
    inline constexpr const char* actions[] = { "ignore", "open", "previous", "next", "confirm", "dismiss" };
    struct Shelf
    {
        double x, y, height, advance;
    };
    enum class Display
    {
        lines,
        image,
        check,
        skip,
        choice,
        range,
        field
    };
    struct PaintPart
    {
        double x, y, w, h, fill, radius, border, stroke, mark;
    };
    enum class Rewrite
    {
        reject,
        skip,
        copy,
        point,
        finish,
        insert,
        match
    };
    inline Transition step(
        double x0,
        double x1,
        double x2 = 0,
        double x3 = 0,
        double x4 = 0,
        double x5 = 0,
        double x6 = 0,
        double x7 = 0,
        double x8 = 0,
        double x9 = 0,
        double x10 = 0,
        double x11 = 0,
        double x12 = 0,
        double x13 = 0,
        double x14 = 0,
        double x15 = 0,
        double x16 = 0,
        double x17 = 0
    )
    {
        return {
            ((x0 < 1.0)
                 ? ((x1 < 1.0) ? ((x2 < 1.0) ? ((x7 < 1.0) ? 0.0 : 6.0)
                                             : ((((x3 < 1.0) ? ((x5 < 1.0) ? ((x6 < 1.0) ? 0.0 : 1.0) : 2.0) : ((x4 < 1.0) ? 3.0 : 4.0)) < 1.0)
                                                    ? ((x7 < 1.0) ? 1.0 : 6.0)
                                                    : (((x3 < 1.0) ? ((x5 < 1.0) ? ((x6 < 1.0) ? 0.0 : 1.0) : 2.0) : ((x4 < 1.0) ? 3.0 : 4.0)) + 1.0)))
                               : x1)
                 : ((x0 < 2.0) ? ((x2 < 1.0) ? x1
                                             : ((x1 < 6.0) ? x1
                                                           : ((x1 < 7.0) ? ((((6.0 < fmax(x3, x4)) ? ((x4 < x3) ? 2.0 : 1.0) : 0.0) < 1.0)
                                                                                ? 6.0
                                                                                : ((((6.0 < fmax(x3, x4)) ? ((x4 < x3) ? 2.0 : 1.0) : 0.0) < 2.0)
                                                                                       ? ((x5 < 1.0) ? 6.0 : 7.0)
                                                                                       : ((x6 < 1.0) ? 6.0 : 8.0)))
                                                                         : x1)))
                               : ((x0 < 3.0) ? ((x2 < 1.0) ? x1 : 0.0)
                                             : ((x0 < 4.0) ? x1 : ((x0 < 5.0) ? ((((x1 < 6.0) ? x2 : x9) < 1.0) ? 0.0 : x1) : ((x0 < 6.0) ? 0.0 : x1)))))),
            ((x0 < 1.0)
                 ? ((x1 < 1.0)
                        ? ((((x2 < 1.0) ? ((x7 < 1.0) ? 0.0 : 6.0)
                                        : ((((x3 < 1.0) ? ((x5 < 1.0) ? ((x6 < 1.0) ? 0.0 : 1.0) : 2.0) : ((x4 < 1.0) ? 3.0 : 4.0)) < 1.0)
                                               ? ((x7 < 1.0) ? 1.0 : 6.0)
                                               : (((x3 < 1.0) ? ((x5 < 1.0) ? ((x6 < 1.0) ? 0.0 : 1.0) : 2.0) : ((x4 < 1.0) ? 3.0 : 4.0)) + 1.0))) < 1.0)
                               ? 0.0
                               : ((((x2 < 1.0) ? ((x7 < 1.0) ? 0.0 : 6.0)
                                               : ((((x3 < 1.0) ? ((x5 < 1.0) ? ((x6 < 1.0) ? 0.0 : 1.0) : 2.0) : ((x4 < 1.0) ? 3.0 : 4.0)) < 1.0)
                                                      ? ((x7 < 1.0) ? 1.0 : 6.0)
                                                      : (((x3 < 1.0) ? ((x5 < 1.0) ? ((x6 < 1.0) ? 0.0 : 1.0) : 2.0) : ((x4 < 1.0) ? 3.0 : 4.0)) + 1.0))) < 2.0)
                                      ? 18.0
                                      : ((((x2 < 1.0)
                                               ? ((x7 < 1.0) ? 0.0 : 6.0)
                                               : ((((x3 < 1.0) ? ((x5 < 1.0) ? ((x6 < 1.0) ? 0.0 : 1.0) : 2.0) : ((x4 < 1.0) ? 3.0 : 4.0)) < 1.0)
                                                      ? ((x7 < 1.0) ? 1.0 : 6.0)
                                                      : (((x3 < 1.0) ? ((x5 < 1.0) ? ((x6 < 1.0) ? 0.0 : 1.0) : 2.0) : ((x4 < 1.0) ? 3.0 : 4.0)) + 1.0))) < 3.0)
                                             ? 13.0
                                             : ((((x2 < 1.0) ? ((x7 < 1.0) ? 0.0 : 6.0)
                                                             : ((((x3 < 1.0) ? ((x5 < 1.0) ? ((x6 < 1.0) ? 0.0 : 1.0) : 2.0) : ((x4 < 1.0) ? 3.0 : 4.0)) < 1.0)
                                                                    ? ((x7 < 1.0) ? 1.0 : 6.0)
                                                                    : (((x3 < 1.0) ? ((x5 < 1.0) ? ((x6 < 1.0) ? 0.0 : 1.0) : 2.0) : ((x4 < 1.0) ? 3.0 : 4.0)) +
                                                                       1.0))) < 4.0)
                                                    ? 14.0
                                                    : ((((x2 < 1.0)
                                                             ? ((x7 < 1.0) ? 0.0 : 6.0)
                                                             : ((((x3 < 1.0) ? ((x5 < 1.0) ? ((x6 < 1.0) ? 0.0 : 1.0) : 2.0) : ((x4 < 1.0) ? 3.0 : 4.0)) < 1.0)
                                                                    ? ((x7 < 1.0) ? 1.0 : 6.0)
                                                                    : (((x3 < 1.0) ? ((x5 < 1.0) ? ((x6 < 1.0) ? 0.0 : 1.0) : 2.0) : ((x4 < 1.0) ? 3.0 : 4.0)) +
                                                                       1.0))) < 5.0)
                                                           ? 15.0
                                                           : ((((x2 < 1.0) ? ((x7 < 1.0) ? 0.0 : 6.0)
                                                                           : ((((x3 < 1.0) ? ((x5 < 1.0) ? ((x6 < 1.0) ? 0.0 : 1.0) : 2.0)
                                                                                           : ((x4 < 1.0) ? 3.0 : 4.0)) < 1.0)
                                                                                  ? ((x7 < 1.0) ? 1.0 : 6.0)
                                                                                  : (((x3 < 1.0) ? ((x5 < 1.0) ? ((x6 < 1.0) ? 0.0 : 1.0) : 2.0)
                                                                                                 : ((x4 < 1.0) ? 3.0 : 4.0)) +
                                                                                     1.0))) < 6.0)
                                                                  ? 16.0
                                                                  : 18.0))))))
                        : 0.0)
                 : ((x0 < 2.0)
                        ? ((x1 < 1.0)
                               ? ((x7 < 1.0) ? 17.0 : 0.0)
                               : ((x2 < 1.0)
                                      ? 0.0
                                      : ((((x1 < 6.0) ? x1
                                                      : ((x1 < 7.0) ? ((((6.0 < fmax(x3, x4)) ? ((x4 < x3) ? 2.0 : 1.0) : 0.0) < 1.0)
                                                                           ? 6.0
                                                                           : ((((6.0 < fmax(x3, x4)) ? ((x4 < x3) ? 2.0 : 1.0) : 0.0) < 2.0)
                                                                                  ? ((x5 < 1.0) ? 6.0 : 7.0)
                                                                                  : ((x6 < 1.0) ? 6.0 : 8.0)))
                                                                    : x1)) < 1.0)
                                             ? 0.0
                                             : ((((x1 < 6.0) ? x1
                                                             : ((x1 < 7.0) ? ((((6.0 < fmax(x3, x4)) ? ((x4 < x3) ? 2.0 : 1.0) : 0.0) < 1.0)
                                                                                  ? 6.0
                                                                                  : ((((6.0 < fmax(x3, x4)) ? ((x4 < x3) ? 2.0 : 1.0) : 0.0) < 2.0)
                                                                                         ? ((x5 < 1.0) ? 6.0 : 7.0)
                                                                                         : ((x6 < 1.0) ? 6.0 : 8.0)))
                                                                           : x1)) < 2.0)
                                                    ? 0.0
                                                    : ((((x1 < 6.0) ? x1
                                                                    : ((x1 < 7.0) ? ((((6.0 < fmax(x3, x4)) ? ((x4 < x3) ? 2.0 : 1.0) : 0.0) < 1.0)
                                                                                         ? 6.0
                                                                                         : ((((6.0 < fmax(x3, x4)) ? ((x4 < x3) ? 2.0 : 1.0) : 0.0) < 2.0)
                                                                                                ? ((x5 < 1.0) ? 6.0 : 7.0)
                                                                                                : ((x6 < 1.0) ? 6.0 : 8.0)))
                                                                                  : x1)) < 3.0)
                                                           ? 13.0
                                                           : ((((x1 < 6.0)
                                                                    ? x1
                                                                    : ((x1 < 7.0) ? ((((6.0 < fmax(x3, x4)) ? ((x4 < x3) ? 2.0 : 1.0) : 0.0) < 1.0)
                                                                                         ? 6.0
                                                                                         : ((((6.0 < fmax(x3, x4)) ? ((x4 < x3) ? 2.0 : 1.0) : 0.0) < 2.0)
                                                                                                ? ((x5 < 1.0) ? 6.0 : 7.0)
                                                                                                : ((x6 < 1.0) ? 6.0 : 8.0)))
                                                                                  : x1)) < 4.0)
                                                                  ? 14.0
                                                                  : ((((x1 < 6.0)
                                                                           ? x1
                                                                           : ((x1 < 7.0)
                                                                                  ? ((((6.0 < fmax(x3, x4)) ? ((x4 < x3) ? 2.0 : 1.0) : 0.0) < 1.0)
                                                                                         ? 6.0
                                                                                         : ((((6.0 < fmax(x3, x4)) ? ((x4 < x3) ? 2.0 : 1.0) : 0.0) < 2.0)
                                                                                                ? ((x5 < 1.0) ? 6.0 : 7.0)
                                                                                                : ((x6 < 1.0) ? 6.0 : 8.0)))
                                                                                  : x1)) < 5.0)
                                                                         ? 15.0
                                                                         : ((((x1 < 6.0)
                                                                                  ? x1
                                                                                  : ((x1 < 7.0)
                                                                                         ? ((((6.0 < fmax(x3, x4)) ? ((x4 < x3) ? 2.0 : 1.0) : 0.0) < 1.0)
                                                                                                ? 6.0
                                                                                                : ((((6.0 < fmax(x3, x4)) ? ((x4 < x3) ? 2.0 : 1.0) : 0.0) <
                                                                                                    2.0)
                                                                                                       ? ((x5 < 1.0) ? 6.0 : 7.0)
                                                                                                       : ((x6 < 1.0) ? 6.0 : 8.0)))
                                                                                         : x1)) < 6.0)
                                                                                ? 16.0
                                                                                : ((((x1 < 6.0)
                                                                                         ? x1
                                                                                         : ((x1 < 7.0)
                                                                                                ? ((((6.0 < fmax(x3, x4)) ? ((x4 < x3) ? 2.0 : 1.0) : 0.0) <
                                                                                                    1.0)
                                                                                                       ? 6.0
                                                                                                       : ((((6.0 < fmax(x3, x4)) ? ((x4 < x3) ? 2.0 : 1.0)
                                                                                                                                 : 0.0) < 2.0)
                                                                                                              ? ((x5 < 1.0) ? 6.0 : 7.0)
                                                                                                              : ((x6 < 1.0) ? 6.0 : 8.0)))
                                                                                                : x1)) < 7.0)
                                                                                       ? 0.0
                                                                                       : ((((x1 < 6.0) ? x1
                                                                                                       : ((x1 < 7.0) ? ((((6.0 < fmax(x3, x4))
                                                                                                                              ? ((x4 < x3) ? 2.0 : 1.0)
                                                                                                                              : 0.0) < 1.0)
                                                                                                                            ? 6.0
                                                                                                                            : ((((6.0 < fmax(x3, x4))
                                                                                                                                     ? ((x4 < x3) ? 2.0 : 1.0)
                                                                                                                                     : 0.0) < 2.0)
                                                                                                                                   ? ((x5 < 1.0) ? 6.0 : 7.0)
                                                                                                                                   : ((x6 < 1.0) ? 6.0 : 8.0)))
                                                                                                                     : x1)) < 8.0)
                                                                                              ? 19.0
                                                                                              : 20.0))))))))))
                        : ((x0 < 3.0)
                               ? (((x2 * x1) < 1.0)
                                      ? 0.0
                                      : ((x1 < 7.0)
                                             ? ((((x3 < 1.0)
                                                      ? ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 2.0)
                                                             ? ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 1.0) ? ((x4 < 1.0) ? 0.0 : 1.0) : ((x5 < 1.0) ? 0.0 : 2.0))
                                                             : ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 3.0) ? 3.0 : 4.0))
                                                      : ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 3.0) ? 0.0
                                                                                                 : ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 4.0) ? 4.0 : 5.0))) <
                                                 1.0)
                                                    ? 0.0
                                                    : ((((x3 < 1.0) ? ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 2.0)
                                                                           ? ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 1.0) ? ((x4 < 1.0) ? 0.0 : 1.0)
                                                                                                                      : ((x5 < 1.0) ? 0.0 : 2.0))
                                                                           : ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 3.0) ? 3.0 : 4.0))
                                                                    : ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 3.0)
                                                                           ? 0.0
                                                                           : ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 4.0) ? 4.0 : 5.0))) < 2.0)
                                                           ? 7.0
                                                           : ((((x3 < 1.0) ? ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 2.0)
                                                                                  ? ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 1.0) ? ((x4 < 1.0) ? 0.0 : 1.0)
                                                                                                                             : ((x5 < 1.0) ? 0.0 : 2.0))
                                                                                  : ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 3.0) ? 3.0 : 4.0))
                                                                           : ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 3.0)
                                                                                  ? 0.0
                                                                                  : ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 4.0) ? 4.0 : 5.0))) < 3.0)
                                                                  ? 13.0
                                                                  : ((((x3 < 1.0) ? ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 2.0)
                                                                                         ? ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 1.0) ? ((x4 < 1.0) ? 0.0 : 1.0)
                                                                                                                                    : ((x5 < 1.0) ? 0.0 : 2.0))
                                                                                         : ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 3.0) ? 3.0 : 4.0))
                                                                                  : ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 3.0)
                                                                                         ? 0.0
                                                                                         : ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 4.0) ? 4.0 : 5.0))) < 4.0)
                                                                         ? 14.0
                                                                         : ((((x3 < 1.0)
                                                                                  ? ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 2.0)
                                                                                         ? ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 1.0) ? ((x4 < 1.0) ? 0.0 : 1.0)
                                                                                                                                    : ((x5 < 1.0) ? 0.0 : 2.0))
                                                                                         : ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 3.0) ? 3.0 : 4.0))
                                                                                  : ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 3.0)
                                                                                         ? 0.0
                                                                                         : ((((x1 < 6.0) ? (x1 - 1.0) : 0.0) < 4.0) ? 4.0 : 5.0))) < 5.0)
                                                                                ? 21.0
                                                                                : 22.0)))))
                                             : 0.0))
                               : ((x0 < 4.0)
                                      ? ((x6 < 1.0)
                                             ? ((x14 < 1.0)
                                                    ? (((((x15 < 1.0) ? 0.0 : ((x2 < 8.0) ? 0.0 : ((x2 < 10.0) ? 1.0 : 0.0))) *
                                                         ((((x6 < 1.0) ? ((((x2 < 11.0) ? 0.0 : ((x2 < 12.0) ? 1.0 : 0.0)) < 1.0)
                                                                              ? ((x3 < 1.0) ? (((x5 * (x10 * x11)) < 1.0) ? 3.0 : 0.0) : 1.0)
                                                                              : ((x4 < 1.0) ? ((x3 < 1.0) ? 2.0 : 1.0) : 2.0))
                                                                       : 0.0) < 3.0)
                                                              ? 0.0
                                                              : 1.0)) < 1.0)
                                                           ? ((((x6 < 1.0) ? ((((x2 < 11.0) ? 0.0 : ((x2 < 12.0) ? 1.0 : 0.0)) < 1.0)
                                                                                  ? ((x3 < 1.0) ? (((x5 * (x10 * x11)) < 1.0) ? 3.0 : 0.0) : 1.0)
                                                                                  : ((x4 < 1.0) ? ((x3 < 1.0) ? 2.0 : 1.0) : 2.0))
                                                                           : 0.0) < 3.0)
                                                                  ? ((x6 < 1.0) ? ((((x2 < 11.0) ? 0.0 : ((x2 < 12.0) ? 1.0 : 0.0)) < 1.0)
                                                                                       ? ((x3 < 1.0) ? (((x5 * (x10 * x11)) < 1.0) ? 3.0 : 0.0) : 1.0)
                                                                                       : ((x4 < 1.0) ? ((x3 < 1.0) ? 2.0 : 1.0) : 2.0))
                                                                                : 0.0)
                                                                  : ((((x2 < 10.0) ? 0.0 : ((x2 < 11.0) ? 1.0 : 0.0)) < 1.0)
                                                                         ? (((x16 * ((x2 < 2.0) ? 0.0 : ((x2 < 4.0) ? 1.0 : 0.0))) < 1.0)
                                                                                ? ((x7 < 1.0)
                                                                                       ? (((x8 *
                                                                                            ((x2 < 2.0)
                                                                                                 ? 0.0
                                                                                                 : ((x2 < 4.0)
                                                                                                        ? 1.0
                                                                                                        : ((x2 < 10.0)
                                                                                                               ? ((x2 < 8.0) ? 0.0 : ((x2 < 9.0) ? 1.0 : 0.0))
                                                                                                               : ((x2 < 11.0) ? 1.0 : 0.0))))) < 1.0)
                                                                                              ? ((x9 < 1.0)
                                                                                                     ? ((x10 < 1.0)
                                                                                                            ? ((x12 < 1.0)
                                                                                                                   ? ((x2 < 4.0)
                                                                                                                          ? 0.0
                                                                                                                          : ((x2 < 5.0)
                                                                                                                                 ? 8.0
                                                                                                                                 : ((x2 < 6.0) ? 9.0 : 0.0)))
                                                                                                                   : ((x2 < 8.0)
                                                                                                                          ? ((x2 < 4.0)
                                                                                                                                 ? 0.0
                                                                                                                                 : ((x2 < 5.0)
                                                                                                                                        ? 8.0
                                                                                                                                        : ((x2 < 6.0) ? 9.0
                                                                                                                                                      : 0.0)))
                                                                                                                          : ((x2 < 10.0)
                                                                                                                                 ? ((x13 < 1.0) ? 7.0 : 10.0)
                                                                                                                                 : 0.0)))
                                                                                                            : ((x11 < 1.0)
                                                                                                                   ? ((((x2 < 8.0)
                                                                                                                            ? 0.0
                                                                                                                            : ((x2 < 9.0) ? 1.0 : 0.0)) < 1.0)
                                                                                                                          ? ((x2 < 4.0)
                                                                                                                                 ? 0.0
                                                                                                                                 : ((x2 < 5.0)
                                                                                                                                        ? 8.0
                                                                                                                                        : ((x2 < 6.0) ? 9.0
                                                                                                                                                      : 0.0)))
                                                                                                                          : 10.0)
                                                                                                                   : ((x2 < 2.0) ? 0.0
                                                                                                                                 : ((x2 < 8.0) ? 3.0 : 0.0))))
                                                                                                     : ((x2 < 8.0) ? 6.0 : 0.0))
                                                                                              : 5.0)
                                                                                       : ((fmax(x4, x5) < 1.0)
                                                                                              ? ((x2 < 4.0)
                                                                                                     ? 4.0
                                                                                                     : ((x2 < 8.0)
                                                                                                            ? ((x2 < 4.0)
                                                                                                                   ? 0.0
                                                                                                                   : ((x2 < 5.0) ? 8.0
                                                                                                                                 : ((x2 < 6.0) ? 9.0 : 0.0)))
                                                                                                            : ((x2 < 10.0)
                                                                                                                   ? ((x2 < 8.0)
                                                                                                                          ? ((x2 < 4.0)
                                                                                                                                 ? 0.0
                                                                                                                                 : ((x2 < 5.0)
                                                                                                                                        ? 8.0
                                                                                                                                        : ((x2 < 6.0) ? 9.0
                                                                                                                                                      : 0.0)))
                                                                                                                          : ((x2 < 10.0)
                                                                                                                                 ? ((x13 < 1.0) ? 7.0 : 10.0)
                                                                                                                                 : 0.0))
                                                                                                                   : 0.0)))
                                                                                              : 0.0))
                                                                                : 30.0)
                                                                         : ((x8 < 1.0)
                                                                                ? 11.0
                                                                                : (((x16 * ((x2 < 2.0) ? 0.0 : ((x2 < 4.0) ? 1.0 : 0.0))) < 1.0)
                                                                                       ? ((x7 < 1.0)
                                                                                              ? (((x8 *
                                                                                                   ((x2 < 2.0)
                                                                                                        ? 0.0
                                                                                                        : ((x2 < 4.0)
                                                                                                               ? 1.0
                                                                                                               : ((x2 < 10.0)
                                                                                                                      ? ((x2 < 8.0) ? 0.0
                                                                                                                                    : ((x2 < 9.0) ? 1.0 : 0.0))
                                                                                                                      : ((x2 < 11.0) ? 1.0 : 0.0))))) < 1.0)
                                                                                                     ? ((x9 < 1.0)
                                                                                                            ? ((x10 < 1.0)
                                                                                                                   ? ((x12 < 1.0)
                                                                                                                          ? ((x2 < 4.0)
                                                                                                                                 ? 0.0
                                                                                                                                 : ((x2 < 5.0)
                                                                                                                                        ? 8.0
                                                                                                                                        : ((x2 < 6.0) ? 9.0
                                                                                                                                                      : 0.0)))
                                                                                                                          : ((x2 < 8.0)
                                                                                                                                 ? ((x2 < 4.0)
                                                                                                                                        ? 0.0
                                                                                                                                        : ((x2 < 5.0)
                                                                                                                                               ? 8.0
                                                                                                                                               : ((x2 < 6.0)
                                                                                                                                                      ? 9.0
                                                                                                                                                      : 0.0)))
                                                                                                                                 : ((x2 < 10.0)
                                                                                                                                        ? ((x13 < 1.0) ? 7.0
                                                                                                                                                       : 10.0)
                                                                                                                                        : 0.0)))
                                                                                                                   : ((x11 < 1.0)
                                                                                                                          ? ((((x2 < 8.0)
                                                                                                                                   ? 0.0
                                                                                                                                   : ((x2 < 9.0) ? 1.0 : 0.0)) <
                                                                                                                              1.0)
                                                                                                                                 ? ((x2 < 4.0)
                                                                                                                                        ? 0.0
                                                                                                                                        : ((x2 < 5.0)
                                                                                                                                               ? 8.0
                                                                                                                                               : ((x2 < 6.0)
                                                                                                                                                      ? 9.0
                                                                                                                                                      : 0.0)))
                                                                                                                                 : 10.0)
                                                                                                                          : ((x2 < 2.0)
                                                                                                                                 ? 0.0
                                                                                                                                 : ((x2 < 8.0) ? 3.0 : 0.0))))
                                                                                                            : ((x2 < 8.0) ? 6.0 : 0.0))
                                                                                                     : 5.0)
                                                                                              : ((fmax(x4, x5) < 1.0)
                                                                                                     ? ((x2 < 4.0)
                                                                                                            ? 4.0
                                                                                                            : ((x2 < 8.0)
                                                                                                                   ? ((x2 < 4.0)
                                                                                                                          ? 0.0
                                                                                                                          : ((x2 < 5.0)
                                                                                                                                 ? 8.0
                                                                                                                                 : ((x2 < 6.0) ? 9.0 : 0.0)))
                                                                                                                   : ((x2 < 10.0)
                                                                                                                          ? ((x2 < 8.0)
                                                                                                                                 ? ((x2 < 4.0)
                                                                                                                                        ? 0.0
                                                                                                                                        : ((x2 < 5.0)
                                                                                                                                               ? 8.0
                                                                                                                                               : ((x2 < 6.0)
                                                                                                                                                      ? 9.0
                                                                                                                                                      : 0.0)))
                                                                                                                                 : ((x2 < 10.0)
                                                                                                                                        ? ((x13 < 1.0) ? 7.0
                                                                                                                                                       : 10.0)
                                                                                                                                        : 0.0))
                                                                                                                          : 0.0)))
                                                                                                     : 0.0))
                                                                                       : 30.0))))
                                                           : ((x13 < 1.0) ? 29.0 : 10.0))
                                                    : ((x13 < 1.0) ? 12.0 : 10.0))
                                             : 0.0)
                                      : ((x0 < 5.0)
                                             ? ((x3 < 1.0) ? (((x5 * x6) < 1.0) ? ((x7 < 1.0) ? ((x8 < 1.0) ? 25.0 : 24.0) : 23.0) : 26.0)
                                                           : ((x4 < 1.0) ? ((x8 < 1.0) ? 25.0 : ((x7 < 1.0) ? ((x8 < 1.0) ? 25.0 : 24.0) : 23.0)) : 27.0))
                                             : ((x0 < 6.0) ? ((x2 < 1.0) ? ((x3 < 1.0) ? 0.0 : 11.0) : 28.0)
                                                           : ((x2 < 1.0) ? 0.0 : ((x3 < 1.0) ? 0.0 : ((x4 < 1.0) ? 7.0 : 0.0))))))))),
            ((x0 < 1.0)
                 ? ((x1 < 1.0) ? ((x8 < 1.0) ? 1.0 : 0.0) : 0.0)
                 : ((x0 < 2.0)
                        ? 0.0
                        : ((x0 < 3.0)
                               ? 0.0
                               : ((x0 < 4.0) ? ((x6 < 1.0) ? ((x2 < 10.0) ? ((x10 < 1.0) ? 1.0 : 0.0) : ((x2 < 11.0) ? 0.0 : ((x2 < 13.0) ? 1.0 : 0.0))) : 0.0)
                                             : ((x0 < 5.0) ? 0.0 : ((x0 < 6.0) ? 0.0 : 0.0)))))),
            ((x0 < 1.0) ? ((x1 < 1.0) ? x9 : 0.0)
                        : ((x0 < 2.0) ? 0.0
                                      : ((x0 < 3.0) ? 0.0
                                                    : ((x0 < 4.0) ? (((x2 < 11.0) ? 0.0 : ((x2 < 12.0) ? 1.0 : 0.0)) * (x8 * x17))
                                                                  : ((x0 < 5.0) ? 0.0 : ((x0 < 6.0) ? 0.0 : 0.0))))))
        };
    }
    inline double wheelAxis(double x0, double x1, double x2)
    {
        return ((x2 < 1.0) ? ((x1 < x0) ? 1.0 : 0.0) : 1.0);
    }
    inline double scope(double x0, double x1, double x2)
    {
        return ((x0 < 1.0) ? 1.0 : fmax(x1, x2));
    }
    inline double cursor(double x0, double x1, double x2, double x3)
    {
        return ((fmax(x0, x1) < 1.0) ? ((x2 < 1.0) ? ((x3 < 1.0) ? 0.0 : 3.0) : 2.0) : 1.0);
    }
    inline double hover(double x0, double x1, double x2)
    {
        return ((x0 < 1.0) ? ((x2 < 1.0) ? x1 : 0.0) : 1.0);
    }
    inline double survives(double x0, double x1, double x2, double x3, double x4, double x5)
    {
        return ((x0 * x1) * (x2 * ((x3 < 1.0) ? 1.0 : fmax(x4, x5))));
    }
    inline double editable(double x0, double x1, double x2, double x3)
    {
        return fmax(x0, (x1 * (x2 * x3)));
    }
    inline double focusable(double x0, double x1, double x2)
    {
        return (x0 * fmax(x1, x2));
    }
    inline double binds(double x0, double x1, double x2, double x3, double x4, double x5, double x6)
    {
        return ((fmax(x3, fmax(x1, x2)) * x0) * ((x4 < 1.0) ? 1.0 : fmax(x5, x6)));
    }
    inline double travel(double x0, double x1, double x2, double x3, double x4, double x5)
    {
        return (((x3 * ((x4 < 1.0) ? 1.0 : fmax(x5, 0.0))) < 1.0) ? x0 : fmax(0.0, fmin((x0 + x1), x2)));
    }
    inline double semantic(double x0, double x1, double x2, double x3)
    {
        return ((x2 < 1.0) ? ((((x0 < 1.0) ? x3 : 0.0) < 1.0) ? (1.0 + ((x1 < 11.0) ? x1 : ((x0 < 11.0) ? x0 : 0.0))) : 0.0) : (1.0 + 10.0));
    }
    inline double expose(double x0, double x1, double x2, double x3, double x4, double x5)
    {
        return (fmax(x0, fmax(x1, x2)) * fmax(x5, fmax(x3, x4)));
    }
    inline double candidate(double x0, double x1, double x2, double x3, double x4, double x5, double x6, double x7, double x8, double x9, double x10)
    {
        return (
            x5 *
            ((x8 < 1.0)
                 ? ((x9 < 1.0) ? (((x6 * x7) < 1.0) ? ((x0 < 1.0) ? 0.0 : ((x1 < 1.0) ? 0.0 : ((x2 < 1.0) ? ((x3 < 1.0) ? 1.0 : x4) : 0.0))) : 0.0)
                               : ((((x6 * x7) < 1.0) ? ((x0 < 1.0) ? 0.0 : ((x1 < 1.0) ? 0.0 : ((x2 < 1.0) ? ((x3 < 1.0) ? 1.0 : x4) : 0.0))) : 0.0) * x10))
                 : ((x6 < 1.0) ? 0.0 : (2.0 * ((x0 < 1.0) ? 0.0 : ((1.0 < 1.0) ? 0.0 : ((x2 < 1.0) ? ((x3 < 1.0) ? 1.0 : x4) : 0.0))))))
        );
    }
    inline double keep(double x0, double x1)
    {
        return fmax(x0, x1);
    }
    inline double outside(double x0, double x1, double x2, double x3)
    {
        return ((fmax(x2, x3) < 1.0) ? (x0 * x1) : 0.0);
    }
    inline double anchor(double x0, double x1, double x2)
    {
        return ((x2 < 1.0) ? x1 : x0);
    }
    inline double wheel(double x0, double x1, double x2, double x3)
    {
        return (x0 * ((x1 < 1.0) ? 1.0 : ((x1 < 2.0) ? x2 : x3)));
    }
    inline double press(double x0, double x1, double x2, double x3, double x4, double x5)
    {
        return (
            (x0 < 1.0) ? ((x1 < 1.0) ? ((x2 < 1.0) ? ((x3 < 1.0) ? ((x4 < 1.0) ? 1.0 : ((x5 < 1.0) ? 1.0 : 0.0)) : ((x5 < 1.0) ? 3.0 : 4.0)) : 1.0) : 2.0) : 5.0
        );
    }
    inline double combo(double x0, double x1)
    {
        return ((x1 < 1.0) ? ((x0 < 10.0) ? 1.0 : 0.0) : ((x0 < 3.0) ? 2.0 : ((x0 < 4.0) ? 3.0 : ((x0 < 10.0) ? 4.0 : 5.0))));
    }
    inline double direction(double x0, double x1)
    {
        return ((x0 < 2.0) ? ((x0 < 1.0) ? ((x1 < 1.0) ? 0.0 : 1.0) : ((x1 < 1.0) ? 1.0 : 0.0)) : ((x0 < 3.0) ? 0.0 : 1.0));
    }
    inline double cycle(double x0, double x1, double x2)
    {
        return ((x1 < 1.0) ? (((x0 + 1.0) < x2) ? (x0 + 1.0) : 0.0) : ((x0 < 1.0) ? (x2 - 1.0) : (x0 - 1.0)));
    }
    inline double scroll(double x0, double x1, double x2)
    {
        return floor(((1.0 / 2.0) + fmax(0.0, fmin((x0 + x1), x2))));
    }
    inline double edge(double x0, double x1, double x2)
    {
        return ((x0 < x1) ? (x0 - x1) : ((x0 < x2) ? 0.0 : ((x0 - x2) + 1.0)));
    }
    inline double delay(double x0)
    {
        return fmax(20.0, (85.0 - x0));
    }
    inline double cells(double x0, double x1)
    {
        return ((x0 < 1.0) ? 0.0 : ((x1 < 1.0) ? 6.0 : x1));
    }
    inline double capacity(double x0, double x1, double x2)
    {
        return ((x0 < 1.0) ? x0 : fmax(x0, fmin(x1, x2)));
    }
    inline double editKey(double x0, double x1, double x2)
    {
        return (
            (x2 < 1.0) ? ((x0 < 6.0) ? ((x0 < 4.0) ? ((x0 < 2.0) ? ((((x0 < 0.0) ? 0.0 : ((x0 < 1.0) ? 1.0 : 0.0)) < 1.0) ? 3.0 : 2.0)
                                                                 : ((((x0 < 2.0) ? 0.0 : ((x0 < 3.0) ? 1.0 : 0.0)) < 1.0) ? 5.0 : 4.0))
                                                   : ((((x0 < 4.0) ? 0.0 : ((x0 < 5.0) ? 1.0 : 0.0)) < 1.0) ? 7.0 : 6.0))
                                     : ((x1 < 1.0) ? 0.0
                                                   : ((((x0 < 6.0) ? 0.0 : ((x0 < 7.0) ? 1.0 : 0.0)) < 1.0)
                                                          ? ((((x0 < 7.0) ? 0.0 : ((x0 < 8.0) ? 1.0 : 0.0)) < 1.0)
                                                                 ? ((((x0 < 8.0) ? 0.0 : ((x0 < 9.0) ? 1.0 : 0.0)) < 1.0)
                                                                        ? ((((x0 < 9.0) ? 0.0 : ((x0 < 10.0) ? 1.0 : 0.0)) < 1.0) ? 0.0 : 11.0)
                                                                        : 10.0)
                                                                 : 9.0)
                                                          : 8.0)))
                       : ((((x0 < 4.0) ? 0.0 : ((x0 < 5.0) ? 1.0 : 0.0)) < 1.0)
                              ? ((x0 < 6.0) ? 1.0 : ((x1 < 1.0) ? 0.0 : ((((x0 < 9.0) ? 0.0 : ((x0 < 10.0) ? 1.0 : 0.0)) < 1.0) ? 1.0 : 11.0)))
                              : 6.0)
        );
    }
    inline double focusAt(double x0, double x1)
    {
        return ((x1 < 1.0) ? x0 : 0.0);
    }
    inline double endpoint(double x0, double x1, double x2)
    {
        return ((x2 < 1.0) ? fmax(0.0, fmin(x0, x1)) : x1);
    }
    inline double tokenEdge(double x0, double x1, double x2, double x3)
    {
        return ((x1 < x0) ? ((x0 < x2) ? ((x3 < 1.0) ? ((x0 < ((x1 + x2) / 2.0)) ? x1 : x2) : ((x3 < 2.0) ? x1 : x2)) : x0) : x0);
    }
    inline double foldEdge(double x0, double x1, double x2, double x3)
    {
        return ((x2 < x0) ? ((x1 < x0) ? x3 : x2) : x0);
    }
    inline double horizontal(double x0, double x1, double x2, double x3, double x4)
    {
        return ((x3 < 1.0) ? ((x0 < x1) ? ((x2 < 1.0) ? x0 : x1) : x4) : x4);
    }
    inline double caretRow(double x0, double x1, double x2, double x3)
    {
        return ((x0 < 4.0) ? ((x0 < 3.0) ? (x1 - 1.0) : (x1 + 1.0)) : ((x0 < 6.0) ? fmax(0.0, fmin(((x0 < 5.0) ? (x1 - x2) : (x1 + x2)), (x3 - 1.0))) : x1));
    }
    inline double caretPosition(double x0, double x1, double x2, double x3, double x4, double x5, double x6)
    {
        return ((x1 < 0.0) ? 0.0 : ((x1 < x2) ? ((x0 < 6.0) ? x6 : ((x0 < 7.0) ? x4 : x5)) : x3));
    }
    inline double caretColumn(double x0, double x1)
    {
        return ((x0 < 6.0) ? (x1 + 1.0) : 0.0);
    }
    inline double upstream(double x0, double x1, double x2)
    {
        return ((x1 < x2) ? 0.0 : ((x2 < x1) ? 0.0 : x0));
    }
    inline double preferStop(double x0, double x1, double x2, double x3, double x4, double x5)
    {
        return ((x0 < 1.0) ? (x3 * fmax(x4, x5)) : (x2 * fmax(x4, x1)));
    }
    inline double hitRow(double x0, double x1, double x2, double x3, double x4)
    {
        return fmax(x3, fmin((x3 + floor(((x0 - x1) / x2))), x4));
    }
    inline double pointAt(double x0, double x1, double x2, double x3, double x4, double x5)
    {
        return ((x0 < x1) ? x3 : ((x0 < x2) ? x5 : x4));
    }
    inline double inside(double x0, double x1, double x2, double x3, double x4, double x5)
    {
        return ((x1 < x3) ? 0.0 : ((x1 < (x3 + x5)) ? ((x0 < x2) ? 0.0 : ((x0 < (x2 + x4)) ? 1.0 : 0.0)) : 0.0));
    }
    inline double before(double x0, double x1, double x2)
    {
        return ((x0 < ((x1 + x2) / 2.0)) ? 1.0 : 0.0);
    }
    inline double distance(double x0, double x1, double x2, double x3, double x4, double x5)
    {
        return ((10000.0 * fmax(((x3 + floor((x5 / 2.0))) - x1), (x1 - (x3 + floor((x5 / 2.0)))))) + fmax(0.0, fmax((x2 - x0), (x0 - (x2 + x4)))));
    }
    inline double thumbInset(double x0, double x1, double x2)
    {
        return ((x2 < 1.0) ? fmin(7.0, fmin(((x0 / 2.0) / 2.0), ((x1 * 7.0) / 20.0))) : 0.0);
    }
    inline double track(double x0, double x1, double x2, double x3, double x4)
    {
        return floor((((fmax(0.0, fmin(((x3 < 1.0) ? (x0 - x1) : (x2 - x0)), (x2 - x1))) * x4) + ((x2 - x1) / 2.0)) / ((0.0 < (x2 - x1)) ? (x2 - x1) : 1.0)));
    }
    inline double adjust(double x0, double x1, double x2, double x3)
    {
        return fmax(
            0.0,
            fmin(
                ((x0 < 4.0)
                     ? ((x0 < 2.0) ? ((x0 < 1.0) ? ((x2 < 1.0) ? (x1 - 1.0) : (x1 + 1.0)) : ((x2 < 1.0) ? (x1 + 1.0) : (x1 - 1.0)))
                                   : ((x0 < 3.0) ? (x1 + 1.0) : (x1 - 1.0)))
                     : ((x0 < 6.0) ? ((x0 < 5.0) ? (x1 + fmax(1.0, floor((x3 / 10.0)))) : (x1 - fmax(1.0, floor((x3 / 10.0))))) : ((x0 < 7.0) ? 0.0 : x3))),
                x3
            )
        );
    }
    inline double displayOp(double x0, double x1, double x2, double x3, double x4, double x5)
    {
        return ((x0 < 1.0) ? ((x1 < 1.0) ? ((x2 < 1.0) ? ((x3 < 1.0) ? ((x4 < 1.0) ? ((x5 < 1.0) ? 0.0 : 6.0) : 5.0) : 4.0) : 3.0) : 2.0) : 1.0);
    }
    inline double brush(double x0, double x1, double x2, double x3)
    {
        return ((x0 < 1.0) ? ((x1 < 1.0) ? ((x2 < 1.0) ? ((x3 < 1.0) ? 0.0 : 2.0) : 7.0) : 8.0) : 10.0);
    }
    inline double turn(double x0, double x1)
    {
        return (
            (x1 < 1.0) ? x0
                       : ((x1 < 2.0) ? ((x0 < (1.0 / 2.0)) ? (2.0 * (x0 * x0)) : (1.0 - (2.0 * ((1.0 - x0) * (1.0 - x0)))))
                                     : ((x1 < 3.0) ? (((2.0 * fmin(x0, (1.0 - x0))) < (1.0 / 2.0))
                                                          ? (2.0 * ((2.0 * fmin(x0, (1.0 - x0))) * (2.0 * fmin(x0, (1.0 - x0)))))
                                                          : (1.0 - (2.0 * ((1.0 - (2.0 * fmin(x0, (1.0 - x0)))) * (1.0 - (2.0 * fmin(x0, (1.0 - x0))))))))
                                                   : (1.0 - ((1.0 - x0) * (((1.0 - x0) * (1.0 - x0)) * ((1.0 - x0) * (1.0 - x0)))))))
        );
    }
    inline double normalizeUnit(double x0, double x1)
    {
        return (
            (fmax(((x0 < 13.0) ? 0.0 : ((x0 < 14.0) ? 1.0 : 0.0)), ((x0 < 9.0) ? 0.0 : ((x0 < 11.0) ? 1.0 : 0.0))) < 1.0)
                ? ((x1 < 1.0) ? x0
                              : ((fmax(((x0 < 65291.0) ? 0.0 : ((x0 < 65295.0) ? 1.0 : 0.0)), ((x0 < 65296.0) ? 0.0 : ((x0 < 65306.0) ? 1.0 : 0.0))) < 1.0)
                                     ? ((((x0 < 8722.0) ? 0.0 : ((x0 < 8723.0) ? 1.0 : 0.0)) < 1.0)
                                            ? ((((x0 < 12290.0) ? 0.0 : ((x0 < 12291.0) ? 1.0 : 0.0)) < 1.0) ? x0 : 46.0)
                                            : 45.0)
                                     : (x0 - 65248.0)))
                : 0.0
        );
    }
    inline double acceptsUnit(double x0, double x1)
    {
        return (
            (((x1 < 57.0) ? 0.0 : ((x1 < 58.0) ? 1.0 : 0.0)) < 1.0)
                ? ((((x1 < 65.0) ? 0.0 : ((x1 < 66.0) ? 1.0 : 0.0)) < 1.0)
                       ? ((((x1 < 35.0) ? 0.0 : ((x1 < 36.0) ? 1.0 : 0.0)) < 1.0)
                              ? ((x0 < x1) ? 0.0 : ((x1 < x0) ? 0.0 : 1.0))
                              : fmax(
                                    fmax(((x0 < 65.0) ? 0.0 : ((x0 < 91.0) ? 1.0 : 0.0)), ((x0 < 97.0) ? 0.0 : ((x0 < 123.0) ? 1.0 : 0.0))),
                                    ((x0 < 48.0) ? 0.0 : ((x0 < 58.0) ? 1.0 : 0.0))
                                ))
                       : fmax(((x0 < 65.0) ? 0.0 : ((x0 < 91.0) ? 1.0 : 0.0)), ((x0 < 97.0) ? 0.0 : ((x0 < 123.0) ? 1.0 : 0.0))))
                : ((x0 < 48.0) ? 0.0 : ((x0 < 58.0) ? 1.0 : 0.0))
        );
    }
    inline double rewrite(double x0, double x1, double x2, double x3, double x4, double x5, double x6, double x7)
    {
        return (
            (x0 < 1.0)
                ? 1.0
                : ((x6 < 1.0)
                       ? ((x5 < 1.0) ? (((x7 * ((fmax(
                                                     ((x0 < 57.0) ? 0.0 : ((x0 < 58.0) ? 1.0 : 0.0)),
                                                     fmax(((x0 < 65.0) ? 0.0 : ((x0 < 66.0) ? 1.0 : 0.0)), ((x0 < 35.0) ? 0.0 : ((x0 < 36.0) ? 1.0 : 0.0)))
                                                 ) < 1.0)
                                                    ? x2
                                                    : 0.0)) < 1.0)
                                            ? ((x1 < 1.0) ? ((x7 < 1.0) ? 4.0 : 0.0)
                                                          : ((((((x1 < 57.0) ? 0.0 : ((x1 < 58.0) ? 1.0 : 0.0)) < 1.0)
                                                                   ? ((((x1 < 65.0) ? 0.0 : ((x1 < 66.0) ? 1.0 : 0.0)) < 1.0)
                                                                          ? ((((x1 < 35.0) ? 0.0 : ((x1 < 36.0) ? 1.0 : 0.0)) < 1.0)
                                                                                 ? ((x0 < x1) ? 0.0 : ((x1 < x0) ? 0.0 : 1.0))
                                                                                 : fmax(
                                                                                       fmax(
                                                                                           ((x0 < 65.0) ? 0.0 : ((x0 < 91.0) ? 1.0 : 0.0)),
                                                                                           ((x0 < 97.0) ? 0.0 : ((x0 < 123.0) ? 1.0 : 0.0))
                                                                                       ),
                                                                                       ((x0 < 48.0) ? 0.0 : ((x0 < 58.0) ? 1.0 : 0.0))
                                                                                   ))
                                                                          : fmax(
                                                                                ((x0 < 65.0) ? 0.0 : ((x0 < 91.0) ? 1.0 : 0.0)),
                                                                                ((x0 < 97.0) ? 0.0 : ((x0 < 123.0) ? 1.0 : 0.0))
                                                                            ))
                                                                   : ((x0 < 48.0) ? 0.0 : ((x0 < 58.0) ? 1.0 : 0.0))) < 1.0)
                                                                 ? ((fmax(
                                                                         ((x1 < 57.0) ? 0.0 : ((x1 < 58.0) ? 1.0 : 0.0)),
                                                                         fmax(
                                                                             ((x1 < 65.0) ? 0.0 : ((x1 < 66.0) ? 1.0 : 0.0)),
                                                                             ((x1 < 35.0) ? 0.0 : ((x1 < 36.0) ? 1.0 : 0.0))
                                                                         )
                                                                     ) < 1.0)
                                                                        ? 5.0
                                                                        : ((((fmax(
                                                                                  ((x0 < 57.0) ? 0.0 : ((x0 < 58.0) ? 1.0 : 0.0)),
                                                                                  fmax(
                                                                                      ((x0 < 65.0) ? 0.0 : ((x0 < 66.0) ? 1.0 : 0.0)),
                                                                                      ((x0 < 35.0) ? 0.0 : ((x0 < 36.0) ? 1.0 : 0.0))
                                                                                  )
                                                                              ) < 1.0)
                                                                                 ? x2
                                                                                 : 0.0) < 1.0)
                                                                               ? ((x7 < 1.0) ? 4.0 : 0.0)
                                                                               : 1.0))
                                                                 : 6.0))
                                            : 1.0)
                                     : ((((x0 < 44.0) ? 0.0 : ((x0 < 45.0) ? 1.0 : 0.0)) < 1.0)
                                            ? ((((x0 < 46.0) ? 0.0 : ((x0 < 47.0) ? 1.0 : 0.0)) < 1.0)
                                                   ? ((fmax(
                                                           ((x0 < 48.0) ? 0.0 : ((x0 < 58.0) ? 1.0 : 0.0)),
                                                           ((x3 < 1.0) ? fmax(
                                                                             ((x0 < 43.0) ? 0.0 : ((x0 < 44.0) ? 1.0 : 0.0)),
                                                                             ((x0 < 45.0) ? 0.0 : ((x0 < 46.0) ? 1.0 : 0.0))
                                                                         )
                                                                       : 0.0)
                                                       ) < 1.0)
                                                          ? 0.0
                                                          : 2.0)
                                                   : ((x4 < 1.0) ? 3.0 : 0.0))
                                            : 1.0))
                       : ((x3 < x6) ? ((((x0 < 48.0) ? 0.0 : ((x0 < 58.0) ? 1.0 : 0.0)) < 1.0) ? 1.0 : 2.0) : 4.0))
        );
    }
    inline double signUnit(double x0)
    {
        return fmax(((x0 < 43.0) ? 0.0 : ((x0 < 44.0) ? 1.0 : 0.0)), ((x0 < 45.0) ? 0.0 : ((x0 < 46.0) ? 1.0 : 0.0)));
    }
    inline double groupUnit(double x0, double x1, double x2, double x3)
    {
        return (
            (x3 < 1.0) ? 1.0
                       : ((x0 < x1) ? ((x2 < x0) ? (((3.0 * floor(((x1 - x0) / 3.0))) < (x1 - x0)) ? 1.0 : 2.0) : 1.0)
                                    : ((x3 < 2.0) ? 0.0 : ((x0 < (x1 + x3)) ? 1.0 : 0.0)))
        );
    }
    inline double arc(double x0, double x1, double x2, double x3, double x4, double x5, double x6)
    {
        return (
            (x4 < x5)
                ? 0.0
                : ((x4 < x6)
                       ? ((((x0 * x0) + (x1 * x1)) < (fmax(0.0, (x2 - x3)) * fmax(0.0, (x2 - x3)))) ? 0.0 : (((x2 * x2) < ((x0 * x0) + (x1 * x1))) ? 0.0 : 1.0))
                       : 0.0)
        );
    }
    inline double thumb(double x0, double x1, double x2, double x3, double x4)
    {
        return (x1 + (((x2 - x1) * ((x3 < 1.0) ? fmax(0.0, fmin(x0, x4)) : (x4 - fmax(0.0, fmin(x0, x4))))) / x4));
    }
    inline PaintPart choice(double x0, double x1, double x2, double x3, double x4, double x5)
    {
        return { ((x0 < 1.0) ? 0.0 : ((x2 < 1.0) ? ((x3 < 1.0) ? ((x4 < 1.0) ? 3.0 : 2.0) : 4.0) : ((x4 < 1.0) ? 2.0 : 18.0))),
                 ((x0 < 1.0)
                      ? ((x1 - ((x2 < 1.0) ? ((x3 < 1.0) ? 16.0 : 14.0) : 20.0)) / 2.0)
                      : (((x1 - ((x2 < 1.0) ? ((x3 < 1.0) ? 16.0 : 14.0) : 20.0)) / 2.0) + ((x2 < 1.0) ? ((x3 < 1.0) ? ((x4 < 1.0) ? 7.0 : 2.0) : 4.0) : 2.0))),
                 ((x0 < 1.0) ? ((x2 < 1.0) ? ((x2 < 1.0) ? ((x3 < 1.0) ? 16.0 : 14.0) : 20.0) : 36.0)
                             : ((x2 < 1.0) ? ((x4 < 1.0) ? ((x5 < 1.0) ? 0.0 : 10.0) : ((x3 < 1.0) ? 12.0 : 6.0)) : 16.0)),
                 ((x0 < 1.0) ? ((x2 < 1.0) ? ((x3 < 1.0) ? 16.0 : 14.0) : 20.0)
                             : ((x5 < 1.0) ? ((x2 < 1.0) ? ((x4 < 1.0) ? ((x5 < 1.0) ? 0.0 : 10.0) : ((x3 < 1.0) ? 12.0 : 6.0)) : 16.0) : 2.0)),
                 ((x0 < 1.0) ? ((x2 < 1.0) ? ((x3 < 1.0) ? ((x4 < 1.0) ? 16777215.0 : 1513239.0) : 16777215.0) : ((x4 < 1.0) ? 13948116.0 : 1513239.0))
                             : ((fmax(x2, ((x2 < 1.0) ? ((x3 < 1.0) ? x4 : 0.0) : 0.0)) < 1.0) ? 1513239.0 : 16777215.0)),
                 ((x0 < 1.0) ? 0.0 : 0.0),
                 ((x0 < 1.0) ? ((x2 < 1.0) ? 1.0 : 0.0) : 0.0),
                 ((x0 < 1.0) ? 1513239.0 : 0.0),
                 ((x0 < 1.0) ? 0.0 : ((x2 < 1.0) ? ((x3 < 1.0) ? x4 : 0.0) : 0.0)) };
    }
    inline PaintPart rangePart(double x0, double x1, double x2, double x3, double x4, double x5, double x6, double x7, double x8, double x9)
    {
        return { ((x0 < 2.0) ? ((x0 < 1.0) ? x1 : ((x5 < 1.0) ? x1 : x4)) : (x4 - ((x6 < 1.0) ? ((x7 < 1.0) ? 8.0 : 7.0) : x6))),
                 ((x0 < 2.0) ? (x3 - (((x6 < 1.0) ? ((x7 < 1.0) ? 6.0 : 2.0) : fmin(x6, 3.0)) / 2.0)) : (x3 - ((x6 < 1.0) ? ((x7 < 1.0) ? 8.0 : 7.0) : x6))),
                 ((x0 < 2.0) ? (((x0 < 1.0) ? x2 : ((x5 < 1.0) ? x4 : x2)) - ((x0 < 1.0) ? x1 : ((x5 < 1.0) ? x1 : x4)))
                             : (((x6 < 1.0) ? ((x7 < 1.0) ? 8.0 : 7.0) : x6) + ((x6 < 1.0) ? ((x7 < 1.0) ? 8.0 : 7.0) : x6))),
                 ((x0 < 2.0) ? ((x6 < 1.0) ? ((x7 < 1.0) ? 6.0 : 2.0) : fmin(x6, 3.0))
                             : (((x6 < 1.0) ? ((x7 < 1.0) ? 8.0 : 7.0) : x6) + ((x6 < 1.0) ? ((x7 < 1.0) ? 8.0 : 7.0) : x6))),
                 ((x0 < 2.0) ? ((x0 < 1.0) ? ((x6 < 1.0) ? 13948116.0 : 11712946.0) : ((x6 < 1.0) ? 1513239.0 : x8))
                             : ((x6 < 1.0) ? 16777215.0 : ((x9 < 1.0) ? x8 : 16777215.0))),
                 ((x0 < 2.0) ? ((x7 < 1.0) ? (((x6 < 1.0) ? ((x7 < 1.0) ? 6.0 : 2.0) : fmin(x6, 3.0)) / 2.0) : 0.0)
                             : ((x7 < 1.0) ? ((x6 < 1.0) ? ((x7 < 1.0) ? 8.0 : 7.0) : x6) : 0.0)),
                 ((x0 < 2.0) ? 0.0 : 1.0),
                 ((x0 < 2.0) ? 0.0 : ((x6 < 1.0) ? ((x7 < 1.0) ? 7566195.0 : 1513239.0) : x8)),
                 ((x0 < 2.0) ? 0.0 : 0.0) };
    }
    inline double mask(double x0)
    {
        return ((96.0 < x0) ? fmin(448.0, (64.0 * floor(((ceil(x0) + 63.0) / 64.0)))) : x0);
    }
    inline Shelf shelf(double x0, double x1, double x2, double x3, double x4, double x5)
    {
        return { ((x5 < (((x5 < (x0 + x3)) ? (x1 + x2) : x1) + x4)) ? 0.0 : ((x5 < (x0 + x3)) ? 0.0 : x0)),
                 ((x5 < (((x5 < (x0 + x3)) ? (x1 + x2) : x1) + x4)) ? 0.0 : ((x5 < (x0 + x3)) ? (x1 + x2) : x1)),
                 ((x5 < (((x5 < (x0 + x3)) ? (x1 + x2) : x1) + x4)) ? x4 : ((x5 < (x0 + x3)) ? x4 : fmax(x2, x4))),
                 ((x5 < (((x5 < (x0 + x3)) ? (x1 + x2) : x1) + x4)) ? 1.0 : 0.0) };
    }
}
