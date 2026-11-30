/*
 * hd3d.c - Stunts' 3D view redrawn at the output resolution.
 *
 * The game keeps running and drawing exactly as it did; hooks that
 * tools/lift.py wraps around its 3D engine (docs/hd.md) hand this file the
 * same primitives the game draws, in the game's painter order, with the
 * screen positions at full precision:
 *
 *   hd_proj    after vector_to_point: the view-space vertex and the game's
 *              rounded screen point; we keep cx + x*fx/z exactly
 *   hd_shape   before each object is transformed: a new set of vertices
 *   hd_insert  before a primitive joins the depth-sorted list: its points
 *              are written, and each is matched to the exact projection
 *              that produced it
 *   hd_polys   around the list walker that draws the sorted primitives:
 *              the list in draw order, and the 3D view's buffer before
 *              (sky and ground) and after (the game's own 320x200 render)
 *   hd_draw    around each drawing routine the walker calls: one primitive
 *   hd_cam     after the camera sets its clip rectangle (widescreen)
 *
 * At present time the screen is composed at S x 320 by S x 200: every pixel
 * of the 3D view that still shows what the walker left (not covered by the
 * dashboard, the HUD or a menu) is taken from the hi-res render -- the game's
 * backdrop, scaled, with the primitives filled over it sharp -- and the rest
 * from the game's own picture, scaled.
 */
#include "machine.h"
#include <math.h>
#include <stddef.h>

/* DGROUP offsets and the code segment's variables, MCGA build of Stunts 1.1
 * (the functions they belong to are checked at lift time: tools/lift.py
 * HD3D). */
enum {
    P_CX = 0x4C46, P_CY = 0x4C48, P_FX = 0x4C4A, P_FY = 0x4C4C,   /* projection */
    L_COUNT = 0x8B76, L_NEXT = 0x5766, L_PTR = 0x5A88, L_HEAD = 0x190,   /* the sorted list */
    M_COLOR = 0x9EC2, M_KIND = 0xA5AE,                            /* material tables (pointers) */
    C_TARGET = 0x5F22, C_ROWS = 0x5F2A,                            /* in the drawing code's segment */
    C_Y0 = 0x5F30, C_Y1 = 0x5F32, C_X0 = 0x5F3A, C_X1 = 0x5F3C,    /* the clip rectangle */
};
#define DRAW_SEG (0x1EA2 + 0x110)   /* that segment at run time (LOAD_SEG 0x110) */

#define LMAX 400                    /* the game's list holds 400 */
#define VMAX 16                     /* points per primitive we keep exactly */

/* ---- vertices of the current object: rounded point -> exact point ---- */
typedef struct { int16_t ix, iy; float x, y; } Proj;
static Proj proj[2048];
static int nproj;

static inline uint16_t rd16(uint16_t seg, uint16_t off) { return mem_read16(&g_cpu, seg, off); }
static inline uint8_t rd8(uint16_t seg, uint16_t off) { return mem_read8(&g_cpu, seg, off); }

void hd_shape(CPU *c) { (void)c; nproj = 0; }

void hd_proj(CPU *c, uint16_t ds, uint16_t v, uint16_t p)
{
    (void)c;
    int16_t z = (int16_t)rd16(ds, v + 4);
    if (z <= 0) return;
    if (nproj == (int)(sizeof proj / sizeof *proj)) nproj = 0;   /* an object this big: start over */
    int16_t x = (int16_t)rd16(ds, v), y = (int16_t)rd16(ds, v + 2);
    Proj *q = &proj[nproj++];
    q->ix = (int16_t)rd16(ds, p); q->iy = (int16_t)rd16(ds, p + 2);
    q->x = (float)((int16_t)rd16(ds, P_CX) + (double)x * rd16(ds, P_FX) / z);
    q->y = (float)((int16_t)rd16(ds, P_CY) - (double)y * rd16(ds, P_FY) / z);
}

/* ---- each primitive's exact points, by its slot in the game's list ---- */
static float exact[LMAX][VMAX][2];
static uint16_t exact_ok[LMAX];     /* bit k: point k is exact */

