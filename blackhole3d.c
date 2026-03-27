/*
 * ╔══════════════════════════════════════════════════════════════╗
 * ║         BLACK HOLE ACCRETION DISK — N-BODY SIMULATION        ║
 * ║                                                              ║
 * ║  Physics:                                                    ║
 * ║  · Plummer-softened Newtonian gravity (stable orbits)        ║
 * ║  · Correct circular orbital velocity per force law           ║
 * ║  · Tiny radiative drag → realistic slow inspiral             ║
 * ║  · Polar relativistic jets                                   ║
 * ║                                                              ║
 * ║  Visuals:                                                    ║
 * ║  · Blackbody temperature colouring (hot inner / cool outer)  ║
 * ║  · Relativistic Doppler shift (approaching=blue, away=red)   ║
 * ║  · Additive blending  → natural glow/bloom                   ║
 * ║  · Photon-sphere violet rings, inner accretion glow          ║
 * ║  · Procedural star-field on encompassing sphere              ║
 * ║  · Variable point sizes (inner disk = larger/brighter)       ║
 * ║                                                              ║
 * ║  Controls: WASD = fly  |  Mouse = look  |  Space/Ctrl = up  ║
 * ║            Arrow ↑/↓  = add / remove particles               ║
 * ║            ESC = quit                                        ║
 * ╚══════════════════════════════════════════════════════════════╝
 *
 *  Compile (MinGW):
 *  gcc blackhole3d.c -o blackhole3d -lmingw32 -lSDL2main -lSDL2
 *      -lopengl32 -lglu32 -lm
 */

#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>
#include <GL/gl.h>
#include <GL/glu.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>

/* ── Window ──────────────────────────────────────────────── */
#define W 1280
#define H  720

/* ── Simulation constants ────────────────────────────────── */
#define MAX_PARTS  100000000
#define N_DISK      5000     /* accretion-disk particles       */
#define N_JET        600     /* polar-jet particles            */

#define BH_MASS    6000.0f
#define G_CONST       1.0f
#define EV_HOR       14.0f   /* event-horizon radius           */
#define DISK_IN      20.0f   /* inner disk edge                */
#define DISK_OUT    220.0f   /* outer disk edge                */
#define OUTER_LIM   500.0f   /* respawn boundary               */
#define SOFT_SQ      50.0f   /* Plummer softening epsilon^2    */
#define DT            0.016f /* integration time-step          */

#define N_STARS     3000

/* ── Particle types ──────────────────────────────────────── */
#define DISK 0
#define JET  1

typedef struct {
    float x, y, z;
    float vx, vy, vz;
    float cr, cg, cb;
    float life, maxl;
    int   type;
} Particle;

typedef struct { float x, y, z, br; } Star;

/* ── Globals ─────────────────────────────────────────────── */
static Particle P[MAX_PARTS];
static Star     S[N_STARS];
static int      ndisk = N_DISK;
static int      njet  = N_JET;
static int      ntot;

static float camX = 0, camY = 80, camZ = 310;
static float yaw = 0, pitch = -0.25f, spd = 0.55f;

/* ── Helpers ─────────────────────────────────────────────── */
static float rf(float a, float b) {
    return a + (b - a) * ((float)rand() / RAND_MAX);
}

/*
 * Blackbody colour approximation.
 * t in [0,1]:  0 = cool outer disk (deep red)
 *              1 = hot inner disk (blue-white)
 */
static void bb(float t, float *r, float *g, float *b) {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    if (t < 0.33f) {
        float f = t / 0.33f;
        *r = 0.70f + 0.30f * f;
        *g = 0.10f + 0.25f * f;
        *b = 0.00f;
    } else if (t < 0.66f) {
        float f = (t - 0.33f) / 0.33f;
        *r = 1.00f;
        *g = 0.35f + 0.45f * f;
        *b = 0.00f + 0.50f * f;
    } else {
        float f = (t - 0.66f) / 0.34f;
        *r = 1.00f - 0.10f * f;
        *g = 0.80f + 0.20f * f;
        *b = 0.50f + 0.50f * f;
    }
}

/*
 * Circular orbital speed consistent with Plummer-softened gravity:
 *
 *   a = G*M * r / (r^2 + eps^2)^(3/2)
 *
 * Centripetal balance:  v^2/r = a
 *   => v_circ = sqrt( G*M * r^2 / (r^2 + eps^2)^(3/2) )
 */
