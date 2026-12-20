// MUNDO ABIERTO PSP - Etapa 1
// Un solo archivo: no carga imagenes, sonidos ni guarda nada en disco.
// Todo se dibuja con triangulos de colores. Solo codigo de modo usuario.

#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspge.h>
#include <pspgu.h>
#include <pspgum.h>
#include <math.h>
#include <string.h>

PSP_MODULE_INFO("MundoAbierto", PSP_MODULE_USER, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER);

#define BUF_W 512
#define SCR_W 480
#define SCR_H 272

#define RGB(r, g, b) (0xFF000000u | ((unsigned)(b) << 16) | ((unsigned)(g) << 8) | (unsigned)(r))

static unsigned int __attribute__((aligned(16))) list[262144];

typedef struct {
    unsigned int color;
    float x, y, z;
} Vtx;

#define VTX_FLAGS (GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D)

/* ---------- Salida con el boton HOME ---------- */
static int exit_callback(int arg1, int arg2, void *common) {
    sceKernelExitGame();
    return 0;
}

static int callback_thread(SceSize args, void *argp) {
    int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

static void setup_callbacks(void) {
    int thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, NULL);
    if (thid >= 0) sceKernelStartThread(thid, 0, NULL);
}

/* ---------- Utilidades ---------- */
static float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

static unsigned shade(unsigned c, float f) {
    unsigned r = (unsigned)((float)(c & 0xFF) * f);
    unsigned g = (unsigned)((float)((c >> 8) & 0xFF) * f);
    unsigned b = (unsigned)((float)((c >> 16) & 0xFF) * f);
    return RGB(r, g, b);
}

static void put_quad(Vtx *v, float x0, float y0, float z0, float x1, float y1, float z1,
                     float x2, float y2, float z2, float x3, float y3, float z3, unsigned c) {
    v[0] = (Vtx){c, x0, y0, z0};
    v[1] = (Vtx){c, x1, y1, z1};
    v[2] = (Vtx){c, x2, y2, z2};
    v[3] = (Vtx){c, x0, y0, z0};
    v[4] = (Vtx){c, x2, y2, z2};
    v[5] = (Vtx){c, x3, y3, z3};
}

/* Caja con base en y = by (sin cara inferior). Cinco caras = 30 vertices. */
static void draw_box(float cx, float by, float cz, float sx, float sy, float sz, unsigned c) {
    float hx = sx * 0.5f, hz = sz * 0.5f;
    float x0 = cx - hx, x1 = cx + hx, z0 = cz - hz, z1 = cz + hz;
    float y0 = by, y1 = by + sy;
    Vtx *v = (Vtx *)sceGuGetMemory(30 * sizeof(Vtx));
    if (!v) return;
    put_quad(v + 0, x0, y1, z0, x1, y1, z0, x1, y1, z1, x0, y1, z1, shade(c, 1.00f));  // arriba
    put_quad(v + 6, x0, y0, z1, x1, y0, z1, x1, y1, z1, x0, y1, z1, shade(c, 0.80f));  // frente
    put_quad(v + 12, x0, y0, z0, x1, y0, z0, x1, y1, z0, x0, y1, z0, shade(c, 0.80f)); // atras
    put_quad(v + 18, x0, y0, z0, x0, y0, z1, x0, y1, z1, x0, y1, z0, shade(c, 0.65f)); // izquierda
    put_quad(v + 24, x1, y0, z0, x1, y0, z1, x1, y1, z1, x1, y1, z0, shade(c, 0.65f)); // derecha
    sceGumDrawArray(GU_TRIANGLES, VTX_FLAGS, 30, 0, v);
}

/* ---------- Mundo infinito generado por formulas ---------- */
#define CELL 24.0f
#define TILE 8.0f

static unsigned hash2(int a, int b) {
    unsigned h = ((unsigned)a * 73856093u) ^ ((unsigned)b * 19349663u);
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}

static int is_road_cell(int ix, int iz) {
    return ((((ix % 4) + 4) % 4) == 0) || ((((iz % 4) + 4) % 4) == 0);
}

typedef struct {
    float cx, cz, w, d, h;
    unsigned color;
} Bld;