void hd_insert(CPU *c)
{
    uint16_t ds = c->ds, i = rd16(ds, L_COUNT);
    if (i >= LMAX) return;
    uint16_t off = rd16(ds, L_PTR + 4 * i), seg = rd16(ds, L_PTR + 4 * i + 2);
    int n = rd8(seg, off + 3);
    exact_ok[i] = 0;
    for (int k = 0; k < n && k < VMAX; k++) {
        int16_t ix = (int16_t)rd16(seg, off + 6 + 4 * k), iy = (int16_t)rd16(seg, off + 8 + 4 * k);
        for (int j = nproj - 1; j >= 0; j--)
            if (proj[j].ix == ix && proj[j].iy == iy) {
                exact[i][k][0] = proj[j].x; exact[i][k][1] = proj[j].y;
                exact_ok[i] |= 1 << k;
                break;
            }
    }
}

/* ---- one frame of the 3D view, as drawn ---- */
enum { D_POLY, D_POLY2, D_POLYSTK, D_STIPPLE, D_STIPPLE2, D_LINE, D_SPHERE, D_PIXEL };
enum { P_POLY, P_LINE, P_ELLIPSE };
#define PMAX 64                     /* points in one drawn polygon (a wheel's are many) */

typedef struct {
    uint8_t shape, color, color2, kind;   /* kind: 0 solid, 1 stipple with holes, 2 two-colour stipple */
    uint16_t pat;                   /* the stipple: high byte even rows, low byte odd */
    int n;
    float pt[PMAX][2];              /* screen coordinates; pixel k spans [k, k+1) */
} Prim;

typedef struct {
    int ok;
    int x0, y0, x1, y1;             /* the clip rectangle, x1/y1 exclusive */
    int e;                          /* widescreen: game columns added each side */
    unsigned long long serial;      /* which captured frame */
    uint8_t bg[200][320], fg[200][320];
    int nprim;
    Prim prim[1024];
} View;
static View views[2];               /* the newest, and the one before */
static int cur, active, depth;

/* Widescreen (Hor+): the camera's 3D clip rectangle (DGROUP 5740, x then y,
 * inclusive) is widened by `wide` columns each side before the game culls, so
 * the list holds what lies beyond the 4:3 edges too. The game's own drawing
 * still clips to its buffer (1EA2:5F3A); only the hi-res render shows the
 * rest. Only a full-width view (the race) is widened. */
static int wide, cam_wide;
void hd_set_wide(int e) { wide = e; }
void hd_cam(CPU *c)
{
    cam_wide = 0;
    if (!wide) return;
    int16_t x0 = (int16_t)rd16(c->ds, 0x5740), x1 = (int16_t)rd16(c->ds, 0x5742);
    if (x0 > 0 || x1 < 319) return;
    mem_write16(c, c->ds, 0x5740, (uint16_t)(x0 - wide));
    mem_write16(c, c->ds, 0x5742, (uint16_t)(x1 + wide));
    cam_wide = 1;
}

/* The walker's list, to find each polygon's exact points again when the
 * walker draws it: the points it passes are the list's, copied. */
typedef struct { int n; int16_t ip[VMAX][2]; uint16_t ok; float xp[VMAX][2]; } Item;
static Item items[LMAX];
static int nitems, cursor;

static int hd_dbg, hd_check;
static void check(const View *v);
static void check_report(void);
static unsigned long long n_frames, n_draws[8], n_exact, n_round, n_dropped;
static uint64_t c_us, c_n;          /* time spent composing */

static void grab(View *v, uint8_t (*dst)[320])
{
    uint16_t t = rd16(DRAW_SEG, C_TARGET), rows = rd16(DRAW_SEG, C_ROWS);
    for (int y = v->y0; y < v->y1; y++) {
        uint16_t r = rd16(DRAW_SEG, (uint16_t)(rows + 2 * y));
        for (int x = v->x0; x < v->x1; x++) dst[y][x] = rd8(t, (uint16_t)(r + x));
    }
}

