// Local worker protocol. All geometry is in prepared CSS pixels, relative to the panel.
#pragma once
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <utility>
#include <vector>

struct PreparedPanel
{
    struct Header
    {
        float width, height, radius, border, font_size;
        uint32_t fill, stroke, ink, run_count;
    } box{};
    struct Run
    {
        float x, baseline, width;
        std::string text;
    };
    struct Mask {
        uint32_t width, height, ink;
        std::vector<unsigned char> pixels;
        int page = 0;
    };
    Mask siblings[2]{};
    float column_height = 0, code_y = 0, status_y = 0;
    // Cached at full preparation, relative to the first trailing sibling.
    std::vector<float> status_offsets;
    float status_origin(size_t index) const { return status_y + status_offsets[index]; }
    std::vector<Run> runs;
    int fd = -1;
    char update_kind = 0;
    bool paragraph_patch() const { return update_kind == 'L' || update_kind == 'P'; }
    ~PreparedPanel()
    {
        if (fd >= 0)
            close(fd);
    }

    bool connect_to(const char* path)
    {
        sockaddr_un address{};
        if (strlen(path) >= sizeof(address.sun_path))
            return false;
        address.sun_family = AF_UNIX;
        strcpy(address.sun_path, path);
        fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0 || connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0)
            return false;
        if (const char* count = std::getenv("GOO_SIBLING_COUNT")) {
            const std::string header = std::string(count) + "\n";
            return send(fd, header.data(), header.size(), MSG_NOSIGNAL) == ssize_t(header.size());
        }
        return true;
    }

    bool read_all(void* dest, size_t len)
    {
        return recv(fd, dest, len, MSG_WAITALL) == ssize_t(len);
    }

    bool prepare(const char* line)
    {
        const std::string request = std::string(line) + "\n";
        char kind;
        if (send(fd, request.data(), request.size(), MSG_NOSIGNAL) != ssize_t(request.size()) || !read_all(&kind, 1))
            return false;
        update_kind = kind;
        if (kind == 'C' || kind == 'M' || kind == 'A' || kind == 'O') {
            if (!read_all(&column_height, sizeof(float)) || !read_all(&code_y,sizeof(float)) ||
                !read_all(&status_y,sizeof(float))) return false;
            if (kind == 'A') {
                uint32_t count;
                if (!read_all(&count,sizeof(count)) || count == 0 || count > 512) return false;
                status_offsets.resize(count);
                if (!read_all(status_offsets.data(), count*sizeof(float))) return false;
            } else if (kind == 'O') {
                if (status_offsets.empty()) return false;
            } else {
                status_offsets.assign(1, 0);
            }
            if (kind == 'C' || kind == 'A') {
                for (auto& mask : siblings) {
                    if (!read_all(&mask.width,4) || !read_all(&mask.height,4) || !read_all(&mask.ink,4) ||
                        !mask.width || !mask.height || mask.width > 512 || mask.height > 512) return false;
                    mask.pixels.resize(mask.width*mask.height);
                    if (!read_all(mask.pixels.data(),mask.pixels.size())) return false;
                }
            }
        }
        if (kind == 'L')
        {
            if (runs.size() != 2 || !read_all(&runs.front().width, sizeof(float)))
                return false;
            runs.front().text = line;
            return true;
        }
        static_assert(sizeof(Header) == 36);
        Run suffix{};
        uint32_t count = 0;
        if (paragraph_patch())
        {
            if (runs.empty() || !read_all(&count, sizeof(count)) || count >= 128)
                return false;
            suffix = std::move(runs.back());
        }
        else
        {
            if ((kind != 'F' && kind != 'H' && kind != 'C' && kind != 'M' && kind != 'O' && kind != 'A') || !read_all(&box, sizeof(box)) || box.run_count > 128 || !(box.font_size > 0 && box.font_size <= 15))
                return false;
            count = box.run_count;
        }
        runs.clear();
        size_t characters = suffix.text.size();
        for (uint32_t i = 0; i < count; ++i)
        {
            struct
            {
                float x, baseline, width;
                uint32_t bytes;
            } record{};
            if (!read_all(&record, sizeof(record)) || record.bytes > 255)
                return false;
            characters += record.bytes;
            if (characters > 255)
                return false;
            Run run{ record.x, record.baseline, record.width, std::string(record.bytes, ' ') };
            if (record.bytes && !read_all(run.text.data(), record.bytes))
                return false;
            for (unsigned char ch : run.text)
                if (ch < 32 || ch > 126)
                    return false;
            runs.push_back(std::move(run));
        }
        if (paragraph_patch())
        {
            runs.push_back(std::move(suffix));
            box.run_count = uint32_t(runs.size());
        }
        return true;
    }
};