static int get_building(int ix, int iz, Bld *b) {
    static const unsigned pal[6] = {
        RGB(200, 90, 80), RGB(220, 200, 120), RGB(110, 150, 200),
        RGB(170, 170, 180), RGB(150, 110, 170), RGB(230, 230, 225)};
    if (is_road_cell(ix, iz)) return 0;
    unsigned h = hash2(ix, iz);
    if (h % 100 < 25) return 0;
    b->cx = ((float)ix + 0.5f) * CELL;
    b->cz = ((float)iz + 0.5f) * CELL;
    b->w = 10.0f + (float)((h >> 8) % 6);
    b->d = 10.0f + (float)((h >> 12) % 6);
    b->h = 6.0f + (float)((h >> 16) % 28);
    b->color = pal[(h >> 24) % 6];
    return 1;
}

static void collide(float *px, float *pz, float r) {
    int cix = (int)floorf(*px / CELL);
    int ciz = (int)floorf(*pz / CELL);
    for (int ix = cix - 1; ix <= cix + 1; ix++) {
        for (int iz = ciz - 1; iz <= ciz + 1; iz++) {
            Bld b;
            if (!get_building(ix, iz, &b)) continue;
            float minx = b.cx - b.w * 0.5f, maxx = b.cx + b.w * 0.5f;
            float minz = b.cz - b.d * 0.5f, maxz = b.cz + b.d * 0.5f;
            float qx = clampf(*px, minx, maxx);
            float qz = clampf(*pz, minz, maxz);
            float dx = *px - qx, dz = *pz - qz;
            float d2 = dx * dx + dz * dz;
            if (d2 >= r * r) continue;
            if (d2 > 0.000001f) {
                float d = sqrtf(d2);
                *px = qx + dx / d * r;
                *pz = qz + dz / d * r;
            } else {
                // Dentro del edificio: sacar por el borde mas cercano
                float l = *px - minx, rr = maxx - *px, t = *pz - minz, bb = maxz - *pz;
                float m = l;
                int side = 0;
                if (rr < m) { m = rr; side = 1; }
                if (t < m) { m = t; side = 2; }
                if (bb < m) { m = bb; side = 3; }
                if (side == 0) *px = minx - r;
                else if (side == 1) *px = maxx + r;
                else if (side == 2) *pz = minz - r;
                else *pz = maxz + r;
            }
        }
    }
}

static void draw_ground(float px, float pz) {
    const int N = 19; // 19 x 19 losetas alrededor del jugador
    int tx0 = (int)floorf(px / TILE) - N / 2;
    int tz0 = (int)floorf(pz / TILE) - N / 2;
    Vtx *v = (Vtx *)sceGuGetMemory((unsigned)(N * N * 6) * sizeof(Vtx));
    if (!v) return;
    int k = 0;
    for (int i = 0; i < N; i++) {
        for (int j = 0; j < N; j++) {
            int tx = tx0 + i, tz = tz0 + j;
            float x = (float)tx * TILE, z = (float)tz * TILE;
            int ix = (int)floorf(x / CELL), iz = (int)floorf(z / CELL);
            int alt = (tx + tz) & 1;
            unsigned c;
            if (is_road_cell(ix, iz)) c = alt ? RGB(78, 78, 84) : RGB(70, 70, 76);
            else c = alt ? RGB(60, 140, 70) : RGB(54, 130, 64);
            put_quad(v + k, x, 0, z, x + TILE, 0, z, x + TILE, 0, z + TILE, x, 0, z + TILE, c);
            k += 6;
        }
    }
    sceGumDrawArray(GU_TRIANGLES, VTX_FLAGS, (unsigned)k, 0, v);
}

static void draw_buildings(float px, float pz) {
    int cix = (int)floorf(px / CELL);
    int ciz = (int)floorf(pz / CELL);
    for (int ix = cix - 5; ix <= cix + 5; ix++) {
        for (int iz = ciz - 5; iz <= ciz + 5; iz++) {
            Bld b;
            if (!get_building(ix, iz, &b)) continue;
            draw_box(b.cx, 0.0f, b.cz, b.w, b.h, b.d, b.color);
        }
    }
}

/* ---------- Programa principal ---------- */
static void init_gu(void) {
    sceGuInit();
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)0, BUF_W);
    sceGuDispBuffer(SCR_W, SCR_H, (void *)0x88000, BUF_W);
    sceGuDepthBuffer((void *)0x110000, BUF_W);
    sceGuOffset(2048 - (SCR_W / 2), 2048 - (SCR_H / 2));
    sceGuViewport(2048, 2048, SCR_W, SCR_H);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, SCR_W, SCR_H);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDisable(GU_CULL_FACE);
    sceGuShadeModel(GU_FLAT);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}