void hd_polys(CPU *c, int after)
{
    View *v = &views[cur];
    static int init;
    if (!init) { init = 1; hd_dbg = getenv("STUNTS_HD_DEBUG") != NULL; hd_check = getenv("STUNTS_HD_CHECK") != NULL; }
    if (after) {
        nproj = 0;
        if (active) { grab(v, v->fg); v->ok = 1; v->serial = ++n_frames; cur ^= 1; if (hd_check) check(v); }
        active = 0;
        if (hd_dbg && v->ok && n_frames % 50 == 1)
            fprintf(stderr, "[hd] frame %llu: target %04X clip %d,%d-%d,%d, %d list entries, %d drawn\n",
                    n_frames, rd16(DRAW_SEG, C_TARGET), v->x0, v->y0, v->x1, v->y1, nitems, v->nprim);
        return;
    }
    v->ok = 0;
    v->x0 = (int16_t)rd16(DRAW_SEG, C_X0); v->x1 = (int16_t)rd16(DRAW_SEG, C_X1);
    v->y0 = (int16_t)rd16(DRAW_SEG, C_Y0); v->y1 = (int16_t)rd16(DRAW_SEG, C_Y1);
    if (v->x0 < 0) v->x0 = 0;
    if (v->x1 > 320) v->x1 = 320;
    if (v->y0 < 0) v->y0 = 0;
    if (v->y1 > 200) v->y1 = 200;
    if (v->x0 >= v->x1 || v->y0 >= v->y1) return;
    grab(v, v->bg);
    v->e = cam_wide && v->x0 == 0 && v->x1 == 320 ? wide : 0;
    v->nprim = 0;
    active = 1; depth = 0;
    /* the list in the walker's order (14D6:1296): next[] from the head */
    uint16_t ds = c->ds, n = rd16(ds, L_COUNT), i = L_HEAD;
    nitems = cursor = 0;
    for (unsigned k = 0; k < n && k < LMAX; k++) {
        i = rd16(ds, (uint16_t)(L_NEXT + 2 * i));
        if (i >= LMAX) break;
        uint16_t off = rd16(ds, L_PTR + 4 * i), seg = rd16(ds, L_PTR + 4 * i + 2);
        Item *it = &items[nitems++];
        it->n = rd8(seg, off + 4) == 0 ? rd8(seg, off + 3) : 0;    /* polygons only */
        if (it->n > VMAX) it->n = 0;
        it->ok = exact_ok[i];
        for (int j = 0; j < it->n; j++) {
            it->ip[j][0] = (int16_t)rd16(seg, off + 6 + 4 * j);
            it->ip[j][1] = (int16_t)rd16(seg, off + 8 + 4 * j);
            it->xp[j][0] = exact[i][j][0]; it->xp[j][1] = exact[i][j][1];
        }
    }
}

static inline uint16_t arg(CPU *c, int k) { return mem_read16(c, c->ss, (uint16_t)(c->sp + 4 + 2 * k)); }

/* A polygon the walker passes: its points, exact where the list entry it
 * came from has them. */
static void take_points(Prim *p, uint16_t seg, uint16_t off, int n)
{
    int16_t ip[PMAX][2];
    if (n > PMAX) n = PMAX;
    p->n = n;
    for (int j = 0; j < n; j++) {
        ip[j][0] = (int16_t)rd16(seg, (uint16_t)(off + 4 * j));
        ip[j][1] = (int16_t)rd16(seg, (uint16_t)(off + 4 * j + 2));
        p->pt[j][0] = ip[j][0] + 0.5f; p->pt[j][1] = ip[j][1] + 0.5f;   /* that pixel's middle */
    }
    for (int k = cursor; k < nitems && k < cursor + 8 && !hd_check; k++) {
        const Item *it = &items[k];
        if (it->n != n || memcmp(it->ip, ip, sizeof ip[0] * n)) continue;
        for (int j = 0; j < n; j++)
            if (it->ok >> j & 1) { p->pt[j][0] = it->xp[j][0]; p->pt[j][1] = it->xp[j][1]; n_exact++; }
            else n_round++;
        cursor = k + 1;
        return;
    }
    n_round += n;
}