static float vc(float r) {
    float d = sqrtf(r * r + SOFT_SQ);
    return sqrtf(G_CONST * BH_MASS * r * r / (d * d * d));
}

/* ── Particle initialisation ─────────────────────────────── */
static void new_disk(Particle *p) {
    float angle = rf(0.0f, 2.0f * (float)M_PI);

    /*
     * Radial PDF: p(x) proportional to 2*(1-x), concentrated near
     * the inner edge — matching real accretion-disk density profiles.
     * Inverse CDF: x = 1 - sqrt(1 - u)
     */
    float u    = rf(0.0f, 1.0f);
    float frac = 1.0f - sqrtf(1.0f - u);
    float dist = DISK_IN + (DISK_OUT - DISK_IN) * frac;

    p->x = cosf(angle) * dist;
    p->y = rf(-1.0f, 1.0f) * (dist / DISK_OUT) * 4.0f; /* thin flat disk */
    p->z = sinf(angle) * dist;

    /* Slightly eccentric orbits (+-7%) for visual richness */
    float v = vc(dist) * rf(0.93f, 1.07f);
    p->vx = -sinf(angle) * v;
    p->vy =  rf(-0.015f, 0.015f) * v;
    p->vz =  cosf(angle) * v;

    /* Temperature colour: hotter near the event horizon */
    float nr = (dist - DISK_IN) / (DISK_OUT - DISK_IN);
    float t  = 1.0f - powf(nr, 0.4f);
    bb(t, &p->cr, &p->cg, &p->cb);

    p->type = DISK;
    p->life = p->maxl = 1.0f;
}

static void new_jet(Particle *p, int dir) {
    float angle = rf(0.0f, 2.0f * (float)M_PI);
    float rad   = rf(0.0f, EV_HOR * 0.35f);
    p->x = cosf(angle) * rad;
    p->z = sinf(angle) * rad;
    p->y = dir * (EV_HOR + 1.0f);

    float sp = rf(12.0f, 20.0f);
    p->vx = cosf(angle) * rf(0.0f, 0.4f);
    p->vy = dir * sp;
    p->vz = sinf(angle) * rf(0.0f, 0.4f);

    /* Jets: blue-white plasma */
    p->cr = rf(0.3f, 0.6f);
    p->cg = rf(0.6f, 0.9f);
    p->cb = 1.0f;

    p->type = JET;
    p->maxl = rf(80.0f, 160.0f);
    p->life = rf(0.0f, p->maxl);   /* stagger phases at startup */
}

static void init_all(void) {
    ntot = ndisk + njet;
    if (ntot > MAX_PARTS) ntot = MAX_PARTS;
    for (int i = 0; i < ndisk; i++)
        new_disk(&P[i]);
    for (int i = ndisk; i < ntot; i++)
        new_jet(&P[i], ((i - ndisk) % 2) ? -1 : 1);
}

static void init_stars(void) {
    for (int i = 0; i < N_STARS; i++) {
        float th = rf(0.0f, 2.0f * (float)M_PI);
        float ph = acosf(rf(-1.0f, 1.0f));
        float r  = rf(750.0f, 950.0f);
        S[i].x  = r * sinf(ph) * cosf(th);
        S[i].y  = r * cosf(ph);
        S[i].z  = r * sinf(ph) * sinf(th);
        S[i].br = rf(0.3f, 1.0f);
    }
}

/* ── Physics update ──────────────────────────────────────── */
static void step_particle(Particle *p) {

    if (p->type == JET) {
        p->x += p->vx * DT;
        p->y += p->vy * DT;
        p->z += p->vz * DT;
        p->life -= 1.0f;
        if (p->life <= 0.0f)
            new_jet(p, (p->y >= 0.0f) ? 1 : -1);
        return;
    }

    /* Plummer gravity: a = G*M * pos_toward_BH / (r^2+eps^2)^(3/2) */
    float r2 = p->x*p->x + p->y*p->y + p->z*p->z;
    float d  = sqrtf(r2 + SOFT_SQ);
    float sc = G_CONST * BH_MASS / (d * d * d);

    p->vx += -p->x * sc * DT;
    p->vy += -p->y * sc * DT;
    p->vz += -p->z * sc * DT;

    /*
     * Tiny radiative drag — models angular-momentum dissipation via
     * magnetorotational instability. Produces the realistic slow
     * inward spiral that ends when the particle crosses the horizon.
     */
    p->vx *= 0.99996f;
    p->vy *= 0.99996f;
    p->vz *= 0.99996f;

    p->x += p->vx * DT;
    p->y += p->vy * DT;
    p->z += p->vz * DT;

    float rr = sqrtf(p->x*p->x + p->y*p->y + p->z*p->z);
    if (rr < EV_HOR || rr > OUTER_LIM)
        new_disk(p);
}

