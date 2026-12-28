#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Kairo C ABI declarations matching engine/platform.blood */
extern int32_t kairo_option(int32_t index);
extern double kairo_now(void);
extern int32_t kairo_open(int32_t width, int32_t height, int32_t offscreen);
extern void kairo_close(void);
extern int32_t kairo_poll(void);
extern int32_t kairo_key(int32_t code);
extern double kairo_axis(int32_t code);
extern int32_t kairo_swap(void);
extern int32_t kairo_upload(const double *v, size_t nv, const uint32_t *ix, size_t ni,
                            const uint8_t *pixels, size_t length);
extern int32_t kairo_reupload(const double *v, size_t nv, const uint32_t *ix, size_t ni);
extern void kairo_texture(const uint8_t *pixels, size_t length);
extern void kairo_release(void);
extern void kairo_begin(int32_t depth, double r, double g, double b);
extern void kairo_shadow_begin(const double *light_vp, size_t n);
extern void kairo_shadow_end(void);
extern void kairo_viewport(int32_t x, int32_t y, int32_t w, int32_t h);
extern void kairo_clear_depth(void);
extern int32_t kairo_ui(const double *verts, size_t n);
extern void kairo_lights(const double *values, size_t n);
extern void kairo_matrix(int32_t slot, const double *values, size_t n);
extern int32_t kairo_draw(uint32_t first, uint32_t count, int32_t kind,
                          double r, double g, double b);
extern int32_t kairo_draw_instanced(uint32_t first, uint32_t count,
                                    const double *instances, size_t n);
extern int32_t kairo_capture(void);
extern void kairo_stats(int32_t frames, double elapsed, double update, double simulation,
                        int32_t draws, int32_t triangles, int32_t active);

typedef struct { double x, y, z; } Vec3;