void hd_draw(CPU *c, int which, int after)
{
    if (!active) return;
    if (after) { depth--; return; }
    if (depth++) return;                       /* drawn by a routine we already have */
    View *v = &views[cur];
    if (v->nprim == (int)(sizeof v->prim / sizeof *v->prim)) { n_dropped++; return; }
    Prim *p = &v->prim[v->nprim++];
    memset(p, 0, offsetof(Prim, pt));
    n_draws[which]++;
    switch (which) {
    case D_POLY: case D_POLY2:
        p->color = (uint8_t)arg(c, 0);
        take_points(p, c->ds, arg(c, 2), arg(c, 1));
        break;
    case D_POLYSTK:                            /* the points follow the count on the stack */
        p->color = (uint8_t)arg(c, 0);
        take_points(p, c->ss, (uint16_t)(c->sp + 8), arg(c, 1));
        break;
    case D_STIPPLE:
        p->kind = 1; p->pat = arg(c, 0); p->color = (uint8_t)arg(c, 1);
        take_points(p, c->ds, arg(c, 3), arg(c, 2));
        break;
    case D_STIPPLE2:
        p->kind = 2; p->pat = arg(c, 0); p->color2 = (uint8_t)arg(c, 1); p->color = (uint8_t)arg(c, 2);
        take_points(p, c->ds, arg(c, 4), arg(c, 3));
        break;
    case D_LINE:
        p->shape = P_LINE; p->color = (uint8_t)arg(c, 4); p->n = 2;
        for (int j = 0; j < 4; j++) p->pt[j / 2][j % 2] = (int16_t)arg(c, j) + 0.5f;
        break;
    case D_SPHERE: {                           /* the game's: width w, height 13/16 w */
        float w = (int16_t)arg(c, 2);
        p->shape = P_ELLIPSE; p->color = (uint8_t)arg(c, 3); p->n = 2;
        p->pt[0][0] = (int16_t)arg(c, 0) + 0.5f; p->pt[0][1] = (int16_t)arg(c, 1) + 0.5f;
        p->pt[1][0] = w / 2; p->pt[1][1] = w * 13 / 32;
        break;
    }
    case D_PIXEL: {
        float x = (int16_t)arg(c, 0), y = (int16_t)arg(c, 1);
        p->color = (uint8_t)arg(c, 2); p->n = 4;
        p->pt[0][0] = x; p->pt[0][1] = y; p->pt[1][0] = x + 1; p->pt[1][1] = y;
        p->pt[2][0] = x + 1; p->pt[2][1] = y + 1; p->pt[3][0] = x; p->pt[3][1] = y + 1;
        break;
    }
    }
}

void hd_report(void)
{
    if (!n_frames) return;
    fprintf(stderr, "[hd] %llu 3D frames; drawn: polygon %llu+%llu+%llu, stippled %llu+%llu, line %llu, "
            "sphere %llu, pixel %llu; polygon points exact %llu, rounded %llu; dropped %llu\n", n_frames,
            n_draws[0], n_draws[1], n_draws[2], n_draws[3], n_draws[4], n_draws[5], n_draws[6], n_draws[7],
            n_exact, n_round, n_dropped);
    check_report();
    if (c_n) fprintf(stderr, "[hd] %llu frames composed, %.2f ms each\n", c_n, c_us / 1000.0 / c_n);
}

/* ---- rasterising at S x ---- */
static uint32_t *ob;                /* the output, S*320 wide */
static int ow, oh, cx0, cy0, cx1, cy1;   /* output size, clip in output pixels */
static int sc;                      /* S */
static const Prim *sp_prim;         /* the primitive being filled */
static uint32_t sp_col, sp_col2;
static int ox, ex;                  /* canvas x of game x 0 (e*S); e */

/* The game's stipples are 8x2 bit masks in screen space: kept at the game's
 * pixel size, so a stippled surface looks as it did. */