int main(void) {
    setup_callbacks();

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    init_gu();

    float px = 12.0f, py = 0.0f, pz = 12.0f, vy = 0.0f;
    float yaw = 0.0f, face = 0.0f;
    const float dt = 1.0f / 60.0f;

    SceCtrlData pad;
    memset(&pad, 0, sizeof(pad));

    for (;;) {
        sceCtrlPeekBufferPositive(&pad, 1);

        /* Entrada: stick analogico y cruceta */
        float ax = ((float)pad.Lx - 128.0f) / 128.0f;
        float ay = ((float)pad.Ly - 128.0f) / 128.0f;
        if (fabsf(ax) < 0.2f) ax = 0.0f;
        if (fabsf(ay) < 0.2f) ay = 0.0f;
        if (pad.Buttons & PSP_CTRL_LEFT) ax -= 1.0f;
        if (pad.Buttons & PSP_CTRL_RIGHT) ax += 1.0f;
        if (pad.Buttons & PSP_CTRL_UP) ay -= 1.0f;
        if (pad.Buttons & PSP_CTRL_DOWN) ay += 1.0f;
        ax = clampf(ax, -1.0f, 1.0f);
        ay = clampf(ay, -1.0f, 1.0f);

        /* Camara: L/R giran, cuadrado/circulo tambien */
        if ((pad.Buttons & PSP_CTRL_LTRIGGER) || (pad.Buttons & PSP_CTRL_SQUARE)) yaw += 2.2f * dt;
        if ((pad.Buttons & PSP_CTRL_RTRIGGER) || (pad.Buttons & PSP_CTRL_CIRCLE)) yaw -= 2.2f * dt;

        /* Movimiento relativo a la camara */
        float fx = sinf(yaw), fz = cosf(yaw);
        float rx = -fz, rz = fx;
        float mx = rx * ax + fx * (-ay);
        float mz = rz * ax + fz * (-ay);
        float len = sqrtf(mx * mx + mz * mz);
        if (len > 1.0f) { mx /= len; mz /= len; }
        if (len > 0.05f) face = atan2f(mx, mz);
        px += mx * 14.0f * dt;
        pz += mz * 14.0f * dt;
        collide(&px, &pz, 1.0f);

        /* Salto con X */
        if ((pad.Buttons & PSP_CTRL_CROSS) && py <= 0.0f) vy = 9.0f;
        vy -= 25.0f * dt;
        py += vy * dt;
        if (py < 0.0f) { py = 0.0f; vy = 0.0f; }

        /* Dibujo */
        sceGuStart(GU_DIRECT, list);
        sceGuClearColor(RGB(135, 206, 235));
        sceGuClearDepth(0);
        sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);

        sceGumMatrixMode(GU_PROJECTION);
        sceGumLoadIdentity();
        sceGumPerspective(70.0f, 16.0f / 9.0f, 0.5f, 200.0f);

        ScePspFVector3 eye = {px - fx * 10.0f, py + 6.0f, pz - fz * 10.0f};
        ScePspFVector3 center = {px, py + 2.0f, pz};
        ScePspFVector3 up = {0.0f, 1.0f, 0.0f};
        sceGumMatrixMode(GU_VIEW);
        sceGumLoadIdentity();
        sceGumLookAt(&eye, &center, &up);

        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();

        draw_ground(px, pz);
        draw_buildings(px, pz);

        /* Jugador: cuerpo, cabeza y "nariz" que marca hacia donde mira */
        draw_box(px, py, pz, 1.6f, 2.2f, 1.6f, RGB(235, 130, 40));
        draw_box(px, py + 2.2f, pz, 1.2f, 1.2f, 1.2f, RGB(240, 205, 170));
        draw_box(px + sinf(face) * 0.9f, py + 2.5f, pz + cosf(face) * 0.9f, 0.4f, 0.4f, 0.4f, RGB(40, 40, 40));

        sceGuFinish();
        sceGuSync(0, 0);
        sceDisplayWaitVblankStart();
        sceGuSwapBuffers();
    }

    return 0;
}
