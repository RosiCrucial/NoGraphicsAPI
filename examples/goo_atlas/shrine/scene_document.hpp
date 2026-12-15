// SDL-specific field state. Text rows and caret stops are shared with WASM.
#pragma once
struct DocumentLayout : goo_text::Rows {
    DocumentLayout* next = nullptr;
    char* id = nullptr;
    char* text = nullptr;
    char font[81]{};
    int fold_version = -1;
    float x = 0, y = 0, pitch = 0, size = 0, density = 0, spacing = 0;
    float desired_x = -1, wheel_remainder = 0, horizontal_scroll = 0;
    bool mounted = false, shaped = false, rtl = false;
    float* advances = nullptr;
    ~DocumentLayout() { SDL_free(id); SDL_free(text); SDL_free(advances); }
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