static void span(int y, double xa, double xb)
{
    int a = (int)ceil(xa - 0.5) + ox, b = (int)ceil(xb - 0.5) + ox;   /* pixel centres in [xa, xb) */
    if (a < cx0) a = cx0;
    if (b > cx1) b = cx1;
    uint32_t *r = ob + (size_t)y * ow;
    if (!sp_prim->kind) { for (int x = a; x < b; x++) r[x] = sp_col; return; }
    int gy = y / sc;
    uint8_t bits = (uint8_t)(gy & 1 ? sp_prim->pat : sp_prim->pat >> 8);
    for (int x = a; x < b; x++) {
        int on = bits >> (7 - ((x / sc - ex) & 7)) & 1;
        if (on) r[x] = sp_col;
        else if (sp_prim->kind == 2) r[x] = sp_col2;
    }
}

/* Any simple polygon, even-odd, sampled at pixel centres. */
static void fill_poly(const float (*pt)[2], int n, double S)
{
    double ymin = 1e9, ymax = -1e9;
    for (int k = 0; k < n; k++) {
        if (pt[k][1] < ymin) ymin = pt[k][1];
        if (pt[k][1] > ymax) ymax = pt[k][1];
    }
    int ya = (int)ceil(ymin * S - 0.5), yb = (int)ceil(ymax * S - 0.5);
    if (ya < cy0) ya = cy0;
    if (yb > cy1) yb = cy1;
    for (int y = ya; y < yb; y++) {
        double yc = (y + 0.5) / S, xs[PMAX];
        int m = 0;
        for (int k = 0; k < n; k++) {
            const float *a = pt[k], *b = pt[(k + 1) % n];
            if ((a[1] <= yc) == (b[1] <= yc)) continue;
            xs[m++] = (a[0] + (yc - a[1]) / (b[1] - a[1]) * (b[0] - a[0])) * S;
        }
        for (int i = 1; i < m; i++)                       /* m is tiny: insertion sort */
            for (int j = i; j > 0 && xs[j] < xs[j - 1]; j--) { double t = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t; }
        for (int i = 0; i + 1 < m; i += 2) span(y, xs[i], xs[i + 1]);
    }
}

/* A line one game pixel wide, as the game's own is: a thin quad. */
static void fill_line(const float *a, const float *b, double S)
{
    double dx = b[0] - a[0], dy = b[1] - a[1], l = sqrt(dx * dx + dy * dy);
    float q[4][2];
    if (l < 1e-6) { dx = 1; dy = 0; l = 1; }
    double nx = -dy / l * 0.5, ny = dx / l * 0.5, ex = dx / l * 0.5, ey = dy / l * 0.5;
    q[0][0] = (float)(a[0] - ex + nx); q[0][1] = (float)(a[1] - ey + ny);
    q[1][0] = (float)(b[0] + ex + nx); q[1][1] = (float)(b[1] + ey + ny);
    q[2][0] = (float)(b[0] + ex - nx); q[2][1] = (float)(b[1] + ey - ny);
    q[3][0] = (float)(a[0] - ex - nx); q[3][1] = (float)(a[1] - ey - ny);
    fill_poly(q, 4, S);
}

static void fill_ellipse(const float *c, const float *r, double S)
{
    if (r[0] <= 0 || r[1] <= 0) return;
    int ya = (int)ceil((c[1] - r[1]) * S - 0.5), yb = (int)ceil((c[1] + r[1]) * S - 0.5);
    if (ya < cy0) ya = cy0;
    if (yb > cy1) yb = cy1;
    for (int y = ya; y < yb; y++) {
        double t = ((y + 0.5) / S - c[1]) / r[1], h = 1 - t * t;
        if (h <= 0) continue;
        h = sqrt(h) * r[0];
        span(y, (c[0] - h) * S, (c[0] + h) * S);
    }
}

/* The view's backdrop, then its primitives back to front, at S x into out
 * (ow pixels a row), widened by e game columns each side. Beyond the game's
 * 320 columns the backdrop (sky, hills, ground: a bitmap the game draws only
 * as wide as its screen) carries on as its edge column. */