static Vec3 v3(double x, double y, double z) { return (Vec3){ x, y, z }; }
static Vec3 v_add(Vec3 a, Vec3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static Vec3 v_sub(Vec3 a, Vec3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static Vec3 v_scale(Vec3 a, double s) { return v3(a.x * s, a.y * s, a.z * s); }
static double v_dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vec3 v_cross(Vec3 a, Vec3 b) {
    return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static Vec3 v_unit(Vec3 a) {
    double l = sqrt(v_dot(a, a));
    return l > 1e-12 ? v_scale(a, 1.0 / l) : v3(0.0, 0.0, 0.0);
}

static void mat_mul(double out[16], const double a[16], const double b[16]) {
    for (int col = 0; col < 4; col++) {
        for (int row = 0; row < 4; row++) {
            double sum = 0.0;
            for (int k = 0; k < 4; k++) sum += a[k * 4 + row] * b[col * 4 + k];
            out[col * 4 + row] = sum;
        }
    }
}

static void mat_look_at(double out[16], Vec3 eye, Vec3 target, Vec3 up) {
    Vec3 z = v_unit(v_sub(eye, target));
    Vec3 x = v_unit(v_cross(up, z));
    Vec3 y = v_cross(z, x);
    out[0]  = x.x; out[1]  = y.x; out[2]  = z.x; out[3]  = 0.0;
    out[4]  = x.y; out[5]  = y.y; out[6]  = z.y; out[7]  = 0.0;
    out[8]  = x.z; out[9]  = y.z; out[10] = z.z; out[11] = 0.0;
    out[12] = -v_dot(x, eye);
    out[13] = -v_dot(y, eye);
    out[14] = -v_dot(z, eye);
    out[15] = 1.0;
}

static void mat_perspective(double out[16], double fov, double aspect, double near, double far) {
    memset(out, 0, 16 * sizeof(double));
    double s = 1.0 / tan(fov * 0.5);
    out[0]  = s / aspect;
    out[5]  = s;
    out[10] = (near + far) / (near - far);
    out[11] = -1.0;
    out[14] = (2.0 * far * near) / (near - far);
}

static void mat_ortho(double out[16], double height, double aspect, double near, double far) {
    memset(out, 0, 16 * sizeof(double));
    out[0]  = 2.0 / (height * aspect);
    out[5]  = 2.0 / height;
    out[10] = 2.0 / (near - far);
    out[14] = (near + far) / (near - far);
    out[15] = 1.0;
}

static void pack_model(double dst[16], Vec3 pos, Vec3 size, double yaw) {
    double c = cos(yaw), s = sin(yaw);
    /* Column 0: rotated (size.x, 0, 0) around Y */
    dst[0]  = c * size.x;  dst[1]  = 0.0;    dst[2]  = -s * size.x; dst[3]  = 0.0;
    /* Column 1: (0, size.y, 0) */
    dst[4]  = 0.0;         dst[5]  = size.y; dst[6]  = 0.0;         dst[7]  = 0.0;
    /* Column 2: rotated (0, 0, size.z) around Y */
    dst[8]  = s * size.z;  dst[9]  = 0.0;    dst[10] = c * size.z;  dst[11] = 0.0;
    /* Column 3: translation */
    dst[12] = pos.x;       dst[13] = pos.y;  dst[14] = pos.z;       dst[15] = 1.0;
}

static void pack_instance(double dst[20], Vec3 pos, Vec3 size, double yaw,
                          double r, double g, double b, int mode) {
    pack_model(dst, pos, size, yaw);
    /* Color + mode */
    dst[16] = r;           dst[17] = g;      dst[18] = b;           dst[19] = (double)mode;
}

typedef struct {
    double *v;
    size_t nv;
    uint32_t *ix;
    size_t ni;
} Geom;

static void push_vert(Geom *g, Vec3 p, Vec3 n, Vec3 tint) {
    g->v[g->nv++] = p.x;    g->v[g->nv++] = p.y;    g->v[g->nv++] = p.z;
    g->v[g->nv++] = n.x;    g->v[g->nv++] = n.y;    g->v[g->nv++] = n.z;
    g->v[g->nv++] = tint.x; g->v[g->nv++] = tint.y; g->v[g->nv++] = tint.z;
}

static void push_quad(Geom *g, Vec3 center, Vec3 u, Vec3 v) {
    Vec3 n = v_unit(v_cross(u, v));
    uint32_t base = (uint32_t)(g->nv / 9);
    Vec3 p = v_sub(center, v_scale(v_add(u, v), 0.5));
    Vec3 white = v3(1.0, 1.0, 1.0);
    push_vert(g, p, n, white);
    push_vert(g, v_add(p, u), n, white);
    push_vert(g, v_add(v_add(p, u), v), n, white);
    push_vert(g, v_add(p, v), n, white);
    g->ix[g->ni++] = base;
    g->ix[g->ni++] = base + 1;
    g->ix[g->ni++] = base + 2;
    g->ix[g->ni++] = base;
    g->ix[g->ni++] = base + 2;
    g->ix[g->ni++] = base + 3;
}

static void push_ui_rect(double *buf, size_t *n, double x, double y, double w, double h,
                         double r, double g, double b, double a) {
    const double pts[6][2] = {
        { x,     y     },
        { x + w, y     },
        { x + w, y + h },
        { x,     y     },
        { x + w, y + h },
        { x,     y + h },
    };
    for (int i = 0; i < 6; i++) {
        buf[(*n)++] = pts[i][0];
        buf[(*n)++] = pts[i][1];
        buf[(*n)++] = r;
        buf[(*n)++] = g;
        buf[(*n)++] = b;
        buf[(*n)++] = a;
    }
}

static int read_ppm_pixel(const char *path, int x, int y, uint8_t rgb[3]) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    int w = 0, h = 0, maxv = 0;
    if (fscanf(f, "P6 %d %d %d", &w, &h, &maxv) != 3 || w <= 0 || h <= 0 || maxv != 255) {
        fclose(f);
        return 0;
    }
    int c = fgetc(f);
    if (c == EOF || x < 0 || x >= w || y < 0 || y >= h) {
        fclose(f);
        return 0;
    }
    long offset = ((long)y * (long)w + (long)x) * 3L;
    if (fseek(f, offset, SEEK_CUR) != 0 || fread(rgb, 1, 3, f) != 3) {
        fclose(f);
        return 0;
    }
    fclose(f);
    return 1;
}

int main(void) {
    int status = 0;
    double verts[9 * 40];
    uint32_t indices[60];
    Geom g = { .v = verts, .nv = 0, .ix = indices, .ni = 0 };

    /* 1. Exact Kairo indexed triangle (indices 0..2) */
    push_vert(&g, v3(-0.4, -0.62, 0.0), v3(0.0, 0.0, 1.0), v3(0.24, 0.32, 1.0));
    push_vert(&g, v3( 0.4, -0.62, 0.0), v3(0.0, 0.0, 1.0), v3(0.06, 1.0,  0.83));
    push_vert(&g, v3( 0.0,  0.65, 0.0), v3(0.0, 0.0, 1.0), v3(1.0,  0.24, 0.34));
    g.ix[g.ni++] = 0;
    g.ix[g.ni++] = 1;
    g.ix[g.ni++] = 2;

    /* 2. Unit cube (indices 3..38, count 36) */
    uint32_t cube_first = (uint32_t)g.ni;
    Vec3 X = v3(1.0, 0.0, 0.0), Y = v3(0.0, 1.0, 0.0), Z = v3(0.0, 0.0, 1.0);
    push_quad(&g, v_scale(Z,  0.5), X, Y);
    push_quad(&g, v_scale(Z, -0.5), Y, X);
    push_quad(&g, v_scale(X,  0.5), Y, Z);
    push_quad(&g, v_scale(X, -0.5), Z, Y);
    push_quad(&g, v_scale(Y,  0.5), Z, X);
    push_quad(&g, v_scale(Y, -0.5), X, Z);
    uint32_t cube_count = (uint32_t)g.ni - cube_first;

    /* 3. Unit ground plane (indices 39..44, count 6) */
    uint32_t plane_first = (uint32_t)g.ni;
    push_quad(&g, v3(0.0, 0.0, 0.0), Z, X);
    uint32_t plane_count = (uint32_t)g.ni - plane_first;

    /* Simple contact AO texture (mostly bright, slightly darkened at center) */
    uint8_t *contact = malloc(256u * 256u);
    if (!contact) return 1;
    for (int row = 0; row < 256; row++) {
        for (int col = 0; col < 256; col++) {
            double dx = (col - 128) / 16.0;
            double dz = (row - 128) / 16.0;
            double d2 = dx * dx + dz * dz;
            double ao = 255.0 - 95.0 * exp(-d2 * 1.4);
            contact[row * 256 + col] = (uint8_t)ao;
        }
    }

    double t0 = kairo_now();
    if (!kairo_open(960, 540, 1)) {
        fprintf(stderr, "kairo_open failed\n");
        free(contact);
        return 2;
    }
    if (!kairo_poll()) {
        fprintf(stderr, "kairo_poll unexpectedly requested quit\n");
        status = 2;
        goto done;
    }
    if (kairo_axis(0) != 960.0 || kairo_axis(1) != 540.0 || kairo_key(0) != 0) {
        fprintf(stderr, "Unexpected axis/key initial state\n");
        status = 2;
        goto done;
    }
    (void)kairo_option(2);

    if (!kairo_upload(g.v, g.nv, g.ix, g.ni, contact, 256u * 256u)) {
        fprintf(stderr, "kairo_upload failed\n");
        status = 3;
        goto done;
    }

    /* Defensive ABI guard checks */
    if (!kairo_draw(0, 0, 0, 1.0, 1.0, 1.0) ||
        kairo_draw_instanced(0, 3, NULL, 20) != 0 ||
        kairo_ui(NULL, 18) != 0) {
        fprintf(stderr, "ABI guard check failed\n");
        status = 3;
        goto done;
    }

    /* -------- Pass 1: Kairo indexed triangle capture -------- */
    kairo_begin(0, 0.039, 0.055, 0.098);
    if (!kairo_draw(0, 3, 0, 1.0, 1.0, 1.0)) {
        fprintf(stderr, "kairo_draw(triangle) failed\n");
        status = 4;
        goto done;
    }
    setenv("KAIRO_CAPTURE", "build/sdl3_backend_tri.ppm", 1);
    if (!kairo_capture()) {
        fprintf(stderr, "kairo_capture(triangle) failed\n");
        status = 5;
        goto done;
    }
    if (!kairo_swap()) {
        fprintf(stderr, "kairo_swap(triangle) failed\n");
        status = 5;
        goto done;
    }

    /* -------- Pass 2: Shadow pass + instanced 3D scene + depth-cleared gizmo + sub-viewport + UI -------- */
    double proj[16], view[16], vp[16];
    mat_perspective(proj, 0.85, 960.0 / 540.0, 0.1, 64.0);
    mat_look_at(view, v3(3.4, 2.8, 4.4), v3(0.0, 0.55, 0.0), v3(0.0, 1.0, 0.0));
    mat_mul(vp, proj, view);

    double sproj[16], sview[16], light_vp[16];
    Vec3 sun = v_unit(v3(-0.45, 1.0, 0.46));
    Vec3 focus = v3(0.0, 0.5, 0.0);
    mat_ortho(sproj, 14.0, 1.0, 1.0, 48.0);
    mat_look_at(sview, v_add(focus, v_scale(sun, 22.0)), focus, v3(0.0, 1.0, 0.0));
    mat_mul(light_vp, sproj, sview);

    double floor_inst[20];
    pack_instance(floor_inst, v3(0.0, 0.0, 0.0), v3(10.0, 1.0, 10.0), 0.0,
                  0.76, 0.56, 0.36, 7); /* oak planks */

    double cube_insts[40];
    pack_instance(cube_insts + 0,  v3(-0.65, 0.65,  0.15), v3(1.1, 1.3, 1.1), 0.42,
                  0.18, 0.45, 0.90, 1); /* lit blue cube */
    pack_instance(cube_insts + 20, v3( 1.05, 0.45, -0.35), v3(0.9, 0.9, 0.9), -0.30,
                  0.85, 0.36, 0.24, 4); /* highlighted terracotta cube */

    /* Shadow depth pass */
    kairo_shadow_begin(light_vp, 16);
    if (!kairo_draw_instanced(cube_first, cube_count, cube_insts, 40)) {
        fprintf(stderr, "kairo_draw_instanced(shadow) failed\n");
        status = 6;
        goto done;
    }
    kairo_shadow_end();

    /* Main 3D lit pass */
    kairo_begin(1, 0.12, 0.16, 0.20);
    kairo_viewport(0, 0, 960, 540);
    kairo_matrix(0, vp, 16);
    const double lights[4] = { 1.8, 2.6, 1.5, 1.6 };
    kairo_lights(lights, 4);

    if (!kairo_draw_instanced(plane_first, plane_count, floor_inst, 20)) {
        fprintf(stderr, "kairo_draw_instanced(floor) failed\n");
        status = 7;
        goto done;
    }
    if (!kairo_draw_instanced(cube_first, cube_count, cube_insts, 40)) {
        fprintf(stderr, "kairo_draw_instanced(cubes) failed\n");
        status = 7;
        goto done;
    }

    /* Depth-tested 3D draw after kairo_clear_depth() simulating a gizmo overlay inside the blue cube */
    kairo_clear_depth();
    double gizmo_model[16];
    pack_model(gizmo_model, v3(-0.65, 0.65, 0.15), v3(0.42, 0.42, 0.42), 0.25);
    kairo_matrix(1, gizmo_model, 16);
    if (!kairo_draw(cube_first, cube_count, 1, 0.15, 0.95, 0.25)) {
        fprintf(stderr, "kairo_draw(gizmo) failed\n");
        status = 7;
        goto done;
    }

    /* Zero-size viewport draw must be cleanly clipped */
    kairo_viewport(0, 0, 0, 0);
    if (!kairo_draw(0, 3, 0, 1.0, 0.0, 0.0)) {
        fprintf(stderr, "kairo_draw(clipped viewport) failed\n");
        status = 7;
        goto done;
    }

    /* Sub-viewport Y-flip check: OpenGL bottom-left (24, 36, 120, 90) -> top-left y in [414, 504) */
    kairo_viewport(24, 36, 120, 90);
    kairo_clear_depth();
    double inset_model[16];
    pack_model(inset_model, v3(0.0, 0.55, 0.0), v3(1.5, 1.5, 1.5), 0.35);
    kairo_matrix(1, inset_model, 16);
    if (!kairo_draw(cube_first, cube_count, 10, 0.95, 0.15, 0.85)) {
        fprintf(stderr, "kairo_draw(sub-viewport) failed\n");
        status = 7;
        goto done;
    }

    /* Restore full viewport and draw UI overlay */
    kairo_viewport(0, 0, 960, 540);
    double ui_verts[72];
    size_t ui_n = 0;
    push_ui_rect(ui_verts, &ui_n, 0.0, 0.0, 960.0, 36.0, 0.10, 0.13, 0.17, 0.96);
    push_ui_rect(ui_verts, &ui_n, 820.0, 6.0, 120.0, 24.0, 0.12, 0.72, 0.68, 1.00);
    if (!kairo_ui(ui_verts, ui_n)) {
        fprintf(stderr, "kairo_ui failed\n");
        status = 8;
        goto done;
    }

    setenv("KAIRO_CAPTURE", "build/sdl3_backend_scene.ppm", 1);
    if (!kairo_capture()) {
        fprintf(stderr, "kairo_capture(scene) failed\n");
        status = 9;
        goto done;
    }
    if (!kairo_swap()) {
        fprintf(stderr, "kairo_swap(scene) failed\n");
        status = 9;
        goto done;
    }

    /* -------- Pass 3: Post-kairo_texture + kairo_reupload draw (also exercises m == 0 Z-remap) -------- */
    memset(contact, 128, 256u * 256u);
    kairo_texture(contact, 256u * 256u);
    /* Recolor the indexed triangle to solid bright green and set z = -0.5 to verify [-1, 1] -> [0, 1] remap */
    for (int i = 0; i < 3; i++) {
        g.v[i * 9 + 2] = -0.5;
        g.v[i * 9 + 6] = 0.15;
        g.v[i * 9 + 7] = 0.92;
        g.v[i * 9 + 8] = 0.28;
    }
    if (!kairo_reupload(g.v, g.nv, g.ix, g.ni)) {
        fprintf(stderr, "kairo_reupload failed\n");
        status = 10;
        goto done;
    }
    kairo_begin(1, 0.05, 0.05, 0.08);
    if (!kairo_draw(0, 3, 0, 1.0, 1.0, 1.0)) {
        fprintf(stderr, "kairo_draw(reupload) failed\n");
        status = 10;
        goto done;
    }
    setenv("KAIRO_CAPTURE", "build/sdl3_backend_reupload.ppm", 1);
    if (!kairo_capture() || !kairo_swap()) {
        fprintf(stderr, "kairo_capture/swap(reupload) failed\n");
        status = 10;
        goto done;
    }

    uint8_t bg[3] = {0}, tri[3] = {0};
    if (!read_ppm_pixel("build/sdl3_backend_reupload.ppm", 10, 10, bg) ||
        !read_ppm_pixel("build/sdl3_backend_reupload.ppm", 480, 270, tri)) {
        fprintf(stderr, "Failed to read back build/sdl3_backend_reupload.ppm\n");
        status = 11;
        goto done;
    }
    if (!(bg[0] < 30 && bg[1] < 30 && bg[2] < 40) ||
        !(tri[1] > 200 && tri[0] < 70 && tri[2] < 100)) {
        fprintf(stderr, "Unexpected post-reupload pixels: bg=(%u,%u,%u) tri=(%u,%u,%u)\n",
                bg[0], bg[1], bg[2], tri[0], tri[1], tri[2]);
        status = 11;
        goto done;
    }

    double elapsed = kairo_now() - t0;
    kairo_stats(3, elapsed > 0.0 ? elapsed : 0.001, elapsed * 0.1, 0.033, 7, 52, 5);

done:
    kairo_release();
    kairo_close();
    free(contact);
    return status;
}
