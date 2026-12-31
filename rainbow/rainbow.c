// Slowly morphing rainbow gradient as a Wayland background
#define _GNU_SOURCE
#include <math.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#define namespace namespace_
#include "layer-shell.h"
#undef namespace
#include "viewporter.h"

// Things to play with
#define FPS 5
#define SPEED 0.05f       // higher = faster morphing
#define SCALE 3.0f        // higher = more, smaller colour areas
#define BRIGHTNESS 0.32f  // 0 = black, 1 = white
#define COLOR 0.08f       // 0 = grey, higher = more vivid

// Rendered small, scaled up smoothly by the compositor
#define W 160
#define H 90
#define BYTES (W * H * 4)
#define MAX_OUTPUTS 8

struct output {
    uint32_t id;
    struct wl_output *wl;
    struct wl_surface *surface;
    struct zwlr_layer_surface_v1 *layer;
    struct wp_viewport *viewport;
    int ready; // compositor wants a new frame
};

static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct zwlr_layer_shell_v1 *shell;
static struct wp_viewporter *viewporter;
static struct output outputs[MAX_OUTPUTS];

static uint32_t channel(float v) {
    return (uint32_t)(fminf(fmaxf(v, 0), 1) * 255 + 0.5f);
}

static void render(uint32_t *px, float t) {
    for (int j = 0; j < H; j++) {
        for (int i = 0; i < W; i++) {
            float x = SCALE * i / H, y = SCALE * j / H;
            // Bend the coordinates a few times to get organic shapes
            for (int k = 1; k <= 3; k++) {
                x += 0.6f * sinf(1.7f * y + t + 2 * k);
                y += 0.6f * cosf(1.5f * x - 0.8f * t + k);
            }
            float hue = x + y + 0.5f * t;
            float light = BRIGHTNESS + 0.08f * sinf(x - y);
            px[j * W + i] = channel(light + COLOR * cosf(hue)) << 16 |
                            channel(light + COLOR * cosf(hue - 2.094f)) << 8 |
                            channel(light + COLOR * cosf(hue + 2.094f));
        }
    }
}

static void frame_done(void *data, struct wl_callback *cb, uint32_t time) {
    ((struct output *)data)->ready = 1;
    wl_callback_destroy(cb);
}
static const struct wl_callback_listener frame_listener = {frame_done};

static void configure(void *data, struct zwlr_layer_surface_v1 *layer,
                      uint32_t serial, uint32_t w, uint32_t h) {
    struct output *o = data;
    zwlr_layer_surface_v1_ack_configure(layer, serial);
    wp_viewport_set_destination(o->viewport, w, h);
    o->ready = 1;
}

static void remove_output(struct output *o) {
    if (o->surface) {
        wp_viewport_destroy(o->viewport);
        zwlr_layer_surface_v1_destroy(o->layer);
        wl_surface_destroy(o->surface);
    }
    wl_output_destroy(o->wl);
    memset(o, 0, sizeof *o);
}

static void closed(void *data, struct zwlr_layer_surface_v1 *layer) {
    ((struct output *)data)->ready = 0;
}
static const struct zwlr_layer_surface_v1_listener layer_listener = {configure, closed};

static void add_surface(struct output *o) {
    o->surface = wl_compositor_create_surface(compositor);
    o->viewport = wp_viewporter_get_viewport(viewporter, o->surface);
    o->layer = zwlr_layer_shell_v1_get_layer_surface(
        shell, o->surface, o->wl, ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND, "rainbow");
    zwlr_layer_surface_v1_set_anchor(o->layer, 15); // all four edges
    zwlr_layer_surface_v1_set_exclusive_zone(o->layer, -1);
    zwlr_layer_surface_v1_add_listener(o->layer, &layer_listener, o);
    // Let clicks pass through
    struct wl_region *empty = wl_compositor_create_region(compositor);
    wl_surface_set_input_region(o->surface, empty);
    wl_region_destroy(empty);
    wl_surface_commit(o->surface);
}