static void render(const View *v, uint32_t *out, int S, const uint32_t *pal, int e)
{
    ob = out; sc = S; ex = e; ox = e * S;
    cx0 = (v->x0 - e) * S + ox; cx1 = (v->x1 + e) * S + ox; cy0 = v->y0 * S; cy1 = v->y1 * S;
    for (int y = cy0; y < cy1; y++) {
        const uint8_t *b = v->bg[y / S];
        uint32_t *r = out + (size_t)y * ow + cx0;
        for (int gx = v->x0 - e; gx < v->x1 + e; gx++) {
            uint32_t c = pal[b[gx < v->x0 ? v->x0 : gx >= v->x1 ? v->x1 - 1 : gx]];
            for (int k = 0; k < S; k++) *r++ = c;
        }
    }
    for (int k = 0; k < v->nprim; k++) {
        const Prim *p = sp_prim = &v->prim[k];
        sp_col = pal[p->color]; sp_col2 = pal[p->color2];
        if (p->shape == P_POLY) fill_poly(p->pt, p->n, S);
        else if (p->shape == P_LINE) fill_line(p->pt[0], p->pt[1], S);
        else fill_ellipse(p->pt[0], p->pt[1], S);
    }
}

/* STUNTS_HD_CHECK=1: every frame, the captured primitives with the game's own
 * rounded points are drawn at 1x and compared with what the game drew. Edges
 * differ by the fill rule (the game's spans include both ends and step its
 * edges from the top of each row; ours sample pixel centres), which shows as
 * runs one pixel thick along shallow edges and on hairline slivers. A missing
 * or misordered surface differs in two dimensions: a pixel that differs along
 * with all eight of its neighbours is counted. STUNTS_HD_CHECK_DUMP=dir saves
 * the worst frame (the game's, ours, and the differences in white). */
static void dump_bmp(const char *path, const uint8_t (*px)[320])
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    uint32_t hdr[13] = { 0, 0, 54, 40, 320, (uint32_t)-200, 1 | 24 << 16, 0, 320 * 200 * 3, 0, 0, 0, 0 };
    hdr[0] = 54 + 320 * 200 * 3;
    fwrite("BM", 1, 2, f); fwrite(hdr, 4, 13, f);
    for (int y = 0; y < 200; y++)
        for (int x = 0; x < 320; x++) { uint32_t c = vga_color(px[y][x]); uint8_t b[3] = { (uint8_t)c, (uint8_t)(c >> 8), (uint8_t)(c >> 16) }; fwrite(b, 1, 3, f); }
    fclose(f);
}

static unsigned long long k_frames, k_inner, k_bad_frames;
static int k_worst;
static void check(const View *v)
{
    static uint32_t buf[200 * 320], id[256];
    const char *from = getenv("STUNTS_HD_CHECK_FROM");     /* ms of game time to start at */
    if (from && emu_us() / 1000 < (uint64_t)atof(from)) return;
    for (int i = 0; i < 256; i++) id[i] = (uint32_t)i;
    ow = 320;
    render(v, buf, 1, id, 0);
    int inner = 0;
    for (int y = v->y0 + 1; y < v->y1 - 1; y++)
        for (int x = v->x0 + 1; x < v->x1 - 1; x++) {
            int all = 1;
            for (int dy = -1; dy <= 1 && all; dy++)
                for (int dx = -1; dx <= 1; dx++)
                    if (buf[(y + dy) * 320 + x + dx] == v->fg[y + dy][x + dx]) { all = 0; break; }
            inner += all;
        }
    k_frames++; k_inner += inner;
    if (inner > k_worst) {
        k_worst = inner;
        const char *dir = getenv("STUNTS_HD_CHECK_DUMP");   /* the worst frame: game, ours, where */
        if (dir) {
            static uint8_t ours[200][320], mark[200][320];
            for (int y = 0; y < 200; y++)
                for (int x = 0; x < 320; x++) {
                    ours[y][x] = (uint8_t)buf[y * 320 + x];
                    mark[y][x] = ours[y][x] == v->fg[y][x] ? v->fg[y][x] : 0x0F;
                }
            char path[512];
            snprintf(path, sizeof path, "%s/worst-game.bmp", dir); dump_bmp(path, v->fg);
            snprintf(path, sizeof path, "%s/worst-ours.bmp", dir); dump_bmp(path, ours);
            snprintf(path, sizeof path, "%s/worst-diff.bmp", dir); dump_bmp(path, mark);
            fprintf(stderr, "[hd-check] worst so far: t=%llu ms, %d pixels\n", (unsigned long long)(emu_us() / 1000), inner);
        }
    }
    if (inner && k_bad_frames++ < 20)
        fprintf(stderr, "[hd-check] t=%llu ms: %d pixels differ in 3x3 blocks\n",
                (unsigned long long)(emu_us() / 1000), inner);
}

