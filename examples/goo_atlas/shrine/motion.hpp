// One retained scalar driven by the Foil pin selected by the motion service.
// The service replies to I with a content hash and duration, and to S with
// progress in millionths. Only moving frames require a sample.
#pragma once
#include <SDL3/SDL_timer.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

struct PanelMotion
{
    int fd = -1;
    Uint64 duration = 0, started = 0, sample_ns = 0;
    float start = 0, target = 0, value = 0, before = 0;
    bool active = false, retarget = false;
    FILE* trace = nullptr;

    ~PanelMotion() {
        if (fd >= 0) close(fd);
        if (trace) fclose(trace);
    }

    bool exchange(const char* request, char* reply, size_t capacity) {
        size_t length = strlen(request);
        while (length) {
            ssize_t n = send(fd, request, length, MSG_NOSIGNAL);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return false;
            request += n;
            length -= size_t(n);
        }
        size_t used = 0;
        while (used < capacity - 1) {
            ssize_t n = recv(fd, reply + used, capacity - 1 - used, 0);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return false;
            used += size_t(n);
            if (reply[used - 1] == '\n') {
                reply[used - 1] = 0;
                return true;
            }
        }
        return false;
    }

    bool connect_to(const char* path, float initial) {
        sockaddr_un addr{};
        if (strlen(path) >= sizeof(addr.sun_path)) return false;
        addr.sun_family = AF_UNIX;
        strcpy(addr.sun_path, path);
        fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0 || connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) return false;
        timeval timeout{2, 0};
        if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) ||
            setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout))) return false;
        char reply[128], hash[65], extra;
        unsigned long long ns;
        if (!exchange("I\n", reply, sizeof(reply)) ||
            sscanf(reply, "%64[0123456789abcdefABCDEF] %llu%c", hash, &ns, &extra) != 2 ||
            strlen(hash) != 64 || !ns || ns > 60000000000ULL) return false;
        duration = ns;
        start = target = value = initial;
        if (const char* file = getenv("GOO_MOTION_TRACE")) {
            trace = fopen(file, "w");
            if (!trace) return false;
            setvbuf(trace, nullptr, _IOLBF, 0);
            fputs("frame,edit,time_ns,target_edge,edge,first_y,last_y,parent_height,active,retarget,before_edge,start_edge,sample_ns\n", trace);
        }
        fprintf(stderr, "Foil motion pin %s, duration %llu ns\n", hash, ns);
        return true;
    }

    bool advance(Uint64 now, float next_target) {
        sample_ns = 0;
        if (active && now - started >= duration) {
            active = false;
            value = target;
        }
        if (active) {
            const unsigned u = unsigned((now - started) * 1000000 / duration);
            char request[32], reply[32];
            Uint64 t = SDL_GetTicksNS();
            snprintf(request, sizeof(request), "S %u\n", u);
            if (!exchange(request, reply, sizeof(reply))) return false;
            char* end;
            long progress = strtol(reply, &end, 10);
            if (end == reply || *end || progress < 0 || progress > 1000000) return false;
            value = start + (target - start) * (float(progress) / 1000000.0f);
            sample_ns = SDL_GetTicksNS() - t;
        }
        before = value;
        retarget = next_target != target;
        if (retarget) {
            start = value;
            target = next_target;
            started = now;
            active = start != target;
        }
        return true;
    }
};