/* ── Rendering ───────────────────────────────────────────── */
static void draw_stars(void) {
    glPointSize(1.5f);
    glBegin(GL_POINTS);
    for (int i = 0; i < N_STARS; i++) {
        float b = S[i].br;
        glColor4f(b, b, b * 0.9f + 0.1f, b);
        glVertex3f(S[i].x, S[i].y, S[i].z);
    }
    glEnd();
}

static void draw_ring(float rad, float cr, float cg, float cb,
                      float al, int seg) {
    glBegin(GL_LINE_LOOP);
    for (int i = 0; i < seg; i++) {
        float a = (float)i / seg * 2.0f * (float)M_PI;
        glColor4f(cr, cg, cb, al);
        glVertex3f(cosf(a) * rad, 0.0f, sinf(a) * rad);
    }
    glEnd();
}

static void draw_bh(void) {

    /* Solid black sphere — the event horizon itself */
    glDisable(GL_BLEND);
    glColor3f(0.0f, 0.0f, 0.0f);
    GLUquadric *q = gluNewQuadric();
    glPushMatrix();
    gluSphere(q, EV_HOR, 64, 64);
    glPopMatrix();
    gluDeleteQuadric(q);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);

    /*
     * Photon sphere: for a Schwarzschild BH, the unstable
     * photon orbit sits at r = 1.5 * r_s (EV_HOR here).
     * Rendered as violet glow rings of decreasing intensity.
     */
    float ph = EV_HOR * 1.5f;
    glLineWidth(2.5f); draw_ring(ph,          0.70f, 0.30f, 1.0f, 0.55f, 128);
    glLineWidth(1.5f); draw_ring(ph * 1.12f,  0.50f, 0.20f, 0.8f, 0.28f, 128);
    glLineWidth(1.0f); draw_ring(ph * 1.32f,  0.30f, 0.10f, 0.6f, 0.12f, 128);
    glLineWidth(1.0f);

    /*
     * Innermost accretion glow — gradient triangle strip from
     * near-ISCO outward, orange-white.
     */
    int seg = 128;
    glBegin(GL_TRIANGLE_STRIP);
    for (int i = 0; i <= seg; i++) {
        float a  = (float)i / seg * 2.0f * (float)M_PI;
        float cx = cosf(a), cz = sinf(a);
        glColor4f(1.0f, 0.80f, 0.20f, 0.00f);
        glVertex3f(cx * DISK_IN * 3.5f, 0.0f, cz * DISK_IN * 3.5f);
        glColor4f(1.0f, 0.95f, 0.60f, 0.55f);
        glVertex3f(cx * DISK_IN * 1.2f, 0.0f, cz * DISK_IN * 1.2f);
    }
    glEnd();
}

/*
 * Batched draw in 3 passes (large / medium / small point size)
 * to minimise glPointSize state changes.
 *
 * fx,fy,fz = camera forward unit vector — used for Doppler shift.
 */
static void draw_particles(float fx, float fy, float fz) {
    float sizes[3]  = { 2.5f, 2.0f, 1.5f };
    float limits[2] = { DISK_IN * 2.5f, DISK_IN * 5.0f };

    for (int sz = 0; sz < 3; sz++) {
        glPointSize(sizes[sz]);
        glBegin(GL_POINTS);

        for (int i = 0; i < ntot; i++) {
            Particle *p = &P[i];

            /* ── Jet ─────────────────────────────────────── */
            if (p->type == JET) {
                if (sz != 2) continue;
                float fade = p->life / p->maxl;
                glColor4f(p->cr, p->cg, p->cb, fade * 0.85f);
                glVertex3f(p->x, p->y, p->z);
                continue;
            }

            /* ── Disk ────────────────────────────────────── */
            float dist = sqrtf(p->x*p->x + p->y*p->y + p->z*p->z);
            int cat = (dist < limits[0]) ? 0 : (dist < limits[1]) ? 1 : 2;
            if (cat != sz) continue;

            /* Blackbody temperature colour from orbital radius */
            float nr = fmaxf(0.0f, (dist - DISK_IN) / (DISK_OUT - DISK_IN));
            float t  = 1.0f - powf(nr, 0.4f);
            float r, g, b;
            bb(t, &r, &g, &b);

            /*
             * Relativistic Doppler shift:
             *   dop > 0  particle receding  => redshift  (more red, less blue)
             *   dop < 0  particle approaching => blueshift (less red, more blue)
             *
             * This naturally creates the classic asymmetric red/blue
             * colouring seen in real accretion-disk images (e.g. M87*).
             */
            float sp = sqrtf(p->vx*p->vx + p->vy*p->vy + p->vz*p->vz);
            if (sp > 1e-4f) {
                float dop = (p->vx*fx + p->vy*fy + p->vz*fz) / sp;
                r = fmaxf(0.0f, fminf(1.0f, r + dop * 0.30f));
                b = fmaxf(0.0f, fminf(1.0f, b - dop * 0.30f));
            }

            glColor4f(r, g, b, 0.65f + t * 0.35f);
            glVertex3f(p->x, p->y, p->z);
        }

        glEnd();
    }
}