static void check_report(void)
{
    if (k_frames)
        fprintf(stderr, "[hd-check] %llu frames: %llu pixels differ in 3x3 blocks in all (worst frame %d), "
                "%llu frames with any\n", k_frames, k_inner, k_worst, k_bad_frames);
}

/* The screen as the game shows it, with the 3D view at S x. Returns 0 when
 * there is no 3D view on screen (menus, the intro). */
static int cached;                  /* compose_inner found it already done */
static int compose_inner(uint32_t *out, int S, int *w, int *h);
int hd_compose(uint32_t *out, int S, int *w, int *h)
{
    uint64_t t = host_us();
    cached = 0;
    int r = compose_inner(out, S, w, h);
    if (r && !cached) { c_us += host_us() - t; c_n++; }
    return r;
}

static int compose_inner(uint32_t *out, int S, int *w, int *h)
{
    if (!vga_chained()) return 0;
    static uint8_t scr[200][320];
    vga_indices(scr, 200);
    /* the newest view the screen agrees with */
    View *v = NULL;
    for (int k = 1; k <= 2 && !v; k++) {
        View *t = &views[(cur + k) & 1];
        if (!t->ok) continue;
        long same = 0, all = (long)(t->x1 - t->x0) * (t->y1 - t->y0);
        for (int y = t->y0; y < t->y1; y++)
            for (int x = t->x0; x < t->x1; x++)
                same += scr[y][x] == t->fg[y][x];
        if (same * 2 > all) v = t;
    }
    if (!v) return 0;
    uint32_t pal[256];
    for (int i = 0; i < 256; i++) pal[i] = vga_color(i);
    int e = v->e;
    if ((320 + 2 * e) * S * 200 * S > HD_FRAME_MAX) return 0;
    /* the same view, screen and palette as last time: out still holds it */
    static const View *l_v; static unsigned long long l_n; static int l_S;
    static uint8_t l_scr[200][320]; static uint32_t l_pal[256]; static uint32_t *l_out;
    if (v == l_v && v->serial == l_n && S == l_S && out == l_out && !memcmp(scr, l_scr, sizeof scr)
        && !memcmp(pal, l_pal, sizeof pal)) {
        *w = (320 + 2 * e) * S; *h = 200 * S; cached = 1;
        return 1;
    }
    l_v = v; l_n = v->serial; l_S = S; l_out = out;
    memcpy(l_scr, scr, sizeof scr); memcpy(l_pal, pal, sizeof pal);
    ow = (320 + 2 * e) * S; oh = 200 * S;
    render(v, out, S, pal, e);
    /* the game's own pixels wherever they are not the 3D view's; beside the
     * game's 320 columns, the view's rows or black (the dashboard stays put) */
    for (int y = 0; y < oh; y++) {
        int gy = y / S, in_rows = gy >= v->y0 && gy < v->y1;
        uint32_t *r = out + (size_t)y * ow;
        if (!in_rows)
            for (int x = 0; x < e * S; x++) { r[x] = 0xFF000000u; r[ow - 1 - x] = 0xFF000000u; }
        r += e * S;
        for (int gx = 0; gx < 320; gx++, r += S) {
            uint8_t s = scr[gy][gx];
            if (in_rows && gx >= v->x0 && gx < v->x1 && s == v->fg[gy][gx]) continue;
            for (int k = 0; k < S; k++) r[k] = pal[s];
        }
    }
    *w = ow; *h = oh;
    return 1;
}
