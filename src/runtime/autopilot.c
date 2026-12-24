/* Test autopilot (autopilot.h) for unattended races. It remembers the way an opponent takes, with its
 * speed, and drives the player's car along it: so it needs a race with at least one opponent. */
#include "autopilot.h"
#include "rt.h"
#include "plat.h"
#include <math.h>
#include <stdlib.h>

#define CAR(i) LD32(0x5E8E2Cu + 4u * (uint32_t)(i))     /* the cars; 0 is the player's on this machine */
#define NCARS 0x658080u
enum { CAR_POS = 0x1DC, CAR_RIGHT = 0x364, CAR_AHEAD = 0x37C };     /* a wheel's place; the car's axes */

typedef struct { float x, z, v; } Point;
#define MAX_WAY 20000
static Point way[MAX_WAY];
static int nway, at, guide;
static uint32_t t_last;
static float v_guide, v_own, gx, gz, ox, oz, way_d;
static float steer, pedal;
static uint32_t stuck_ms, back_until;

int autopilot_carlog_on;
uint32_t autopilot_hitch_ms;

static int car_ok(uint32_t p) { return p > 0x10000u && p < (190u << 20); }

/* once a step: the speeds, the guide's way and the player's controls; 0 without a race */
static int step(void) {
    uint32_t now = rt_guest_ms(), me, g, dt = now - t_last;
    float x, z, rx, rz, fx, fz, d, best = 1e30f, look, tx, tz, side, front, want;
    int i, k;
    if (!rt_race_display || LD32(NCARS) < 2 || LD32(NCARS) > 8 || !car_ok(me = CAR(0)) || !car_ok(g = CAR(guide ? guide : 1))) {
        nway = at = guide = 0; way_d = 0;
        return 0;
    }
    if (dt < 30) return 1;
    t_last = now;
    x = LDF32(me + CAR_POS); z = LDF32(me + CAR_POS + 8);
    if (!guide) { guide = 1; gx = LDF32(g + CAR_POS); gz = LDF32(g + CAR_POS + 8); ox = x; oz = z; nway = at = 0; return 1; }
    if (dt < 1000) {
        float a = LDF32(g + CAR_POS), b = LDF32(g + CAR_POS + 8), s = hypotf(a - gx, b - gz);
        v_guide += (s * 1000.0f / (float)dt - v_guide) * 0.3f;
        way_d += s;
        if ((!nway || way_d >= 3.0f) && nway < MAX_WAY) { way[nway].x = a; way[nway].z = b; way[nway++].v = v_guide; way_d = 0; }
        gx = a; gz = b;
        v_own += (hypotf(x - ox, z - oz) * 1000.0f / (float)dt - v_own) * 0.3f;
    }
    ox = x; oz = z;
    for (i = at; i < nway && i < at + 60; i++) {        /* the nearest point of the way, forward only */
        d = hypotf(way[i].x - x, way[i].z - z);
        if (d < best) { best = d; k = i; }
    }
    if (best == 1e30f) { steer = 0; pedal = 1; return 1; }
    at = k;
    look = 7.0f + 0.45f * v_own;
    for (i = at; i < nway - 1 && hypotf(way[i].x - x, way[i].z - z) < look; i++) ;
    tx = way[i].x - x; tz = way[i].z - z;
    rx = LDF32(me + CAR_RIGHT); rz = LDF32(me + CAR_RIGHT + 8); fx = LDF32(me + CAR_AHEAD); fz = LDF32(me + CAR_AHEAD + 8);
    side = tx * rx + tz * rz; front = tx * fx + tz * fz;
    steer = atan2f(side, front) * 2.2f;
    steer = steer > 1 ? 1 : steer < -1 ? -1 : steer;
    want = way[at + 8 < nway ? at + 8 : nway - 1].v;
    if (want < 8) want = 8;
    pedal = v_own < want ? 1.0f : v_own > want + 4 ? -0.7f : 0.0f;
    if (best > 12 && v_own > 15) pedal = -0.5f;         /* off the way */
    if (v_own < 2.0f && now - back_until > 3000u) {     /* stuck against something: back off with the other lock */
        if (!stuck_ms) stuck_ms = now;
        else if (now - stuck_ms > 1500u) { back_until = now + 1800u; stuck_ms = 0; }
    } else stuck_ms = 0;
    if ((int32_t)(back_until - now) > 0) { steer = -steer; pedal = -1.0f; }
    return 1;
}

int autopilot_drive(InputPad *pad) {
    if (!step()) return 0;
    pad->lx = (int16_t)(steer * 32767);
    pad->r2 = (uint8_t)(pedal > 0 ? pedal * 255 : 0);
    pad->l2 = (uint8_t)(pedal < 0 ? -pedal * 255 : 0);
    return 1;
}

/* car n's place on the ground (NFS5_PACELOG); left alone when there is no such car */
void autopilot_car_pos(int n, float *xz) {
    uint32_t a = CAR(n);
    if (car_ok(a)) { xz[0] = LDF32(a + CAR_POS); xz[1] = LDF32(a + CAR_POS + 8); }
}

void autopilot_carlog(void) {
    static uint32_t t;
    uint32_t now = rt_guest_ms(), me;
    if (!autopilot_carlog_on) autopilot_carlog_on = getenv("NFS5_CARLOG") ? 1 : -1;
    if (autopilot_carlog_on < 0 || now - t < 1000 || !rt_race_display || !car_ok(me = CAR(0))) return;
    t = now;
    rt_log("car: %.1f %.1f, speed %.1f, way %d of %d, steer %.2f, pedal %.1f; controls %08x", LDF32(me + CAR_POS), LDF32(me + CAR_POS + 8),
           v_own, at, nway, steer, pedal, LD32(0x5E99DCu));
}
