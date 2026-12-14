// Adapted from GPUI Base's mask_pattern.rs (Apache-2.0).
#pragma once
#include <algorithm>
#include <string>
#include <string_view>

namespace goo_scene {
    inline bool pattern_slot(char c) { return c == '9' || c == 'A' || c == '#'; }

    inline bool mask_matches(char token, char c)
    {
        const bool digit = c >= '0' && c <= '9';
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        return token == '9' ? digit : token == 'A' ? letter : token == '#' ? letter || digit : token == c;
    }

    inline bool mask_pattern(const std::string& pattern, std::string_view text, size_t cursor,
                             std::string& formatted, size_t& mapped)
    {
        size_t n = 0;
        for (char token : pattern)
            if (n < text.size() && mask_matches(token, text[n])) ++n;
        // During a mid-field edit the old punctuation can shift away from its
        // pattern slot. Reformat the payload if it still fits every slot.
        std::string payload;
        if (n != text.size()) {
            const size_t old_cursor = cursor;
            cursor = 0;
            size_t slot = 0;
            for (size_t i = 0; i < text.size(); ++i) {
                char c = text[i];
                if (!pattern_slot(c) && pattern.find(c) != std::string::npos) continue;
                while (slot < pattern.size() && !pattern_slot(pattern[slot])) ++slot;
                if (slot == pattern.size() || !mask_matches(pattern[slot++], c)) return false;
                payload.push_back(c);
                if (i < old_cursor) ++cursor;
            }
            text = payload;
        }

        n = 0;
        mapped = cursor == 0 ? 0 : std::string::npos;
        for (char token : pattern)
        {
            while (n < text.size() && pattern_slot(token) && !mask_matches(token, text[n]) &&
                   !pattern_slot(text[n]) && pattern.find(text[n]) != std::string::npos)
            {
                if (++n == cursor) mapped = formatted.size();
            }
            if (n == text.size() || (pattern_slot(token) && !mask_matches(token, text[n]))) break;
            const char ch = pattern_slot(token) ? text[n] : token;
            formatted.push_back(ch);
            if (ch == text[n] && ++n == cursor) mapped = formatted.size();
        }
        if (mapped == std::string::npos) mapped = formatted.size();
        return true;
    }

    inline std::string normalize_mask_input(std::string_view input, bool numeric)
    {
        std::string result;
        result.reserve(input.size());
        for (size_t i = 0; i < input.size(); ++i)
        {
            const unsigned char c = input[i];
            if (c == '\n' || c == '\r' || c == '\t') continue;
            if (numeric && c >= 0xe0 && i+2 < input.size()) {
                const unsigned char b = input[i+1], d = input[i+2];
                char mapped = 0;
                if (c == 0xef && b == 0xbc && d >= 0x8b && d <= 0x99 && d != 0x8f)
                    mapped = char(d-0x60); // Full-width plus, comma, hyphen, dot and digits.
                if (c == 0xe2 && b == 0x88 && d == 0x92) mapped = '-';
                if (c == 0xe3 && b == 0x80 && d == 0x82) mapped = '.';
                if (mapped) { result.push_back(mapped); i += 2; continue; }
            }
            result.push_back(char(c));
        }
        return result;
    }

    inline bool mask_number(std::string_view text, size_t cursor, int fraction,
                            std::string& formatted, size_t& mapped)
    {
        std::string raw;
        raw.reserve(text.size());
        size_t chars_before = 0;
        bool decimal = false;
        for (size_t i = 0; i < text.size(); ++i) {
            const char c = text[i];
            if (c == ',') continue;
            if (c == '.' && !decimal) decimal = true;
            else if (!((c >= '0' && c <= '9') || (i == 0 && (c == '-' || c == '+')))) return false;
            raw.push_back(c);
            if (i < cursor) ++chars_before;
        }
        const size_t dot = raw.find('.');
        const size_t end = dot == std::string::npos ? raw.size() : dot;
        const size_t first = !raw.empty() && (raw[0] == '-' || raw[0] == '+') ? 1 : 0;
        if (first) formatted.push_back(raw[0]);
        for (size_t i = first; i < end; ++i) {
            if (i > first && (end-i)%3 == 0) formatted.push_back(',');
            formatted.push_back(raw[i]);
        }
        if (dot != std::string::npos && fraction) formatted.append(raw,dot,1+size_t(fraction));
        mapped = 0;
        while (mapped < formatted.size() && chars_before)
            if (formatted[mapped++] != ',') --chars_before;
        return true;
    }
}
