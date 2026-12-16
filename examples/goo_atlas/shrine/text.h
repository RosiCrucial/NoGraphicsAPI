// Shared by the SDL renderer and the standalone browser text module.
// Platform rasterizers supply coverage and advances on a cache miss.
#pragma once
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "foil_input.h"

namespace goo_text {
struct Glyph {
    int page, x, y, w, h, left, top;
    float advance;
    bool ready;
    unsigned outline = 0; // One-based FontPaths entry, zero for a bitmap.
};

// A run can keep pointers across subsequent misses. Only resetting the entire
// atlas invalidates them. Both targets key masks by resolved glyph index.
struct Cache {
    Cache() = default;
    Cache(const Cache&) = delete;
    Cache& operator=(const Cache&) = delete;
    struct Key {
        size_t face;
        float pixels;
        unsigned id;
        unsigned bucket() const {
            unsigned h = unsigned((face >> 4) ^ face) * 2654435761u + unsigned(pixels * 64) * 2246822519u + id;
            return (h ^ (h >> 16)) & 4095;
        }
    };
    struct Entry {
        Entry* next;
        Key key;
        Glyph glyph;
    };
    struct Block {
        Block* next;
        Entry entries[128];
    };
    Entry* buckets[4096]{};
    Block* head = nullptr;
    size_t count = 0, aliases = 0;
    int page = 0, x = 0, y = 0, height = 0;

    size_t size() const { return count - aliases; }
    Glyph* find(Key key) {
        for (Entry* e = buckets[key.bucket()]; e; e = e->next) {
            const Key& k = e->key;
            if (key.face == k.face && key.pixels == k.pixels && key.id == k.id) return &e->glyph;
        }
        return nullptr;
    }
    Glyph* insert(Key key, Glyph glyph, bool alias=false) {
        aliases += alias;
        if (count % 128 == 0) {
            Block* b = (Block*)malloc(sizeof(Block));
            b->next = head;
            head = b;
        }
        Entry* e = &head->entries[count++ % 128];
        Entry*& first = buckets[key.bucket()];
        *e = {first, key, glyph};
        first = e;
        return &e->glyph;
    }
    bool place(Glyph& g, int extent, int pages) {
        const int w = g.w + 2, h = g.h + 2;
        if (w > extent || h > extent) return false;
        const foil_input::Shelf shelf = foil_input::shelf(x,y,height,w,h,extent);
        if (page + int(shelf.advance) >= pages) return false;
        page += int(shelf.advance);
        g.page = page;
        g.x = int(shelf.x) + 1;
        g.y = int(shelf.y) + 1;
        x = int(shelf.x) + w;
        y = int(shelf.y);
        height = int(shelf.height);
        return true;
    }
    void clear() {
        while (head) {
            Block* b = head;
            head = b->next;
            free(b);
        }
        memset(buckets, 0, sizeof(buckets));
        x = y = height = page = 0;
        count = aliases = 0;
    }
    ~Cache() { clear(); }
};

struct Placed {
    size_t byte;
    const Glyph* glyph;
    float advance;
};

struct Run {
    Placed* data = nullptr;
    int count = 0, capacity = 0;
    float measured = 0;
    ~Run() { free(data); }
    void begin(int n) {
        if (n > capacity) {
            capacity = n + 32;
            data = (Placed*)realloc(data, size_t(capacity) * sizeof(Placed));
        }
        measured = 0;
        count = 0;
    }
    void add(int offset, const Glyph* g, float scale, float spacing) {
        float advance = g->advance * scale + spacing;
        data[count++] = {size_t(offset), g, advance};
        measured += advance;
    }
    float fit(float width) const { return width >= 0 && measured > 0 ? width / measured : 1; }
    float origin(float x, float ratio, float left, float width, bool end, int align) const {
        if (end) x -= measured * ratio;
        return x + fmaxf(0, width - 2 * (x - left) - measured * ratio) * (align * .5f);
    }
    float cursor(float x, float ratio, size_t caret) const {
        for (int i=0; i<count && data[i].byte<caret; ++i) x += data[i].advance * ratio;
        return x;
    }
    const Placed* begin() const { return data; }
    const Placed* end() const { return count ? data + count : data; }
};

// Positions are offsets in the caller's text (UTF-8 bytes or UTF-16 code units).
// A continuation unit never owns a caret. Keep fractional advances through wrap.
struct Rows {
    int *rows = nullptr, *ends = nullptr, *logical = nullptr;
    float* prefix = nullptr;
    unsigned char* continuation = nullptr;
    int capacity = 0, length = 0, count = 0, first = 0, visible = 1, last_caret = -1;
    int word = 0, line = 0;
    float width = -1, max_horizontal = 0;
    bool no_wrap = false;

