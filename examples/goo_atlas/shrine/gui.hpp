// Prepared text fields. All positions are CSS pixels in the column's coordinate system.
#pragma once
#include <errno.h>
#include <math.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

struct FieldRow {
    float x, baseline, width;
    uint32_t start, length;
};

struct FieldBox {
    float x, y, w, h;
};

struct GuiField {
    FieldBox box;
    float font, radius, border;
    uint32_t fill, stroke, ink, caret, anchor;
    std::string id, text;
    std::vector<FieldRow> rows;
    FieldBox start, displayed;
};

struct GuiColumn {
    int fd = -1;
    uint32_t focus = 0;
    bool text_changed = true;
    bool selection_packets = false;
    std::vector<GuiField> fields;

    ~GuiColumn() { if (fd >= 0) close(fd); }

    bool read_bytes(void* dest, size_t size) {
        return !size || recv(fd, dest, size, MSG_WAITALL) == ssize_t(size);
    }

    bool connect_to(const char* path) {
        sockaddr_un addr{};
        if (!path || strlen(path) >= sizeof(addr.sun_path)) return false;
        addr.sun_family = AF_UNIX;
        strcpy(addr.sun_path, path);
        timeval timeout{10, 0};
        for (unsigned version = 2; version; --version) {
            fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
            if (fd < 0 || connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr))) return false;
            if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) ||
                setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout))) return false;
            bool changed, closed = false;
            if (request(version == 2 ? "I2\n" : "I\n", changed, &closed)) {
                selection_packets = version == 2;
                return true;
            }
            // Original workers close immediately on an unknown greeting. Only
            // reconnect before the first response, while no edit has been sent.
            if (!closed) return false;
            close(fd);
            fd = -1;
        }
        return false;
    }

    bool read_selection(uint32_t next_focus, bool& changed) {
        struct Selection { uint32_t index, caret, anchor; } updates[256];
        static_assert(sizeof(Selection) == 12);
        uint32_t count;
        if (next_focus >= fields.size() || !read_bytes(&count, sizeof(count)) ||
            count > fields.size() || !read_bytes(updates, count * sizeof(Selection))) return false;
        for (uint32_t i = 0; i < count; ++i) {
            const Selection& update = updates[i];
            if (update.index >= fields.size() || (i && update.index <= updates[i-1].index)) return false;
            size_t length = fields[update.index].text.size();
            if (update.caret > length || update.anchor > length) return false;
        }
        focus = next_focus;
        changed = text_changed = false;
        for (uint32_t i = 0; i < count; ++i) {
            const Selection& update = updates[i];
            GuiField& field = fields[update.index];
            field.caret = update.caret;
            field.anchor = update.anchor;
        }
        return true;
    }

    bool request(const std::string& command, bool& changed, bool* closed_on_hello = nullptr) {
        size_t sent = 0;
        while (sent < command.size()) {
            ssize_t n = send(fd, command.data()+sent, command.size()-sent, MSG_NOSIGNAL);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return false;
            sent += size_t(n);
        }
        uint32_t count, next_focus;
        ssize_t n;
        do { n = recv(fd, &count, sizeof(count), MSG_WAITALL); } while (n < 0 && errno == EINTR);
        if (n != ssize_t(sizeof(count))) {
            if (closed_on_hello) *closed_on_hello = n == 0;
            return false;
        }
        if (count > 256 || !read_bytes(&next_focus, sizeof(next_focus))) return false;
        if (!count) return selection_packets && !closed_on_hello && read_selection(next_focus, changed);
        if (next_focus >= count) return false;
        std::vector<GuiField> next(count);
        changed = count != fields.size();
        text_changed = false;
        for (uint32_t i = 0; i < count; ++i) {
            GuiField& f = next[i];
            float box[7];
            uint32_t meta[8];
            if (!read_bytes(box,sizeof(box)) || !read_bytes(meta,sizeof(meta))) return false;
            for (float v : box) if (!isfinite(v)) return false;
            if (box[2] <= 0 || box[3] <= 0 || box[4] <= 0 || meta[5] > 4096 || meta[6] > 4097 ||
                !meta[7] || meta[7] > 255 || meta[3] > meta[5] || meta[4] > meta[5]) return false;
            f.box = {box[0],box[1],box[2],box[3]};
            f.font = box[4]; f.radius = box[5]; f.border = box[6];
            f.fill = meta[0]; f.stroke = meta[1]; f.ink = meta[2]; f.caret = meta[3]; f.anchor = meta[4];
            f.id.resize(meta[7]); f.text.resize(meta[5]); f.rows.resize(meta[6]);
            if (!read_bytes(f.id.data(), f.id.size()) || !read_bytes(f.text.data(), f.text.size())) return false;
            static_assert(sizeof(FieldRow) == 20);
            if (!read_bytes(f.rows.data(), f.rows.size()*sizeof(FieldRow))) return false;
            for (unsigned char ch : f.text) if (ch != '\n' && (ch < 32 || ch > 126)) return false;
            for (const FieldRow& r : f.rows) {
                if (!isfinite(r.x) || !isfinite(r.baseline) || !isfinite(r.width) || r.width < 0 ||
                    r.start > f.text.size() || r.length > f.text.size()-r.start) return false;
            }
            f.start = f.displayed = f.box;
            bool found = false;
            for (const GuiField& old : fields) {
                if (old.id != f.id) continue;
                found = true;
                text_changed |= old.text != f.text;
                f.start = old.start;
                f.displayed = old.displayed;
                changed |= old.box.y != f.box.y || old.box.h != f.box.h || old.box.x != f.box.x || old.box.w != f.box.w;
                break;
            }
            text_changed |= !found;
        }
        if (changed) for (GuiField& f : next) f.start = f.displayed;
        fields.swap(next);
        focus = next_focus;
        return true;
    }

    bool event(const char* op, unsigned field, unsigned byte, const char* text, bool& changed) {
        std::string cmd = "E " + std::string(op) + " " + std::to_string(field) + " " + std::to_string(byte) + " ";
        if (!text || !*text) cmd += '-';
        else {
            const char digits[] = "0123456789abcdef";
            for (; *text; ++text) {
                const unsigned char ch = static_cast<unsigned char>(*text);
                cmd += digits[ch >> 4]; cmd += digits[ch & 15];
            }
        }
        return request(cmd+"\n", changed);
    }
};