/* ── Main ────────────────────────────────────────────────── */
int main(void) {
    srand((unsigned)time(NULL));

    SDL_Init(SDL_INIT_VIDEO);
    SDL_Window *win = SDL_CreateWindow(
        "Black Hole Accretion Disk Simulation",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        W, H, SDL_WINDOW_OPENGL);
    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    SDL_SetRelativeMouseMode(SDL_TRUE);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_POINT_SMOOTH);
    glHint(GL_POINT_SMOOTH_HINT, GL_NICEST);
    glEnable(GL_LINE_SMOOTH);
    glHint(GL_LINE_SMOOTH_HINT,  GL_NICEST);

    glMatrixMode(GL_PROJECTION);
    gluPerspective(60.0, (double)W / H, 0.5, 2000.0);

    init_all();
    init_stars();

    int run = 1;
    SDL_Event ev;
    const Uint8 *keys;

    while (run) {

        /* Events */
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) run = 0;
            if (ev.type == SDL_KEYDOWN) {
                if (ev.key.keysym.sym == SDLK_ESCAPE) run = 0;
                if (ev.key.keysym.sym == SDLK_UP   && ndisk < MAX_PARTS - njet)
                    { ndisk += 300; init_all(); }
                if (ev.key.keysym.sym == SDLK_DOWN && ndisk > 300)
                    { ndisk -= 300; init_all(); }
            }
            if (ev.type == SDL_MOUSEMOTION) {
                yaw   += ev.motion.xrel * 0.002f;
                pitch -= ev.motion.yrel * 0.002f;
                if (pitch >  1.5f) pitch =  1.5f;
                if (pitch < -1.5f) pitch = -1.5f;
            }
        }

        /* Camera */
        keys = SDL_GetKeyboardState(NULL);
        float fx =  cosf(pitch) * sinf(yaw);
        float fy =  sinf(pitch);
        float fz = -cosf(pitch) * cosf(yaw);
        float rx =  sinf(yaw - (float)M_PI / 2);
        float rz = -cosf(yaw - (float)M_PI / 2);

        if (keys[SDL_SCANCODE_W]) { camX+=fx*spd; camY+=fy*spd; camZ+=fz*spd; }
        if (keys[SDL_SCANCODE_S]) { camX-=fx*spd; camY-=fy*spd; camZ-=fz*spd; }
        if (keys[SDL_SCANCODE_A]) { camX+=rx*spd; camZ+=rz*spd; }
        if (keys[SDL_SCANCODE_D]) { camX-=rx*spd; camZ-=rz*spd; }
        if (keys[SDL_SCANCODE_SPACE])  camY += spd;
        if (keys[SDL_SCANCODE_LCTRL]) camY -= spd;

        /* Physics */
        for (int i = 0; i < ntot; i++)
            step_particle(&P[i]);

        /* Render */
        glClearColor(0.0f, 0.0f, 0.012f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        gluLookAt(camX, camY, camZ,
                  camX + fx, camY + fy, camZ + fz,
                  0.0, 1.0, 0.0);

        /* 1 — Stars (additive blend, no depth write) */
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        draw_stars();
        glDepthMask(GL_TRUE);

        /* 2 — Black hole + photon sphere + inner glow */
        draw_bh();

        /* 3 — Disk particles + jets (additive = natural bloom/glow) */
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        draw_particles(fx, fy, fz);

        glDisable(GL_BLEND);
        SDL_GL_SwapWindow(win);
    }

    SDL_Quit();
    return 0;
}
