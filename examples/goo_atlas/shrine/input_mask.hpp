// The Foil text program runs over UTF-8 (SDL) or UTF-16 (browser) sources.
// Every accepted mask emits ASCII, so both hosts use the same output offsets.
#pragma once
#include "foil_input.h"
#include <string>
#include <string_view>

namespace goo_text {
    template<class Input>
    bool format_edit(Input input, size_t cursor, std::string_view pattern, int fraction, size_t cells,
                     std::string& result, size_t& mapped)
    {
        using Op = foil_input::Rewrite;
        const size_t length = input.remaining;
        const int precision = fraction + 1;
        if (length > 65536 || cursor > length || pattern.size() > 128 || precision < 0 || precision > 13 || cells > 64)
            return false;
        bool repair = false;
        if (!pattern.empty()) {
            Input probe = input;
            size_t at = 0;
            while (probe.remaining) {
                const unsigned c = unsigned(foil_input::normalizeUnit(probe.read(), false));
                if (!c) continue;
                while (at < pattern.size() && !foil_input::acceptsUnit(c, pattern[at])) ++at;
                if (at == pattern.size()) { repair = true; break; }
                ++at;
            }
        }
        size_t slot = 0, point = 0, boundary = 0, consumed = 0;
        std::string raw;
        raw.reserve(length);
        while (input.remaining) {
            const unsigned c = unsigned(foil_input::normalizeUnit(input.read(), cells || precision));
            const bool literal = c <= 127 && pattern.find(char(c)) != std::string_view::npos;
            const size_t count = cells ? raw.size() : consumed;
            if (c) ++consumed;
            for (;;) {
                const unsigned token = slot < pattern.size() ? unsigned(pattern[slot]) : 0;
                const Op op = Op(int(foil_input::rewrite(c, token, literal, count, point, precision, cells, repair)));
                if (op == Op::reject) return false;
                if (op == Op::finish) { input.remaining = 0; break; }
                if (op == Op::skip) break;
                if (op == Op::insert) {
                    raw.push_back(char(token));
                    ++slot;
                    continue;
                }
                raw.push_back(char(c));
                if (op == Op::match) ++slot;
                if (op == Op::point) point = raw.size();
                break;
            }
            if (length - input.remaining <= cursor) boundary = raw.size();
        }
        const size_t integer = point ? point - 1 : raw.size();
        const int first = raw.empty() ? 0 : int(foil_input::signUnit(raw[0]));
        result.clear();
        result.reserve(raw.size());
        mapped = 0;
        for (size_t i = 0; i < raw.size(); ++i) {
            const int emit = int(foil_input::groupUnit(i, integer, first, precision));
            if (emit == 2) result.push_back(',');
            if (emit) result.push_back(raw[i]);
            if (i < boundary) mapped = result.size();
        }
        mapped = size_t(foil_input::endpoint(mapped, result.size(), cells));
        return result.size() <= 65536;
    }
}
