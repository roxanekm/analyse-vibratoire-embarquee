#include "longueur.hpp"
#pragma once
#include <stdint.h>
#include <cstdio>
#include <cstring>
#include <time.h>

namespace wp {
struct Proxy;
struct Interface;
struct Message {
    const char *name, *signature;
    const Interface **types;
};
struct Interface {
    const char *name;
    int version, requests;
    const Message *methods;
    int events;
    const Message *signals;
};
using Fn = void (*)();
extern "C" {
extern const Interface wl_registry_interface, wl_output_interface, wl_surface_interface;
Proxy *wl_proxy_marshal_constructor(Proxy *, uint32_t, const Interface *, ...);
int wl_proxy_add_listener(Proxy *, Fn *, void *);
void wl_proxy_destroy(Proxy *);
int wl_display_roundtrip(Proxy *);
Proxy *gdk_wayland_display_get_wl_display(GdkDisplay *);
Proxy *gdk_wayland_window_get_wl_surface(GdkWindow *);
}
static const Interface *outputs[] = {&wl_output_interface};
static const Interface *numbers[7] = {};
static const Message events[] = {
    {"sync_output", "o", outputs}, {"presented", "uuuuuuu", numbers}, {"discarded", "", nullptr}};
static const Interface feedback = {"wp_presentation_feedback", 1, 0, nullptr, 3, events};
static const Interface *params[] = {&wl_surface_interface, &feedback};
static const Message requests[] = {{"destroy", "", nullptr}, {"feedback", "on", params}};
static const Message clocks[] = {{"clock_id", "u", numbers}};
static const Interface presentation = {"wp_presentation", 1, 2, requests, 1, clocks};
static Proxy *api = nullptr;
static bool monotonic = false;
static void clockInfo(void *, Proxy *, uint32_t id) {
    monotonic = id == CLOCK_MONOTONIC;
}
static Fn clockEvents[] = {Fn(clockInfo)};
static void global(void *, Proxy *registry, uint32_t name, const char *iface, uint32_t version) {
    if (api || version < 1 || strcmp(iface, presentation.name))
        return;
    api = wl_proxy_marshal_constructor(registry, 0, &presentation, name, presentation.name, 1u,
                                       nullptr);
    if (api && wl_proxy_add_listener(api, clockEvents, nullptr) != 0)
        api = nullptr;
}
static void removed(void *, Proxy *, uint32_t) {
}
static Fn registryEvents[] = {Fn(global), Fn(removed)};
static bool init(GdkDisplay *gdk) {
    Proxy *d = gdk_wayland_display_get_wl_display(gdk);
    if (!d)
        return false;
    auto reg = wl_proxy_marshal_constructor(d, 1, &wl_registry_interface, nullptr);
    if (!reg || wl_proxy_add_listener(reg, registryEvents, nullptr))
        return false;
    bool ok = wl_display_roundtrip(d) >= 0 && api && wl_display_roundtrip(d) >= 0 && monotonic;
    wl_proxy_destroy(reg);
    return ok;
}
static FILE *out = nullptr;
static unsigned requested = 0, receivedWP = 0, missed = 0;
static void output(void *, Proxy *, Proxy *) {
}
static void record(unsigned seq, unsigned long long ns, uint32_t flags) {
    if (!ns)
        ++missed;
    if (fprintf(out, "%u;%llu;%u\n", seq, ns, flags) < 0 || fflush(out))
        perror("journal Weston");
    ++receivedWP;
    if (receivedWP == totalFrames || receivedWP % 1000 == 0 || receivedWP == 1)
        fprintf(stderr, "Weston : %u retours | %u images écartées\n", receivedWP, missed);
}
static void visible(void *data, Proxy *obj, uint32_t hi, uint32_t lo, uint32_t ns, uint32_t,
                    uint32_t, uint32_t, uint32_t flags) {
    auto sec = (static_cast<unsigned long long>(hi) << 32) | lo;
    record(unsigned(uintptr_t(data)), ns < 1000000000U ? sec * 1000000000ULL + ns : 0, flags);
    wl_proxy_destroy(obj);
}
static void dropped(void *data, Proxy *obj) {
    record(unsigned(uintptr_t(data)), 0, 0);
    wl_proxy_destroy(obj);
}
static Fn replies[] = {Fn(output), Fn(visible), Fn(dropped)};
static void request(GdkWindow *win, unsigned seq, const char *folder) {
    if (seq <= requested)
        return;
    requested = seq;
    if (!out) {
        char path[128];
        snprintf(path, sizeof path, "%s/weston.csv", folder);
        out = fopen(path, "wx");
        if (!out) {
            perror("weston.csv");
            return;
        }
        fprintf(out, "fenetre;presentation_ns;flags\n");
    }
    auto surface = gdk_wayland_window_get_wl_surface(win);
    auto obj =
        surface ? wl_proxy_marshal_constructor(api, 1, &feedback, surface, nullptr) : nullptr;
    if (!obj || wl_proxy_add_listener(obj, replies, reinterpret_cast<void *>(uintptr_t(seq)))) {
        if (obj)
            wl_proxy_destroy(obj);
        record(seq, 0, 0);
    }
}
} // namespace wp