static void global(void *data, struct wl_registry *reg, uint32_t id,
                   const char *name, uint32_t version) {
    if (!strcmp(name, wl_compositor_interface.name))
        compositor = wl_registry_bind(reg, id, &wl_compositor_interface, 4);
    else if (!strcmp(name, wl_shm_interface.name))
        shm = wl_registry_bind(reg, id, &wl_shm_interface, 1);
    else if (!strcmp(name, zwlr_layer_shell_v1_interface.name))
        shell = wl_registry_bind(reg, id, &zwlr_layer_shell_v1_interface, 1);
    else if (!strcmp(name, wp_viewporter_interface.name))
        viewporter = wl_registry_bind(reg, id, &wp_viewporter_interface, 1);
    else if (!strcmp(name, wl_output_interface.name)) {
        for (int i = 0; i < MAX_OUTPUTS; i++) {
            if (outputs[i].wl) continue;
            outputs[i].id = id;
            outputs[i].wl = wl_registry_bind(reg, id, &wl_output_interface, 1);
            break;
        }
    }
}

static void global_remove(void *data, struct wl_registry *reg, uint32_t id) {
    for (int i = 0; i < MAX_OUTPUTS; i++)
        if (outputs[i].wl && outputs[i].id == id) remove_output(&outputs[i]);
}
static const struct wl_registry_listener registry_listener = {global, global_remove};

static double now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

int main(void) {
    struct wl_display *display = wl_display_connect(NULL);
    if (!display) return fprintf(stderr, "no Wayland display\n"), 1;
    wl_registry_add_listener(wl_display_get_registry(display), &registry_listener, NULL);
    wl_display_roundtrip(display);
    if (!compositor || !shm || !shell || !viewporter)
        return fprintf(stderr, "compositor lacks layer-shell or viewporter\n"), 1;

    // Two buffers, so we never draw into the one on screen
    int fd = memfd_create("rainbow", MFD_CLOEXEC);
    if (fd < 0 || ftruncate(fd, 2 * BYTES) < 0) return perror("shm"), 1;
    char *mem = mmap(NULL, 2 * BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (mem == MAP_FAILED) return perror("mmap"), 1;
    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, 2 * BYTES);
    struct wl_buffer *buffers[2];
    for (int i = 0; i < 2; i++)
        buffers[i] = wl_shm_pool_create_buffer(pool, i * BYTES, W, H, W * 4,
                                               WL_SHM_FORMAT_XRGB8888);

    int current = 0;
    double next = 0;
    for (;;) {
        int ready = 0;
        for (int i = 0; i < MAX_OUTPUTS; i++) {
            if (outputs[i].wl && !outputs[i].surface) add_surface(&outputs[i]);
            ready |= outputs[i].ready;
        }

        if (ready && now() >= next) {
            next = now() + 1.0 / FPS;
            current = !current;
            render((uint32_t *)(mem + current * BYTES), now() * SPEED);
            for (int i = 0; i < MAX_OUTPUTS; i++) {
                struct output *o = &outputs[i];
                if (!o->ready) continue;
                o->ready = ready = 0;
                wl_callback_add_listener(wl_surface_frame(o->surface), &frame_listener, o);
                wl_surface_attach(o->surface, buffers[current], 0, 0);
                wl_surface_damage_buffer(o->surface, 0, 0, W, H);
                wl_surface_commit(o->surface);
            }
        }

        // Sleep until the next frame is due, or until the compositor wants one
        while (wl_display_prepare_read(display) != 0) wl_display_dispatch_pending(display);
        wl_display_flush(display);
        int wait = ready ? (int)fmax(0, (next - now()) * 1000) + 1 : -1;
        struct pollfd p = {wl_display_get_fd(display), POLLIN, 0};
        if (poll(&p, 1, wait) > 0) wl_display_read_events(display);
        else wl_display_cancel_read(display);
        if (wl_display_dispatch_pending(display) < 0) return 1;
    }
}
