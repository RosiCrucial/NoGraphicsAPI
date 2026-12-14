#pragma once
#include <SDL3/SDL.h>
#include <atomic>
#if defined(__APPLE__)
#include <objc/message.h>
#include <objc/runtime.h>
#elif defined(_WIN32)
#include <windows.h>
#endif
#ifdef GOO_MOTION_PORTAL
#include <systemd/sd-bus.h>
#include <sys/eventfd.h>
#include <poll.h>
#include <unistd.h>
#include <thread>
#include <cstring>
#endif

namespace goo_scene {
// Subscribe only after a prepared application asks. An SDL event also wakes a window
// parked on a static reduced-motion frame; preference changes need no polling frames.
class MotionPreference {
    std::atomic_bool value{false};
    bool observing = false, initialized = false;
    Uint32 event_type = 0;
#ifdef GOO_MOTION_PORTAL
    std::thread worker;
    int stop_fd = -1;
    static constexpr auto ns = "org.freedesktop.appearance";
    static constexpr auto key = "reduced-motion";
    static constexpr auto portal = "org.freedesktop.portal.Desktop";
    static constexpr auto path = "/org/freedesktop/portal/desktop";
    static constexpr auto settings = "org.freedesktop.portal.Settings";
    static int reading(sd_bus_message* msg, void* userdata, sd_bus_error*) {
        if (sd_bus_message_is_method_error(msg, nullptr)) return 0;
        // Read historically wraps the setting in a second variant on some desktops.
        for (;;) {
            char type;
            const char* contents;
            if (sd_bus_message_peek_type(msg, &type, &contents) <= 0 || type != SD_BUS_TYPE_VARIANT) break;
            if (sd_bus_message_enter_container(msg, type, contents) <= 0) return 0;
        }
        uint32_t raw;
        if (sd_bus_message_read(msg, "u", &raw) <= 0 || raw > 1) return 0;
        auto& self = *static_cast<MotionPreference*>(userdata);
        if (self.value.exchange(raw == 1) != (raw == 1)) {
            SDL_Event wake{};
            wake.type = self.event_type;
            SDL_PushEvent(&wake);
        }
        return 0;
    }
    static int changed(sd_bus_message* msg, void* userdata, sd_bus_error* error) {
        const char *group, *name;
        if (sd_bus_message_read(msg, "ss", &group, &name) <= 0 || std::strcmp(group,ns) || std::strcmp(name,key)) return 0;
        return reading(msg,userdata,error);
    }
    void watch() {
        sd_bus* bus = nullptr;
        if (sd_bus_open_user(&bus) < 0) return;
        if (sd_bus_match_signal(bus, nullptr, portal, path, settings, "SettingChanged", changed, this) >= 0 &&
            sd_bus_call_method_async(bus, nullptr, portal, path, settings, "Read", reading, this, "ss", ns, key) >= 0) {
            for (;;) {
                const int n = sd_bus_process(bus, nullptr);
                if (n < 0) break;
                if (n > 0) continue;
                pollfd fds[] = {{stop_fd,POLLIN,0}, {sd_bus_get_fd(bus),short(sd_bus_get_events(bus)),0}};
                const int ready = poll(fds, 2, -1);
                if (ready < 0 && errno == EINTR) continue;
                if (ready < 0 || fds[0].revents || (fds[1].revents & (POLLERR|POLLHUP|POLLNVAL))) break;
            }
        }
        sd_bus_flush_close_unref(bus);
    }
#endif
public:
    bool begin() {
        if (observing) return false;
        observing = true;
        if (initialized) return true;
        initialized = true;
        if (const char* choice = SDL_getenv("PETAFAB_REDUCE_MOTION")) {
            if (!SDL_strcmp(choice,"0") || !SDL_strcmp(choice,"1")) {
                value = *choice == '1';
                return true;
            }
        }
#if defined(__APPLE__)
        const auto workspace = reinterpret_cast<id(*)(id,SEL)>(objc_msgSend)(
            reinterpret_cast<id>(objc_getClass("NSWorkspace")), sel_registerName("sharedWorkspace"));
        if (workspace) value = reinterpret_cast<BOOL(*)(id,SEL)>(objc_msgSend)(
            workspace, sel_registerName("accessibilityDisplayShouldReduceMotion"));
#elif defined(_WIN32)
        BOOL animations = TRUE;
        if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animations,0)) value = !animations;
#elif defined(GOO_MOTION_PORTAL)
        event_type = SDL_RegisterEvents(1);
        stop_fd = eventfd(0,EFD_CLOEXEC|EFD_NONBLOCK);
        if (event_type && stop_fd >= 0) worker = std::thread(&MotionPreference::watch, this);
#endif
        return true;
    }
    void end_observation() { observing = false; }
    bool handles(const SDL_Event& event) const { return event_type && event.type == event_type; }
    bool reduced() const { return value.load(); }
    ~MotionPreference() {
#ifdef GOO_MOTION_PORTAL
        if (worker.joinable()) {
            uint64_t stop = 1;
            const auto written = write(stop_fd,&stop,sizeof(stop));
            (void)written;
            worker.join();
        }
        if (stop_fd >= 0) close(stop_fd);
#endif
    }
};
}