    // Only directional or clustered rows need visual caret order. Positions
    // remain valid across atlas recycling and shaped-line cache eviction.
    struct Point { int index; float x; };
    struct Range { int start, length; };
    Point* points = nullptr;
    Range* spans = nullptr;
    int slots = 0, used = 0, allocated = 0;
    Rows() = default;
    Rows(const Rows&) = delete;
    Rows& operator=(const Rows&) = delete;
    ~Rows() { free(rows); free(ends); free(logical); free(prefix); free(continuation); free(points); free(spans); }
    // Native rows already have their stops. Browser fields shape on demand.
    void ensure(int) {}
    bool visual(int row) const { return row < slots && spans[row].length; }
    void record(int row, int index, float x) {
        if (slots < count) {
            spans = (Range*)realloc(spans, sizeof(Range)*count);
            memset(spans+slots, 0, sizeof(Range)*(count-slots));
            slots = count;
        }
        if (used == allocated) {
            allocated = allocated ? 2*allocated : 64;
            points = (Point*)realloc(points, sizeof(Point)*allocated);
        }
        Range& range = spans[row];
        if (!range.length) range.start = used;
        ++range.length;
        points[used++] = {index,x};
    }
    float column(int row, int index) const {
        if (visual(row)) {
            const Range& range = spans[row];
            for (int i=range.start; i<range.start+range.length; ++i)
                if (points[i].index == index) return points[i].x;
        }
        return pos_x(row,index);
    }
    void begin(int n, float span, bool fixed) {
        if (capacity < n+2) {
            capacity = n+2;
            rows = (int*)realloc(rows, sizeof(int)*capacity);
            ends = (int*)realloc(ends, sizeof(int)*capacity);
            logical = (int*)realloc(logical, sizeof(int)*capacity);
            prefix = (float*)realloc(prefix, sizeof(float)*capacity);
            continuation = (unsigned char*)realloc(continuation, capacity);
        }
        if (used) memset(spans,0,sizeof(Range)*slots);
        used=0;
        length=n; width=span; no_wrap=fixed; max_horizontal=0;
        count=1; word=line=0;
        rows[0]=logical[0]=0; ends[0]=n; prefix[0]=0;
        memset(continuation,0,n+1);
    }
    void append(int offset) {
        rows[count]=offset;
        logical[count]=line;
        ends[count++]=length;
        word=0;
    }
    void push(int at, int next, unsigned cp, float advance, bool shown, bool next_shown, bool words) {
        if (cp!='\n' && shown && !no_wrap && at>rows[count-1] && pos_x(count-1,at)+advance>width) {
            int cut = words && word>rows[count-1] ? word : at;
            ends[count-1]=cut;
            append(cut);
        }
        for (int i=at+1; i<next; ++i) { prefix[i]=prefix[at]; continuation[i]=1; }
        prefix[next]=prefix[at]+advance;
        if (no_wrap) max_horizontal=fmaxf(max_horizontal,pos_x(count-1,next)-width+1);
        if (cp=='\n') {
            if (shown) ends[count-1]=at;
            ++line;
            if (next_shown) append(next);
            word=0;
        } else if (cp==' ' || cp=='\t') word=next;
    }
    int row_for(int position, bool upstream=false) const {
        int lo=0, hi=count;
        while (lo+1<hi) {
            int mid=(lo+hi)/2;
            if (rows[mid]<=position) lo=mid; else hi=mid;
        }
        return upstream && lo && ends[lo-1]==position ? lo-1 : lo;
    }
    int end(int row) const { return ends[row]; }
    bool soft(int row) const { return row+1<count && ends[row]==rows[row+1]; }
    float pos_x(int row, int unit) const { return prefix[unit]-prefix[rows[row]]; }
    int nearest(int row, float local) const {
        if (visual(row)) {
            int lo=spans[row].start, hi=lo+spans[row].length-1;
            while (lo<hi) {
                int mid=(lo+hi)/2;
                if (foil_input::before(local,points[mid].x,points[mid+1].x)) hi=mid;
                else lo=mid+1;
            }
            return points[lo].index;
        }
        const int start=rows[row], limit=ends[row];
        if (local<=0 || start==limit) return start;
        const float x=prefix[start]+local;
        int lo=start, hi=limit;
        while (lo<hi) {
            const int mid=(lo+hi)/2;
            if (prefix[mid]<x) lo=mid+1; else hi=mid;
        }
        if (lo<=start) return start;
        int left=lo-1;
        while (left>start && continuation[left]) --left;
        return foil_input::before(x,prefix[left],prefix[lo]) ? left : lo;
    }
    void reveal(int row) {
        if (row<first) first=row;
        if (row>=first+visible) first=row-visible+1;
    }
    void scroll(int lines) {
        first=int(foil_input::scroll(first,lines,count>visible ? count-visible : 0));
    }
};

struct Caret {
    int index, upstream;
    float column;
};

inline Caret locate(const Rows& f, int row, int at, float column = -1) {
    return { at, int(foil_input::upstream(f.soft(row), at, f.end(row))), column };
}

template<class Layout>
Caret hit_caret(Layout& f, float x, float y, float origin, float pitch, float top, float bottom) {
    const int last = f.first + f.visible < f.count ? f.first + f.visible - 1 : f.count - 1;
    const int row = int(foil_input::hitRow(y, origin, pitch, f.first, last));
    f.ensure(row);
    const int at = int(foil_input::pointAt(y, top, bottom, f.rows[f.first], f.end(last), f.nearest(row, x)));
    return locate(f, row, at);
}

template<class Layout>
Caret move_caret(Layout& f, int caret, bool upstream, int key, float column) {
    const int row = f.row_for(caret, upstream);
    f.ensure(row);
    if (column < 0) column = f.column(row, caret);
    const int target = int(foil_input::caretRow(key, row, f.visible, f.count));
    const int at = target < 0 ? 0 : target >= f.count ? f.count-1 : target;
    f.ensure(at);
    const int index = int(foil_input::caretPosition(key, target, f.count, f.length,
        f.rows[at], f.end(at), f.nearest(at, column)));
    return locate(f, at, index, float(foil_input::caretColumn(key, column)) - 1);
}
}
