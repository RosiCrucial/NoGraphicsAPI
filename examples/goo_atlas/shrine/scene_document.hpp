// Rows and caret stops use UTF-8 byte offsets into a single editable value.
#pragma once
struct DocumentLayout {
    DocumentLayout* next = nullptr;
    char* id = nullptr;
    char* text = nullptr;
    char font[81]{};
    float* prefix = nullptr;
    int *rows = nullptr, *ends = nullptr, *logical = nullptr;
    int fold_version = -1;
    int capacity = 0, length = 0, count = 0, first = 0, visible = 1, last_caret = -1;
    float x = 0, y = 0, pitch = 0, width = -1, size = 0, density = 0, spacing = 0;
    float desired_x = -1, wheel_remainder = 0, horizontal_scroll = 0, max_horizontal = 0;
    bool no_wrap = false;
    bool mounted = false;

    ~DocumentLayout() { SDL_free(id); SDL_free(text); SDL_free(rows); SDL_free(ends); SDL_free(logical); SDL_free(prefix); }
    void allocate(int n) {
        if (capacity >= n + 2) return;
        capacity = n + 2;
        text = (char*)SDL_realloc(text, capacity);
        rows = (int*)SDL_realloc(rows, sizeof(*rows)*capacity);
        prefix = (float*)SDL_realloc(prefix, sizeof(*prefix)*capacity);
        ends = (int*)SDL_realloc(ends,sizeof(*ends)*capacity);
        logical = (int*)SDL_realloc(logical,sizeof(*logical)*capacity);
    }
    int row_for(int position) const {
        int lo = 0, hi = count;
        while (lo + 1 < hi) {
            int mid = (lo + hi) / 2;
            if (rows[mid] <= position) lo = mid; else hi = mid;
        }
        return lo;
    }
    int end(int row) const { return ends[row]; }
    float pos_x(int row, int byte) const { return prefix[byte] - prefix[rows[row]]; }
    int nearest(int row, float local_x) const {
        const int begin=rows[row], limit=end(row);
        if (local_x<=0 || begin==limit) return begin;
        // All byte slots of a scalar share the x coordinate of its leading byte.
        const float x=prefix[begin]+local_x;
        auto* stop=std::lower_bound(prefix+begin,prefix+limit+1,x);
        if (stop==prefix+limit+1) return limit;
        int right=int(stop-prefix);
        if (right<=begin) return begin;
        int left=right-1;
        while (left>begin && ((unsigned char)text[left]&0xc0)==0x80) --left;
        return foil_input::before(x, prefix[left], prefix[right]) ? left : right;
    }
    void scroll(int lines) {
        int limit = count > visible ? count-visible : 0;
        first = SDL_clamp(first+lines, 0, limit);
    }
};

struct DocumentCache {
    DocumentLayout* head = nullptr;
    ~DocumentCache() { while (head) { DocumentLayout* d = head; head = d->next; delete d; } }
    DocumentLayout* find(const char* id) {
        for (DocumentLayout* d=head; d; d=d->next)
            if (!SDL_strcmp(d->id,id)) return d;
        return nullptr;
    }
    DocumentLayout& mount(const char* id) {
        DocumentLayout* d=find(id);
        if (!d) {
            d=new DocumentLayout{};
            d->id=SDL_strdup(id);
            d->next=head;
            head=d;
        }
        d->mounted=true;
        return *d;
    }
    void sweep() {
        DocumentLayout** link=&head;
        while (*link) {
            DocumentLayout* d=*link;
            if (!d->mounted) { *link=d->next; delete d; }
            else { d->mounted=false; link=&d->next; }
        }
    }
};
