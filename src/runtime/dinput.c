/* DirectInput 5 for the game: DirectInputCreateA and the IDirectInputA, IDirectInputDevice2A and
 * IDirectInputEffect COM objects, built in guest memory with host-function vtables.
 *
 * Devices: the system keyboard, and one joystick that is the console pad (on PC an SDL game
 * controller). The joystick reports force feedback; the game's effects (constant forces, periodic
 * vibrations) are mixed into the pad's two rumble motors. Layouts follow the DirectX 5 SDK.
 * The game's default joystick setup steers with X and drives with Y (forward = gas), as on a 1999
 * stick; on the pad Y therefore carries the triggers (R2 gas, L2 brake), and the left stick only
 * steers. Z and Rz report L2 and R2 alone for anyone remapping in the game's options. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input.h"
#include "plat.h"
#include "rt.h"

#define DI_OK 0u
#define S_FALSE_ 1u
#define DI_BUFFEROVERFLOW 1u
#define E_NOINTERFACE_ 0x80004002u
#define E_NOTIMPL_ 0x80004001u
#define DIERR_INVALIDPARAM 0x80070057u
#define DIERR_NOTACQUIRED 0x8007000Cu
#define DIERR_DEVICENOTREG 0x80040154u
#define DIERR_NOTFOUND 0x80070002u

#define DIDFT_RELAXIS 0x01u
#define DIDFT_ABSAXIS 0x02u
#define DIDFT_PSHBUTTON 0x04u
#define DIDFT_POV 0x10u
#define DIDFT_ANYINSTANCE 0x00FFFF00u
#define DIDFT_FFACTUATOR 0x01000000u
#define DIDFT_FFEFFECTTRIGGER 0x02000000u
#define INSTANCE(t) (((t) >> 8) & 0xFFFFu)
#define MAKEINSTANCE(n) ((uint32_t)(n) << 8)

/* GUIDs, as the 16 bytes stored in memory */
typedef struct Guid { uint32_t d1; uint16_t d2, d3; uint8_t d4[8]; } Guid;
#define BF 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00
static const Guid G_SysKeyboard = {0x6F1D2B61, 0xD5A0, 0x11CF, {BF}};
static const Guid G_SysMouse = {0x6F1D2B60, 0xD5A0, 0x11CF, {BF}};
static const Guid G_Joystick = {0x6F1D2B70, 0xD5A0, 0x11CF, {BF}};
static const Guid G_XAxis = {0xA36D02E0, 0xC9F3, 0x11CF, {BF}};
static const Guid G_YAxis = {0xA36D02E1, 0xC9F3, 0x11CF, {BF}};
static const Guid G_ZAxis = {0xA36D02E2, 0xC9F3, 0x11CF, {BF}};
static const Guid G_RxAxis = {0xA36D02F4, 0xC9F3, 0x11CF, {BF}};
static const Guid G_RyAxis = {0xA36D02F5, 0xC9F3, 0x11CF, {BF}};
static const Guid G_RzAxis = {0xA36D02E3, 0xC9F3, 0x11CF, {BF}};
static const Guid G_Button = {0xA36D02F0, 0xC9F3, 0x11CF, {BF}};
static const Guid G_Key = {0x55728220, 0xD33C, 0x11CF, {BF}};
static const Guid G_POV = {0xA36D02F2, 0xC9F3, 0x11CF, {BF}};
#define FX 0x9A, 0xD0, 0x00, 0xA0, 0xC9, 0xA0, 0x6E, 0x35
static const Guid G_ConstantForce = {0x13541C20, 0x8E33, 0x11D0, {FX}};
static const Guid G_RampForce = {0x13541C21, 0x8E33, 0x11D0, {FX}};
/* the pad's own instance and product GUIDs */
static const Guid G_PadInstance = {0x4E465333, 0x5053, 0x3301, {0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01}};
static const Guid G_PadInstance2 = {0x4E465333, 0x5053, 0x3301, {0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02}};   /* player 2's pad */
static const Guid G_PadProduct = {0x4E465333, 0x5053, 0x3302, {0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02}};

static void put_guid(uint32_t a, const Guid *g) {
    int i;
    ST32(a, g->d1); ST16(a + 4, g->d2); ST16(a + 6, g->d3);
    for (i = 0; i < 8; i++) ST8(a + 8 + (uint32_t)i, g->d4[i]);
}
static int is_guid(uint32_t a, const Guid *g) {
    int i;
    if (!a || LD32(a) != g->d1 || LD16(a + 4) != g->d2 || LD16(a + 6) != g->d3) return 0;
    for (i = 0; i < 8; i++) if (LD8(a + 8 + (uint32_t)i) != g->d4[i]) return 0;
    return 1;
}

static void put_str(uint32_t a, const char *s, uint32_t max) {
    uint32_t n = (uint32_t)strlen(s);
    if (n >= max) n = max - 1;
    memcpy(X86_PTR(a), s, n);
    ST8(a + n, 0);
}

/* ---- device objects --------------------------------------------------------------- */
/* There is always a mouse: the menus are made for one. It stays still where the host has none. */
enum { DEV_KEYBOARD, DEV_PAD, DEV_MOUSE };
enum { O_AXIS, O_BUTTON, O_POV, O_KEY };

typedef struct Obj { const Guid *guid; int kind, index; uint32_t type; const char *name; } Obj;

#define PAD_AXES 6
static const Obj PAD_OBJS[] = {
    {&G_XAxis, O_AXIS, 0, DIDFT_ABSAXIS | MAKEINSTANCE(0) | DIDFT_FFACTUATOR, "Left stick X"},
    {&G_YAxis, O_AXIS, 1, DIDFT_ABSAXIS | MAKEINSTANCE(1) | DIDFT_FFACTUATOR, "Gas / brake (R2 / L2)"},
    {&G_ZAxis, O_AXIS, 2, DIDFT_ABSAXIS | MAKEINSTANCE(2), "L2"},
    {&G_RxAxis, O_AXIS, 3, DIDFT_ABSAXIS | MAKEINSTANCE(3), "Right stick X"},
    {&G_RyAxis, O_AXIS, 4, DIDFT_ABSAXIS | MAKEINSTANCE(4), "Right stick Y"},
    {&G_RzAxis, O_AXIS, 5, DIDFT_ABSAXIS | MAKEINSTANCE(5), "R2"},
    {&G_POV, O_POV, 0, DIDFT_POV | MAKEINSTANCE(0), "Directional buttons"},
};
static const char *BUTTON_NAMES[PAD_COUNT] = {
    "Cross", "Circle", "Square", "Triangle", "L1", "R1", "L2", "R2",
    "Select", "Start", "L3", "R3", "Up", "Down", "Left", "Right",
};
/* The pad button behind each joystick button (A, B, C...). The game binds its actions to button
 * numbers (NFS3's layout; this game's slots: dinput_action_src).
 * In pad order G and H would be L2 and R2, which are also brake and gas (the Vita's L and R), so
 * every press of gas toggled the lights. Configs store button numbers, so this order also fixes
 * configs already saved. Look behind and the other keyboard-only actions get the pad through
 * dinput_action. */
#if defined(__vita__)
/* The Vita brakes with square (input_vita.c makes it the L2 pedal), so the handbrake goes to the rear
 * touch's right half (R1), shift down to cross and reset to the L button, which no longer brakes. */
static const uint8_t SLOT_BUTTON[PAD_COUNT] = {
    PAD_R1, PAD_CIRCLE, PAD_TRIANGLE, PAD_CROSS, PAD_L1, PAD_L2, PAD_DOWN, PAD_UP,
    PAD_SELECT, PAD_START, PAD_L3, PAD_R3, PAD_SQUARE, PAD_R2, PAD_LEFT, PAD_RIGHT,
};
#else
static const uint8_t SLOT_BUTTON[PAD_COUNT] = {
    PAD_CROSS, PAD_CIRCLE, PAD_TRIANGLE, PAD_SQUARE, PAD_L1, PAD_R1, PAD_DOWN, PAD_UP,
    PAD_SELECT, PAD_START, PAD_L3, PAD_R3, PAD_L2, PAD_R2, PAD_LEFT, PAD_RIGHT,
};
#endif
#if defined(__PPU__) || defined(__vita__)
#define PAD_EXTRA 0
#else
#define PAD_EXTRA 16                    /* a wheel's extra buttons (InputPad.ext): joystick buttons 17 to 32 */
#endif
#define N_PAD_OBJS (7 + PAD_COUNT + PAD_EXTRA)
#define N_KEY_OBJS 256
#define N_MOUSE_OBJS 7                  /* X, Y, wheel, four buttons */
#define DIDFT_RELAXIS 0x01u

static Obj obj_of(int kind, int i) {
    Obj o;
    if (kind == DEV_KEYBOARD) {
        o.guid = &G_Key; o.kind = O_KEY; o.index = i; o.type = DIDFT_PSHBUTTON | MAKEINSTANCE(i); o.name = "Key";
        return o;
    }
    if (kind == DEV_MOUSE) {
        static const Guid *const axes[3] = {&G_XAxis, &G_YAxis, &G_ZAxis};
        static const char *const names[N_MOUSE_OBJS] = {"X", "Y", "Wheel", "Button 0", "Button 1", "Button 2", "Button 3"};
        if (i < 3) { o.guid = axes[i]; o.kind = O_AXIS; o.index = i; o.type = DIDFT_RELAXIS | MAKEINSTANCE(i); }
        else { o.guid = &G_Button; o.kind = O_BUTTON; o.index = i - 3; o.type = DIDFT_PSHBUTTON | MAKEINSTANCE(i - 3); }
        o.name = names[i];
        return o;
    }
    if (i < 7) return PAD_OBJS[i];
    if (i >= 7 + PAD_COUNT) {           /* index PAD_COUNT up: extra button */
        o.guid = &G_Button; o.kind = O_BUTTON; o.index = i - 7;
        o.type = DIDFT_PSHBUTTON | MAKEINSTANCE(i - 7); o.name = "Wheel button";
        return o;
    }
    o.guid = &G_Button; o.kind = O_BUTTON; o.index = SLOT_BUTTON[i - 7];
    o.type = DIDFT_PSHBUTTON | MAKEINSTANCE(i - 7) | DIDFT_FFEFFECTTRIGGER;
    o.name = BUTTON_NAMES[o.index];
    return o;
}
static int nobjs(int kind) { return kind == DEV_KEYBOARD ? N_KEY_OBJS : kind == DEV_MOUSE ? N_MOUSE_OBJS : N_PAD_OBJS; }

/* offsets of c_dfDIJoystick, used for DIPH_BYOFFSET before a format is set */
static uint32_t default_ofs(int kind, int i) {
    if (kind == DEV_KEYBOARD) return (uint32_t)i;
    if (kind == DEV_MOUSE) return i < 3 ? 4u * (uint32_t)i : 12u + (uint32_t)(i - 3);   /* c_dfDIMouse */
    if (i < PAD_AXES) return 4u * (uint32_t)i;
    if (i == 6) return 32;
    return 48u + (uint32_t)(i - 7);
}

typedef struct Ev { uint32_t ofs, data, time, seq; } Ev;

#define MAX_FMT 300
typedef struct Dev {
    uint32_t guest;
    int kind, acquired, refs;
    uint32_t data_size, nfmt;
    int fmt_obj[MAX_FMT];               /* object index per format entry, -1 if none */
    uint32_t fmt_ofs[MAX_FMT];
    int32_t rmin[PAD_AXES], rmax[PAD_AXES];
    uint32_t dead[PAD_AXES], sat[PAD_AXES];
    uint32_t buffer_size;
    Ev ev[256];
    uint32_t evhead, evlen, seq;
    int overflow;
    uint32_t last[N_PAD_OBJS];          /* last reported value per pad object */
    int have_last;
    uint32_t ffgain;
    int pad;                            /* pads: 0 the first, 1 the second (player 2 in split screen) */
} Dev;

#define MAX_DEVS 8
static Dev g_devs[MAX_DEVS];
static int g_ndevs;
static uint32_t g_vt_di, g_vt_dev, g_vt_eff;
static uint8_t g_keys[256];
static InputPad g_pads[2];
/* While the game waits for a new control (its controller screen), the pad must not post menu keys and its
 * buttons, D-pad, sticks and triggers must all reach the game; a button whose menu key went out is
 * hidden from the joystick until released (g_menu_held). A control's box (class FEControllerSetupControl)
 * has FIELD_ACTIVE while it waits, seen when it is drawn (setup_draw). */
static uint32_t g_menu_held;            /* pad 1 buttons posted as menu keys, still held */
static uint32_t g_remap_ms;             /* the waiting box last drawn */
static int g_remap_seen;                /* it has been at least once */
static int remap_waiting(void) { return g_remap_seen && plat_ticks_ms() - g_remap_ms < 250u; }
/* the pad's buttons as the joystick reports them: in the menus and the remap prompt without those held
 * for menu keys (in a race cross is also a game button, so only in the prompt there); in the prompt
 * without the triggers' button bits, so a trigger binds its analog axis */
static uint32_t pad_buttons(const Dev *d) {
    int waiting = remap_waiting();
    uint32_t b = g_pads[d->pad].buttons & (d->pad == 0 && (!rt_race_display || waiting) ? ~g_menu_held : ~0u);
    if (waiting) b &= ~((1u << PAD_L2) | (1u << PAD_R2)) | g_pads[d->pad].wheel_lr;
    return b;
}
/* A shifter's lever in gear, or a switch, is a joystick button that stays down: while the game waits for a new
 * control it must not take that one. Every button already down for HELD_MS is left out there, and in all the
 * menus: the game reads the joystick once before its waiting box is first drawn (#11). */
#if PAD_EXTRA
#define HELD_MS 1000u
static uint32_t g_held_ext, g_held_btn;
static uint32_t held_of(uint32_t down, uint32_t *was, uint32_t *since) {
    uint32_t t = plat_ticks_ms(), held = 0;
    int i;
    for (i = 0; i < 32; i++) {
        if (!((down >> i) & 1)) continue;
        if (!((*was >> i) & 1)) since[i] = t;
        else if (t - since[i] >= HELD_MS) held |= 1u << i;
    }
    *was = down;
    return held;
}
static void held_buttons(const InputPad *p) {      /* at every input poll, before ext_buttons adds its own */
    static uint32_t was_ext, was_btn, since_ext[32], since_btn[32];
    g_held_ext = held_of(p->ext, &was_ext, since_ext);
    g_held_btn = held_of(p->buttons, &was_btn, since_btn);
}
#endif
/* A wheel's extra buttons (the paddles, the shifter's gears...) are joystick buttons of their own, so
 * each can be bound; by default some also work as a pad button (the paddles shift as triangle and
 * square do), but not while the game waits for a new control. */
static void ext_buttons(InputPad *p) {
#if PAD_EXTRA
    int i;
    if (!p->ext || remap_waiting()) return;
    for (i = 0; i < PAD_EXTRA; i++)
        if (((p->ext >> i) & 1) && p->ext_pad[i] >= 0) p->buttons |= 1u << p->ext_pad[i];
#else
    (void)p;
#endif
}
#define g_pad g_pads[0]

static Dev *dev_of(uint32_t this_) {
    uint32_t i = LD32(this_ + 4);
    return (i && i <= (uint32_t)g_ndevs && g_devs[i - 1].guest == this_) ? &g_devs[i - 1] : NULL;
}

/* ---- sampling ----------------------------------------------------------------------- */
static int32_t axis_value(Dev *d, int a) {
    /* raw -1..1 (sticks) or 0..1 (triggers) -> deadzone/saturation -> property range */
    float v, mag, dz, sat, lo = (float)d->rmin[a], hi = (float)d->rmax[a];
    int trigger = a == 2 || a == 5;
    const InputPad *p = &g_pads[d->pad];
    /* a joystick's own axis (#22), where it is further out than the pad's; Z and Rz are the joystick's
     * whole axis while the pad's trigger is not pressed. Its axes that rest at one end also count as
     * pedals (gas and brake on Y), but not on Z and Rz where it has those itself: with gas on axis 2 and
     * brake on 5 each pedal moved both, and the Controllers screen bound the two to the same one (nfs4 #8) */
    int own = p->jraw && a < p->jn;
    float j = own ? p->jaxis[a] / 32768.0f : 0.0f;
    if (p->jraw && trigger && (a == 2 ? (own ? p->pad_l2 : p->l2) : (own ? p->pad_r2 : p->r2)) <= 8) {
        trigger = 0;
        v = j;
        goto shaped;
    }
    switch (a) {
    case 0: {   /* steering: the left stick, or in a race the D-pad's left and right (full lock) while
                 * held; in the menus the D-pad stays the arrow keys alone (pump_key_msgs) */
        int race = rt_race_display && !remap_waiting();     /* the pause menu's prompt: the D-pad is the POV */
        int lf = race && ((p->buttons >> PAD_LEFT) & 1), rt = race && ((p->buttons >> PAD_RIGHT) & 1);
        v = lf != rt ? (lf ? -1.0f : 1.0f) : p->lx / 32768.0f;
        break;
    }
    case 1:     /* pedals: R2 pushes up (gas), L2 down (brake). The remap prompt takes the first axis that
                 * moves, and this one moves with either trigger: it reads centred there, so a trigger
                 * pressed in the prompt binds its own axis (Z = L2, Rz = R2, full range from rest) and
                 * gas and brake then work at the same time. With a wheel's separate pedals it also
                 * stays centred in the menus, as in the original, where each pedal moves its own axis
                 * alone (the Dead Zone screen, #11); in a race the default controls drive with it */
        v = remap_waiting() || (p->own_pedals && !rt_race_display) ? 0.0f : (p->l2 - p->r2) / 255.0f;
        break;
    case 2: v = p->l2 / 255.0f; break;
    case 3: v = p->rx / 32768.0f; break;
    case 4: v = p->ry / 32768.0f; break;
    default: v = p->r2 / 255.0f; break;
    }
    if (p->jraw && !trigger && a != 0 && (j < 0 ? -j : j) > (v < 0 ? -v : v)) v = j;
shaped:
    if (!trigger) {
        mag = v < 0 ? -v : v;
        dz = d->dead[a] / 10000.0f;
        sat = d->sat[a] / 10000.0f;
        if (sat <= dz) sat = 1.0f;
        mag = mag <= dz ? 0.0f : mag >= sat ? 1.0f : (mag - dz) / (sat - dz);
        v = v < 0 ? -mag : mag;
        return (int32_t)(lo + (v + 1.0f) * 0.5f * (hi - lo) + 0.5f);
    }
    return (int32_t)(lo + v * (hi - lo) + 0.5f);
}

static uint32_t pov_value(const Dev *d) {
    uint32_t b = pad_buttons(d);
    int up = (b >> PAD_UP) & 1, dn = (b >> PAD_DOWN) & 1, lf = (b >> PAD_LEFT) & 1, rt = (b >> PAD_RIGHT) & 1;
    if (up && rt) return 4500;
    if (rt && dn) return 13500;
    if (dn && lf) return 22500;
    if (lf && up) return 31500;
    if (up) return 0;
    if (rt) return 9000;
    if (dn) return 18000;
    if (lf) return 27000;
    return 0xFFFFFFFFu;
}

static struct { float u, v; int moved; int32_t wheel; uint32_t buttons; int fresh; } g_mouse;
/* The host's button changes on their way to the menus, as the buttons held after each. A read by the
 * game's DirectInput mouse takes them from the host too, and one taken there never became a message:
 * the Controllers page, which reads its devices all the time, then missed some clicks (#7). */
static struct { uint8_t held[16]; unsigned head, n; } g_mouse_msgs;
static int32_t mouse_move(Dev *d, int axis);
static uint32_t obj_value(Dev *d, int i) {
    Obj o = obj_of(d->kind, i);
    if (d->kind == DEV_MOUSE) {
        if (i < 2) return (uint32_t)mouse_move(d, i);
        if (i == 2) { int32_t w = g_mouse.wheel; g_mouse.wheel = 0; return (uint32_t)w; }
        return (g_mouse.buttons >> (i - 3)) & 1 ? 0x80 : 0;
    }
    switch (o.kind) {
    case O_KEY: return g_keys[i] ? 0x80 : 0;
    case O_AXIS: return (uint32_t)axis_value(d, o.index);
    case O_POV: return pov_value(d);
    default:
#if PAD_EXTRA
        if (d->pad == 0 && (!rt_race_display || remap_waiting()) &&
            ((o.index >= PAD_COUNT ? g_held_ext >> (o.index - PAD_COUNT) : g_held_btn >> o.index) & 1)) return 0;
#endif
        if (o.index >= PAD_COUNT) return ((g_pads[d->pad].ext >> (o.index - PAD_COUNT)) & 1) ? 0x80 : 0;
        return ((pad_buttons(d) >> o.index) & 1) ? 0x80 : 0;
    }
}

static void push_ev(Dev *d, uint32_t ofs, uint32_t data) {
    Ev *e;
    if (!d->buffer_size) return;
    if (d->evlen >= d->buffer_size || d->evlen == 256) { d->overflow = 1; return; }
    e = &d->ev[(d->evhead + d->evlen++) & 255];
    e->ofs = ofs; e->data = data; e->time = plat_ticks_ms(); e->seq = ++d->seq;
}

static int fmt_index_of(Dev *d, int obj) {
    uint32_t k;
    for (k = 0; k < d->nfmt; k++) if (d->fmt_obj[k] == obj) return (int)k;
    return -1;
}
static void picture_buttons(InputPad *p);

/* Host key transitions to the game window as WM_KEYDOWN / WM_KEYUP, which is what the front end
 * and the movie player listen to. The pad also drives the menus that way: D-pad = arrows,
 * cross = Enter, circle and start = Esc. These are window messages only, not DirectInput keys, so
 * in a race the pad still steers through the DirectInput joystick alone. In a race circle is a game
 * button (the camera, by default) and posts nothing: Esc there opens the pause menu, which is start's. */
static InputPad g_menu_pad;             /* the pad as pump_key_msgs last read it, for the menu pointer */
static void pump_key_msgs(void) {
    static const struct { int button; uint8_t dik; uint8_t menus_only; } map[] = {
        {PAD_UP, 0xC8, 0}, {PAD_DOWN, 0xD0, 0}, {PAD_LEFT, 0xCB, 0}, {PAD_RIGHT, 0xCD, 0},
        {PAD_CROSS, 0x1C, 0}, {PAD_CIRCLE, 0x01, 1}, {PAD_START, 0x01, 0},
    };
    static uint32_t last, posted;           /* posted: buttons whose key-down went out */
    uint8_t dik, keys[256];
    int down;
    unsigned i;
    InputPad pad;
    while (input_key_msg(&dik, &down)) win_post_key(dik, down);
    input_poll(keys, &pad);
    picture_buttons(&pad);
#if PAD_EXTRA
    held_buttons(&pad);
#endif
    ext_buttons(&pad);
    g_menu_pad = pad;
    if (pad.buttons != last) {
        for (i = 0; i < sizeof map / sizeof map[0]; i++) {
            uint32_t b = 1u << map[i].button;
            if (!((pad.buttons ^ last) & b)) continue;
            if (pad.buttons & b) {
                if (map[i].menus_only && rt_race_display) continue;
                if (remap_waiting()) continue;          /* the prompt takes it as a joystick button */
                win_post_key(map[i].dik, 1);
                posted |= b;
            } else if (posted & b) {
                win_post_key(map[i].dik, 0);
                posted &= ~b;
            }
        }
        last = pad.buttons;
    }
    g_menu_held = posted;
}
/* Text entry. Consoles have no keyboard, so while the game waits for text the system's on-screen keyboard
 * is shown with the text so far, and what it returns replaces it. There are two kinds of field, both found
 * when they are drawn: the draw method's place in their method tables leads here first.
 * - The front end's (class FEInputBox and the two made from it: player names and the like) take characters
 *   from the window's messages. FIELD_FLAGS has FIELD_ACTIVE while one takes the keys, and FIELD_SHOWN leads
 *   to its text part, whose string is at PART_TEXT. It is sent Backspaces and the characters, a few at a time
 *   (the game's list of keys is short, and it takes one a frame), and Enter once it shows the text: that lets
 *   the field go, and selecting it opens the keyboard again. Cancelling the keyboard sends Enter alone.
 *   The first key is lost, and a dialog still flying in takes none, so what did not arrive is sent again.
 * - The name of a saved replay (HTextEntryVisual in HReplaySave) takes one character a frame, the last typed
 *   first: its text is written in place. It is open as long as it is drawn; its buttons do the rest. */
#define FIELD_DRAW 0x3Cu                /* the draw method's place in a front-end method table */
#define FIELD_FLAGS 0x10Cu
#define FIELD_ACTIVE 0x40u
#define FIELD_STORE 0x140u              /* the object that keeps the text */
#define FIELD_SHOWN 0x144u
#define FIELD_HIDDEN 0x154u             /* byte: shown as stars */
#define PART_TEXT 0x3Cu
#define STORE_STRING 0x5B53C8u          /* the store's method table when it is one string (FEStringAccessor) */
#define STORE_MAX 0x18u                 /* that one's maximum length */
#define KEYS_HEAD 0x69E0D8u             /* the game's list of typed keys: empty when the two are equal */
#define KEYS_TAIL 0x69E568u
#define ENTRY_TABLE 0x5B3160u           /* HTextEntryVisual's method table; draw at + 0x18 */
#define ENTRY_TEXT 0x108u
#define ENTRY_LEN 0x148u
#define ENTRY_MAX 0x14Cu
#define REPLAY_SAVE_DRAWS 0x42E2C9u     /* where HReplaySave's call of it returns to */
static uint32_t g_field, g_field_from, g_field_t;       /* the field now open, since when, and when last drawn */

static void field_seen(uint32_t self, int open) {
    uint32_t now = plat_ticks_ms();
    if (open) {
        if (g_field != self || now - g_field_t > 1000) g_field_from = now;
        g_field = self; g_field_t = now;
    } else if (g_field == self) g_field = 0;
}
static void field_draw(Cpu *c) { field_seen(ECX, (LD32(ECX + FIELD_FLAGS) & FIELD_ACTIVE) != 0); x86_icall(c, 0x4CC950u); }
static void field_draw_chat(Cpu *c) { field_seen(ECX, (LD32(ECX + FIELD_FLAGS) & FIELD_ACTIVE) != 0); x86_icall(c, 0x4C33C0u); }
static void setup_draw(Cpu *c) {
    if (LD32(ECX + FIELD_FLAGS) & FIELD_ACTIVE) {
        if (!remap_waiting()) rt_log("input: waiting for a new control");
        g_remap_ms = plat_ticks_ms(); g_remap_seen = 1;
    }
    x86_icall(c, 0x51C670u);
}
static void entry_draw(Cpu *c) { if (LD32(ESP) == REPLAY_SAVE_DRAWS) field_seen(ECX, 1); x86_icall(c, 0x430D80u); }
void dinput_hook_fields(void) {
    ST32(0x5B60ACu + FIELD_DRAW, rt_host_fn(field_draw, "FEInputBox::draw"));
    ST32(0x5B59E4u + FIELD_DRAW, rt_host_fn(field_draw, "FEInputBox::draw"));
    ST32(0x5B5AC8u + FIELD_DRAW, rt_host_fn(field_draw_chat, "FEChatInputBox::draw"));
    ST32(0x5BAC84u + FIELD_DRAW, rt_host_fn(setup_draw, "FEControllerSetupControl::draw"));
    ST32(ENTRY_TABLE + 0x18u, rt_host_fn(entry_draw, "HTextEntryVisual::draw"));
}

static uint32_t field_text(uint32_t field) {
    uint32_t part = LD32(field + FIELD_SHOWN);
    if (LD32(field) == ENTRY_TABLE) return field + ENTRY_TEXT;
    return part ? LD32(part + PART_TEXT) : 0;
}

/* a character the game's names do not take (strict: a file's name too) */
static int name_drops(char ch, int strict) { return (uint8_t)ch < 32 || ch == '%' || (strict && strchr("\\/:*?\"<>|", ch)); }
static int field_shows(uint32_t at, const char *text, int strict) {
    for (; *text; text++) if (!name_drops(*text, strict) && LD8(at++) != (uint8_t)*text) return 0;
    return LD8(at) == 0;
}

static void osk_tick(void) {
    static enum { IDLE, OPEN, SEND, ENTER, DONE } phase;        /* DONE: nothing until the field is let go */
    static uint32_t field, max, sent_t; /* the field it is open for, and its longest text; when keys were last sent */
    static char text[64], keys[256 + 64];
    static int replace, tries, pos, len;
    uint32_t now = plat_ticks_ms(), at, k;
    int i, r, idle;
    if (!g_field || now - g_field_t > (phase == OPEN ? 5000u : 1000u) || (phase != IDLE && g_field != field)) {    /* it went away */
        if (phase == OPEN) input_osk_close();
        phase = IDLE;
        return;
    }
    at = field_text(g_field);
    if (phase == IDLE) {
        uint32_t store;
        int hidden = 0;
        max = 63;
        if (!at || now - g_field_from < 500) return;
        if (LD32(g_field) == ENTRY_TABLE) store = g_field + ENTRY_MAX;
        else {
            hidden = LD8(g_field + FIELD_HIDDEN);
            if (!(store = LD32(g_field + FIELD_STORE))) return;
            store = LD32(store) == STORE_STRING ? store + STORE_MAX : 0;
        }
        if (store && LD32(store) - 1u < max) max = LD32(store);
        for (k = 0; k < max && !hidden && LD8(at + k); k++) text[k] = (char)LD8(at + k);
        text[k] = 0;
        field = g_field;
        phase = input_osk_open("Enter text", text, (int)max) == 0 ? OPEN : DONE;       /* PC: no on-screen keyboard */
        return;
    }
    if (phase == OPEN) {
        if ((r = input_osk_poll(text, sizeof text)) == 0) return;
        text[max] = 0;
        replace = r > 0;
        tries = pos = len = 0;
        sent_t = now - 1000;
        phase = SEND;
        if (LD32(field) == ENTRY_TABLE) {
            phase = DONE;
            if (!replace) return;
            for (i = 0, k = 0; text[i] && k < LD32(field + ENTRY_MAX) && k < 63; i++)
                if (!name_drops(text[i], 1)) ST8(at + k++, (uint8_t)text[i]);  /* as the game */
            ST8(at + k, 0);
            ST32(field + ENTRY_LEN, k);
            return;
        }
    }
    idle = LD32(KEYS_HEAD) == LD32(KEYS_TAIL);
    if (phase == SEND) {
        if (pos < len) {
            if (!idle || now - sent_t < 250) return;
            for (i = 0; i < 8 && pos < len; i++) win_post_char((uint8_t)keys[pos++]);
            sent_t = now;
            return;
        }
        if (!idle || now - sent_t < 600) return;
        if (replace && at && !field_shows(at, text, 0) && !field_shows(at, text, 1) && tries++ < 6) {
            for (len = 0, k = at; len < 255 && LD8(k); k++) keys[len++] = 8;
            keys[len++] = 8;            /* one more: the key that is lost */
            memcpy(keys + len, text, strlen(text));
            len += (int)strlen(text);
            pos = 0;
            return;
        }
        phase = ENTER;
        tries = 0;
        sent_t = now - 1500;
    }
    if (phase != ENTER || now - sent_t < 1500) return;
    if (tries++ == 10) { phase = DONE; return; }
    sent_t = now;
    win_post_char(0x0D);
}

static void pump_mouse_msgs(void);
static void pump_all(void) { pump_key_msgs(); osk_tick(); pump_mouse_msgs(); dsound_pump(); }
__attribute__((constructor)) static void hook_key_msgs(void) { rt_input_hook = pump_all; }

/* The host's mouse. The game has two ways to read it (MOUSE_MODE). In mode 4, the menus', it listens to
 * the window's mouse messages, whose position is its pointer's. In the others it reads the device's immediate state (moves since the last read, buttons)
 * and adds the moves to a pointer of their own, kept within the screen. So a read answers with the way
 * from that pointer to the host's cursor: the two are in one place whatever the sizes and whatever
 * else moved the pointer in between. Buttons are kept a read long at least: a press and its release
 * between two reads still show as a click. */
#define MOUSE_DEVICE 0x0069E09Cu        /* the game's mouse device */
#define MOUSE_X 0x0069E07Cu             /* its pointer, and the largest position */
#define MOUSE_Y 0x0069E080u
#define MOUSE_MAX_X 0x0069E070u
#define MOUSE_MAX_Y 0x0069E074u
static int32_t mouse_move(Dev *d, int axis) {
    uint32_t at = axis ? MOUSE_Y : MOUSE_X, max = axis ? MOUSE_MAX_Y : MOUSE_MAX_X;
    float p = axis ? g_mouse.v : g_mouse.u;
    if (!(g_mouse.moved >> axis & 1) || LD32(MOUSE_DEVICE) != d->guest) return 0;
    g_mouse.moved &= ~(1 << axis);
    return (int32_t)(p * (float)(int32_t)LD32(max) + 0.5f) - (int32_t)LD32(at);
}
#define MOUSE_MODE 0x005DE758u
#define WIN_MOUSE_MAX_X 0x006A6430u     /* the largest position the messages' handler lets through */
#define WIN_MOUSE_MAX_Y 0x006A6434u
static void mouse_sample(void);
/* The front end listens to the mouse alone (no key moves its highlight), so the pad moves the
 * pointer the menus draw: the left stick (faster the further it is pushed) or the D-pad, and cross
 * clicks. That is all the consoles have for the menus, and it serves a PC with only a pad too. A
 * real mouse still works alongside: whichever moved last sets the place. Not while the controller
 * screen waits for a new control, which takes the pad's buttons itself. */
/* In a race the pad drives, so it leaves the pointer alone (#1, #3: the pointer ran across the
 * screen with the steering) except where the game itself keeps the pointer on the screen (0x425810): the
 * replay's view (RACE_VIEW 2) or a dialog open, such as the pause menu (DIALOGS, a vector's begin and
 * end). In any view of a replay (REPLAY 2 and up) the pad has nothing to drive either. */
#define RACE_VIEW 0x00657424u
#define REPLAY 0x005E99F4u
#define DIALOGS 0x0060C9C4u
static int pad_drives(void) {
    uint32_t d = LD32(DIALOGS);
    if (!rt_race_display || LD32(RACE_VIEW) == 2 || (int32_t)LD32(REPLAY) >= 2) return 0;
    return !d || LD32(d) == LD32(d + 4);
}
static void pad_pointer(void) {
    static uint32_t last_ms, held;
    const InputPad *p = &g_menu_pad;
    uint32_t now = plat_ticks_ms(), b = p->buttons;
    float dt = last_ms ? (float)(now - last_ms) / 1000.0f : 0.0f, dx = 0, dy = 0;
    last_ms = now;
    if (input_script_pointer(&g_mouse.u, &g_mouse.v)) g_mouse.moved = 3;
    if (dt > 0.1f) dt = 0;              /* a gap (loading, the race): no time passed for the pointer */
    if (!p->connected) { held = 0; return; }
    if (remap_waiting()) {
        if (held & 1u << PAD_CROSS) g_mouse.buttons &= ~1u;     /* let go of the click that opened the prompt */
        held = b & 1u << PAD_CROSS;     /* the control just bound, still held: not a click */
        return;
    }
    if (pad_drives()) {
        if (held & 1u << PAD_CROSS) g_mouse.buttons &= ~1u;     /* let go of a click it was holding */
        held = b & 1u << PAD_CROSS;     /* held on into the pause menu: not a click there */
        return;
    }
    {   /* the stick: a dead zone, then speed growing with the square of the push, up to 1.2 screens a
         * second across (the menus are 4:3, so vertical speed is scaled to match) */
        float x = (float)p->lx / 32767.0f, y = (float)p->ly / 32767.0f, m = sqrtf(x * x + y * y);
        if (m > 0.25f) {
            float k = (m - 0.25f) / 0.75f;
            if (k > 1) k = 1;
            dx += x / m * k * k * 1.2f; dy += y / m * k * k * 1.6f;
        }
    }
    if (b & 1u << PAD_LEFT) dx -= 0.45f;
    if (b & 1u << PAD_RIGHT) dx += 0.45f;
    if (b & 1u << PAD_UP) dy -= 0.6f;
    if (b & 1u << PAD_DOWN) dy += 0.6f;
    if (dx != 0 || dy != 0) {
        if (g_mouse.u == 0 && g_mouse.v == 0) g_mouse.u = g_mouse.v = 0.5f;   /* no host pointer yet: from the middle */
        g_mouse.u += dx * dt; g_mouse.v += dy * dt;
        if (g_mouse.u < 0) g_mouse.u = 0;
        if (g_mouse.u > 0.999f) g_mouse.u = 0.999f;
        if (g_mouse.v < 0) g_mouse.v = 0;
        if (g_mouse.v > 0.999f) g_mouse.v = 0.999f;
        g_mouse.moved = 3;
    }
    if ((b ^ held) & 1u << PAD_CROSS) {
        if (b & 1u << PAD_CROSS) g_mouse.buttons |= 1; else g_mouse.buttons &= ~1u;
        held ^= 1u << PAD_CROSS;
    }
}
float hud_pointer_scale(void);          /* native.c */
static void pump_mouse_msgs(void) {
    static const uint16_t MSG[3][2] = {{0x202, 0x201}, {0x205, 0x204}, {0x208, 0x207}};   /* WM_*BUTTONUP, DOWN */
    static uint32_t pos;
    static uint32_t was;                /* as the messages so far say */
    uint32_t held, keys, i;
    if (LD32(MOUSE_MODE) != 4) { was = g_mouse.buttons; g_mouse_msgs.n = 0; return; }
    g_mouse.fresh = 0;
    mouse_sample();
    pad_pointer();
    held = g_mouse.buttons;
    if (g_mouse_msgs.n) {               /* one change at a time, as they came; then the pad's */
        held = g_mouse_msgs.held[g_mouse_msgs.head++ & 15];
        g_mouse_msgs.n--;
    }
    keys = (held & 3) | (held & 4) << 2;      /* MK_LBUTTON, MK_RBUTTON, MK_MBUTTON */
    if (g_mouse.moved) {
        float x = g_mouse.u * (float)(int32_t)LD32(WIN_MOUSE_MAX_X), y = g_mouse.v * (float)(int32_t)LD32(WIN_MOUSE_MAX_Y);
        g_mouse.moved = 0;
        if (rt_race_display) { float k = hud_pointer_scale(); x *= k; y *= k; }
        pos = (uint32_t)(x < 0 ? 0 : x) | (uint32_t)(y < 0 ? 0 : y) << 16;
        win_post_mouse(0x200, keys, pos);
    }
    for (i = 0; i < 3; i++)
        if ((was ^ held) >> i & 1) win_post_mouse(MSG[i][held >> i & 1], keys, pos);
    was = held;
    if (g_mouse.wheel) { win_post_mouse(0x20A, keys | (uint32_t)g_mouse.wheel << 16, pos); g_mouse.wheel = 0; }
}
static void mouse_sample(void) {
    int b, down;
    if (input_mouse_pos(&g_mouse.u, &g_mouse.v)) g_mouse.moved = 3;
    g_mouse.wheel += input_mouse_wheel() * 120;
    /* one change of a button per read */
    if (!g_mouse.fresh && input_mouse_button(&b, &down)) {
        if (down) g_mouse.buttons |= 1u << b; else g_mouse.buttons &= ~(1u << b);
        g_mouse.fresh = 1;
        if (g_mouse_msgs.n < 16) g_mouse_msgs.held[(g_mouse_msgs.head + g_mouse_msgs.n++) & 15] = (uint8_t)g_mouse.buttons;
    }
}

static void rumble_state(void);
/* PS3: the picture's size (thrash.c, #12). While L3 and R3 are held the D-pad changes it, a percent a step, and the
 * game sees nothing of the pad. */
extern int thrash_screen_shapes;
void thrash_picture_step(int dw, int dh);
void thrash_picture_done(void);
static void picture_buttons(InputPad *p) {
    static int on, changed;
    static uint32_t next;
    const uint32_t both = 1u << PAD_L3 | 1u << PAD_R3;
    uint32_t b = p->buttons, now = plat_ticks_ms();
    int dw, dh;
    if (!thrash_screen_shapes) return;
    if ((b & both) == both) on = 1;
    if (!on) return;
    if (!(b & both)) {                  /* both let go */
        on = 0;
        if (changed) thrash_picture_done();
        changed = 0;
        return;
    }
    dw = (int)(b >> PAD_RIGHT & 1) - (int)(b >> PAD_LEFT & 1); dh = (int)(b >> PAD_UP & 1) - (int)(b >> PAD_DOWN & 1);
    if (!dw && !dh) next = now;
    else if ((int32_t)(now - next) >= 0) { thrash_picture_step(dw, dh); changed = 1; next = now + 120; }
    p->buttons = 0; p->lx = p->ly = p->rx = p->ry = 0; p->l2 = p->r2 = 0;
}
static uint32_t g_sampled_ms;
static void sample(void) {
    uint8_t dik;
    int down, i, k;
    g_sampled_ms = plat_ticks_ms();
    input_poll(g_keys, &g_pad);
    picture_buttons(&g_pad);
#if PAD_EXTRA
    held_buttons(&g_pad);
#endif
    ext_buttons(&g_pad);
    {   /* player 2's pad: read while the game has its joystick in use, which also takes that pad
         * out of player 1's */
        int split = 0;
        for (i = 0; i < g_ndevs; i++) if (g_devs[i].kind == DEV_PAD && g_devs[i].pad == 1 && g_devs[i].acquired) split = 1;
        input_split(split);
        if (split) input_poll_pad2(&g_pads[1]); else memset(&g_pads[1], 0, sizeof g_pads[1]);
    }
    /* keyboard transitions, in order, into every acquired keyboard's buffer */
    for (;;) {
        if (!input_key_event(&dik, &down)) break;
        for (i = 0; i < g_ndevs; i++)
            if (g_devs[i].kind == DEV_KEYBOARD && g_devs[i].acquired && (k = fmt_index_of(&g_devs[i], dik)) >= 0)
                push_ev(&g_devs[i], g_devs[i].fmt_ofs[k], down ? 0x80 : 0);
    }
    /* pad: report objects whose value changed */
    for (i = 0; i < g_ndevs; i++) {
        Dev *d = &g_devs[i];
        int o;
        if (d->kind != DEV_PAD || !d->acquired) continue;
        for (o = 0; o < N_PAD_OBJS; o++) {
            uint32_t v = obj_value(d, o);
            if (d->have_last && v != d->last[o] && (k = fmt_index_of(d, o)) >= 0) push_ev(d, d->fmt_ofs[k], v);
            d->last[o] = v;
        }
        d->have_last = 1;
    }
    mouse_sample();
    rumble_state();
}

/* ---- force feedback ------------------------------------------------------------------ */
typedef struct Effect {
    uint32_t guest;
    int used, kind;                     /* 0 constant, 1 ramp, 2 periodic, 3 condition/other */
    int playing;
    uint32_t start, duration_ms, iterations, gain;
    float magnitude;                    /* 0..1 */
    uint32_t period_us;
    int pad, dev;                       /* the pad of the device that made it, and its place in g_devs */
    uint32_t guid1;                     /* the effect GUID's first word: 13541c2x, x = 0 constant, 2 square,
                                         * 3 sine, 7 spring ... */
    float side;                         /* a polar direction's share along the steering axis: the sine of where the
                                         * force comes from, 1 = from the right (it pushes to the left) */
    int32_t cond[6];                    /* condition effects, the first (steering) axis: offset, positive and
                                         * negative coefficient, positive and negative saturation, dead band */
} Effect;
#define MAX_EFFECTS 64
static Effect g_eff[MAX_EFFECTS];
static float g_large, g_small;          /* last sent to the pad */
static float g_game_large, g_game_small;   /* the game's own effects */
static float g_large2, g_small2;        /* the second pad: the game's effects, as sent */
static float g_fx_large, g_fx_small;    /* the port's effects from the race (rumble_state) */

/* USER/port.txt rumble = off | low | high: off sends nothing, low halves everything and keeps only
 * the port's impact effect, high is the game's full strength plus every effect below */
static int rumble_level(void) {
    static int lv = -1;
    if (lv < 0) {
        const char *v = rt_cfg_str("rumble", "high");
        lv = !strcmp(v, "off") || !strcmp(v, "0") ? 0 : !strcmp(v, "low") || !strcmp(v, "1") ? 1 : 2;
        rt_log("input: rumble %s", lv == 0 ? "off" : lv == 1 ? "low" : "high");
    }
    return lv;
}

static void rumble_out(void) {
    int lv = rumble_level();
    float k = lv == 2 ? 1.0f : lv == 1 ? 0.5f : 0.0f;
    float large = (g_game_large > g_fx_large ? g_game_large : g_fx_large) * k;
    float small = (g_game_small > g_fx_small ? g_game_small : g_fx_small) * k;
    if (large > 1) large = 1;
    if (small > 1) small = 1;
    if (large != g_large || small != g_small) {
        g_large = large; g_small = small;
        input_rumble(large, small);
    }
}

/* Rumble from the race itself (impacts, slides, rough ground), on top of the game's force-feedback
 * effects: needs this game's car state, still to be found. */
/* The port's effects from the race, from the player's car (this machine's first, 0x5E8E2C): its
 * velocity (+0x33C, units a second) and forward axis (+0x37C). */
#define RS_CARS 0x5E8E2Cu
#define RS_VEL 0x33C
#define RS_AHEAD 0x37C
static void rumble_state(void) {
    static uint32_t last_ms, have;
    static float pvx, pvy, pvz, pulse, kick;
    uint32_t now = plat_ticks_ms(), car = LD32(RS_CARS);
    float vx, vy, vz, fx, fz, dt, a, v, lat, slip, decay;
    int lv = rumble_level();
    if (!lv) return;
    if (last_ms && now - last_ms < 25) return;
    dt = last_ms ? (now - last_ms) / 1000.0f : 0.025f;
    last_ms = now;
    if (dt > 0.2f) have = 0;            /* a long gap (loading, menus): start over */
    decay = expf(-dt / 0.25f);
    pulse *= decay; kick *= expf(-dt / 0.08f);
    if (!rt_race_display || car < 0x10000u || car >= (190u << 20)) {
        have = 0;
        if (g_fx_large != 0 || g_fx_small != 0) { g_fx_large = g_fx_small = 0; pulse = kick = 0; rumble_out(); }
        return;
    }
    vx = LDF32(car + RS_VEL); vy = LDF32(car + RS_VEL + 4); vz = LDF32(car + RS_VEL + 8);
    fx = LDF32(car + RS_AHEAD); fz = LDF32(car + RS_AHEAD + 8);
    if (!(fabsf(vx) < 200 && fabsf(vy) < 200 && fabsf(vz) < 200)) return;
    if (have) {
        float dvx = vx - pvx, dvy = vy - pvy, dvz = vz - pvz;
        a = sqrtf(dvx * dvx + dvy * dvy + dvz * dvz) / dt;
        if (a > 30.0f) { float p = (a - 30.0f) / 120.0f; if (p > 1) p = 1; if (p > pulse) pulse = p; }
        if (lv == 2 && fabsf(dvy) / dt > 40.0f) {   /* a vertical jolt, well beyond crests and dips */
            float k2 = (fabsf(dvy) / dt - 40.0f) / 80.0f; if (k2 > 0.6f) k2 = 0.6f; if (k2 > kick) kick = k2;
        }
    }
    pvx = vx; pvy = vy; pvz = vz; have = 1;
    v = sqrtf(vx * vx + vz * vz);
    slip = 0;
    if (lv == 2 && v > 8.0f && fx * fx + fz * fz > 0.25f) {
        float fl = sqrtf(fx * fx + fz * fz);
        lat = fabsf(vx * fz - vz * fx) / (v * fl);   /* sine of the slip angle */
        if (lat > 0.17f) { slip = (lat - 0.17f) / 0.35f; if (slip > 1) slip = 1; slip *= v > 20.0f ? 1.0f : (v - 8.0f) / 12.0f; }
    }
    g_fx_large = pulse > kick ? pulse : kick;
    g_fx_small = slip;
    if (g_fx_large < 0.02f) g_fx_large = 0;
    {   /* the log shows the effects at work: peaks every 10 s of racing */
        static uint32_t t0;
        static float pk_pulse, pk_kick, pk_slip;
        static uint32_t n_all, n_large, n_small;
        n_all++; n_large += g_fx_large > 0.15f; n_small += g_fx_small > 0.25f;
        if (pulse > pk_pulse) pk_pulse = pulse;
        if (kick > pk_kick) pk_kick = kick;
        if (slip > pk_slip) pk_slip = slip;
        if (!t0) t0 = now;
        if (now - t0 >= 10000) {
            if (pk_pulse > 0 || pk_kick > 0 || pk_slip > 0)
                rt_log("rumble: race effects, peak impact %.2f, jolt %.2f, slip %.2f; large motor on %u%%, small %u%% of the time",
                       (double)pk_pulse, (double)pk_kick, (double)pk_slip, n_all ? n_large * 100 / n_all : 0, n_all ? n_small * 100 / n_all : 0);
            pk_pulse = pk_kick = pk_slip = 0; t0 = now; n_all = n_large = n_small = 0;
        }
    }
    rumble_out();
}


/* ---- wheels ---------------------------------------------------------------------------
 * The game made its force feedback for 1998's wheels and sticks: four effects, all created with
 * the X and Y axes and a polar direction of 0 (measured in a race, NFS5_FFLOG=1):
 *   constant (13541c20)  a jolt in crashes, 0.2-1 s at full magnitude, never given a sideways
 *                        direction: on a wheel a knock, not a push to one side;
 *   square (13541c22)    a hard shake, 30-125 ms period (rough ground, crashes);
 *   sine (13541c23)      a light hum at half gain whose period follows the engine;
 *   spring (13541c27)    the steering feel, updated every frame: centring at 75-95 % of full force,
 *                        or a pull to one side (offset +-100 % with a negative coefficient: the car
 *                        sliding, the front wheels pushed by the road).
 * The spring's first axis is the steering axis and goes over as it is; the others lose their Y
 * direction and become vibrations along the steering axis.
 * The balance (#7): on the sticks these forces were made for, the vibrations shook the other axis and the
 * spring was felt over a throw the hand uses in full. On a wheel both are on one axis, and a bend takes a small
 * part of the turn. This game's shake is slow (4-12 Hz, which moves the rim, where NFS3's buzzes) and its spring
 * weak (0.06-0.48 of full force at all levels 100 %, against 0.75-0.95 in NFS3), so the shake drowned the rest.
 * A wheel gets half the shake (WHEEL_SHAKE) and a spring that reaches its force, the game's own
 * maximum, at half the turn (WHEEL_GRIP). USER/port.txt wheel_force scales it all
 * (100 = as the game asks, 0 = no forces); wheel_invert turns the forces round. */
#define WHEEL_SHAKE 0.5f
#define WHEEL_GRIP 2.0f
static float wheel_cfg_gain(void) {      /* wheel_force / 100, negative with wheel_invert */
    static int v = -1, inv;
    if (v < 0) {
        v = rt_cfg_int("wheel_force", 100);
        if (v < 0) v = 0;
        if (v > 200) v = 200;
        inv = rt_cfg_int("wheel_invert", 0) != 0;
        rt_log("input: wheel force %d%%%s", v, inv ? ", inverted" : "");
    }
    return (inv ? -v : v) / 100.0f;
}

static void wheel_out(float devgain) {
    static WheelFx last;
    static int have_last;
    WheelFx f;
    int i;
    if (!input_wheel()) { have_last = 0; return; }
    memset(&f, 0, sizeof f);
    f.gain = devgain * wheel_cfg_gain();
    for (i = 0; i < MAX_EFFECTS; i++) {
        Effect *e = &g_eff[i];
        float m;
        if (!e->used || !e->playing || e->pad != 0) continue;
        m = e->magnitude * (e->gain / 10000.0f);
        if (e->kind == 3 && e->guid1 == 0x13541C27u) {
            float g = e->gain / 10000.0f;
            f.spring = 1;
            f.offset = e->cond[0] / 10000.0f;
            f.pos_coef = e->cond[1] / 10000.0f * g * WHEEL_GRIP; f.neg_coef = e->cond[2] / 10000.0f * g * WHEEL_GRIP;
            f.pos_sat = (uint32_t)e->cond[3] / 10000.0f * g; f.neg_sat = (uint32_t)e->cond[4] / 10000.0f * g;
            f.dead = e->cond[5] / 10000.0f;
        } else if (e->kind == 2 && m > 0) {   /* square waves in slot 0, the others in slot 1: the stronger */
            int sq = e->guid1 == 0x13541C22u, k = sq ? 0 : 1;
            if (sq) m *= WHEEL_SHAKE;
            if (m > f.wave[k].mag) {
                f.wave[k].on = 1; f.wave[k].square = sq;
                f.wave[k].mag = m; f.wave[k].period_us = e->period_us ? e->period_us : 50000;
            }
        } else if ((e->kind == 0 || e->kind == 1) && m > 0) {
            uint32_t end = e->start + (e->duration_ms == 0xFFFFFFFFu ? 100000u : e->duration_ms);
            if (fabsf(e->side) >= 0.25f) {     /* sideways: a push */
                if (m > fabsf(f.push)) { f.push = -e->side * m; f.push_until = end; }
                continue;
            }
            if (m > f.knock) f.knock = m;
            if ((int32_t)(end - f.knock_until) > 0 || !f.knock_until) f.knock_until = end;
        }
    }
    if (rt_race_display && f.spring) {   /* the game's force feedback page, for the log */
        static uint32_t seen[5];
        uint32_t g[5] = {(uint32_t)(devgain * 100 + 0.5f)};
        for (i = 0; i < MAX_EFFECTS; i++) {
            int k = g_eff[i].guid1 == 0x13541C22u ? 1 : g_eff[i].guid1 == 0x13541C20u ? 2 : g_eff[i].guid1 == 0x13541C23u ? 3 : 4;
            if (g_eff[i].used && g_eff[i].pad == 0) g[k] = g_eff[i].gain / 100;
        }
        if (memcmp(seen, g, sizeof g)) {
            memcpy(seen, g, sizeof g);
            rt_log("input: the game's force levels: stick volume %u%%, road effects %u%%, collision %u%%, engine %u%%, road grip %u%%", g[0], g[1], g[2], g[3], g[4]);
        }
    }
    /* forces only in a race: outside it the game leaves its effects as they were */
    f.on = rt_race_display && (f.spring || f.wave[0].on || f.knock > 0 || f.push != 0);
    if (have_last && !memcmp(&f, &last, sizeof f)) return;
    last = f; have_last = 1;
    input_wheel_fx(&f);
}

float wheelfx_force(const WheelFx *fx, float pos, uint32_t now) {
    float f = 0, d;
    int k;
    if (!fx->on) return 0;
    if (fx->spring) {                   /* DICONDITION: a positive coefficient pulls back to the offset */
        d = pos - fx->offset;
        if (d > fx->dead) { f = -fx->pos_coef * (d - fx->dead); if (fabsf(f) > fx->pos_sat) f = f < 0 ? -fx->pos_sat : fx->pos_sat; }
        else if (d < -fx->dead) { f = -fx->neg_coef * (d + fx->dead); if (fabsf(f) > fx->neg_sat) f = f < 0 ? -fx->neg_sat : fx->neg_sat; }
    }
    for (k = 0; k < 2; k++) {
        float ph;
        if (!fx->wave[k].on || !fx->wave[k].period_us) continue;
        ph = (float)((now * 1000ull) % fx->wave[k].period_us) / (float)fx->wave[k].period_us;
        f += fx->wave[k].square ? (ph < 0.5f ? fx->wave[k].mag : -fx->wave[k].mag) : fx->wave[k].mag * sinf(ph * 6.2831853f);
    }
    if (fx->knock > 0 && (int32_t)(fx->knock_until - now) > 0)
        f += (now % 50u) < 25u ? fx->knock * 0.8f : -fx->knock * 0.8f;   /* a 20 Hz knock */
    if (fx->push != 0 && (int32_t)(fx->push_until - now) > 0) f += fx->push;
    f *= fx->gain;
    return f < -1 ? -1 : f > 1 ? 1 : f;
}

static void update_rumble(void) {
    float large[2] = {0, 0}, small[2] = {0, 0}, gain[2] = {1.0f, 1.0f};
    uint32_t now = plat_ticks_ms();
    int i;
    for (i = 0; i < g_ndevs; i++) if (g_devs[i].kind == DEV_PAD && g_devs[i].refs) gain[g_devs[i].pad] = g_devs[i].ffgain / 10000.0f;
    for (i = 0; i < MAX_EFFECTS; i++) {
        Effect *e = &g_eff[i];
        float m;
        if (!e->used || !e->playing) continue;
        if (e->duration_ms != 0xFFFFFFFFu && e->iterations != 0xFFFFFFFFu &&
            now - e->start >= e->duration_ms * (e->iterations ? e->iterations : 1)) { e->playing = 0; continue; }
        m = e->magnitude * (e->gain / 10000.0f) * gain[e->pad];
        if (e->kind == 2 && e->period_us && e->period_us < 60000) small[e->pad] += m;   /* fast buzz: small motor */
        else if (e->kind <= 2) large[e->pad] += m;
    }
    g_game_large = large[0] > 1 ? 1 : large[0];
    g_game_small = small[0] > 1 ? 1 : small[0];
    rumble_out();
    wheel_out(gain[0]);
    {   /* player 2: the game's effects at the chosen strength */
        int lv = rumble_level();
        float k = lv == 2 ? 1.0f : lv == 1 ? 0.5f : 0.0f;
        float l2 = (large[1] > 1 ? 1 : large[1]) * k, s2 = (small[1] > 1 ? 1 : small[1]) * k;
        if (l2 != g_large2 || s2 != g_small2) { g_large2 = l2; g_small2 = s2; input_rumble2(l2, s2); }
    }
}

/* NFS5_FFLOG=1: every effect call with its parameters, for working out what the game sends */
static int fflog(void) { static int on = -1; if (on < 0) on = getenv("NFS5_FFLOG") != NULL; return on; }
static void fflog_params(const char *what, int i, uint32_t p, uint32_t flags) {
    char b[400];
    int n, k;
    uint32_t na, tsp, cb, env;
    if (!fflog()) return;
    n = snprintf(b, sizeof b, "ff: %s #%d flags %x", what, i, flags);
    if (!p) { rt_log("%s (no params)", b); return; }
    na = LD32(p + 28);
    n += snprintf(b + n, sizeof b - n, " dwFlags %x dur %d gain %u trig %d axes %u [", LD32(p + 4), (int32_t)LD32(p + 8),
                  LD32(p + 16), (int32_t)LD32(p + 20), na);
    for (k = 0; k < (int)na && k < 3; k++) {
        uint32_t ax = LD32(p + 32) ? LD32(LD32(p + 32) + 4u * k) : 0, dir = LD32(p + 36) ? LD32(LD32(p + 36) + 4u * k) : 0;
        n += snprintf(b + n, sizeof b - n, "%s%x:%d", k ? " " : "", ax, (int32_t)dir);
    }
    env = LD32(p + 40); cb = LD32(p + 44); tsp = LD32(p + 48);
    n += snprintf(b + n, sizeof b - n, "] env %s tsp(%u)", env ? "yes" : "no", cb);
    for (k = 0; tsp && k < (int)(cb / 4) && k < 12; k++) n += snprintf(b + n, sizeof b - n, " %d", (int32_t)LD32(tsp + 4u * k));
    if (env) snprintf(b + n, sizeof b - n, " envelope %u %u %u %u", LD32(env + 4), LD32(env + 8), LD32(env + 12), LD32(env + 16));
    rt_log("%s", b);
}

static void read_effect(Effect *e, uint32_t p, uint32_t flags) {
    /* DIEFFECT: dwSize, dwFlags, dwDuration, dwSamplePeriod, dwGain, dwTriggerButton,
     * dwTriggerRepeatInterval, cAxes, rgdwAxes, rglDirection, lpEnvelope, cbTypeSpecificParams,
     * lpvTypeSpecificParams */
    uint32_t tsp, cb;
    if (!p) return;
    if (flags & 0x01) e->duration_ms = LD32(p + 8) == 0xFFFFFFFFu ? 0xFFFFFFFFu : LD32(p + 8) / 1000u;
    if (flags & 0x04) e->gain = LD32(p + 16);
    if ((flags & 0x40) && LD32(p + 28) >= 2 && LD32(p + 36))    /* DIEP_DIRECTION; DIEFF_POLAR: 1/100 degrees */
        e->side = LD32(p + 4) & 0x20 ? sinf((float)(int32_t)LD32(LD32(p + 36)) / 100.0f * 0.0174532925f) : 0;
    if (flags & 0x100) {
        cb = LD32(p + 44); tsp = LD32(p + 48);
        if (tsp && cb >= 4) {
            if (e->kind == 0) { int32_t m = (int32_t)LD32(tsp); e->magnitude = (m < 0 ? -m : m) / 10000.0f; }
            else if (e->kind == 1 && cb >= 8) {
                int32_t a = (int32_t)LD32(tsp), b = (int32_t)LD32(tsp + 4);
                a = a < 0 ? -a : a; b = b < 0 ? -b : b;
                e->magnitude = (a > b ? a : b) / 10000.0f;
            } else if (e->kind == 2 && cb >= 16) { e->magnitude = LD32(tsp) / 10000.0f; e->period_us = LD32(tsp + 12); }
            else if (e->kind == 3 && cb >= 24) {
                int k;
                for (k = 0; k < 6; k++) e->cond[k] = (int32_t)LD32(tsp + 4u * k);
            }
        }
    }
    if (e->magnitude > 1) e->magnitude = 1;
}

/* ---- IDirectInputEffect ------------------------------------------------------------- */
#define API(name) static void d_##name(Cpu *c)
static Effect *eff_of(uint32_t this_) {
    uint32_t i = LD32(this_ + 4);
    return (i && i <= MAX_EFFECTS && g_eff[i - 1].used && g_eff[i - 1].guest == this_) ? &g_eff[i - 1] : NULL;
}
API(eff_QueryInterface) { RET(3, E_NOINTERFACE_); }
API(eff_AddRef) { RET(1, 2); }
API(eff_Release) {
    Effect *e = eff_of(ARG(0));
    if (e) { e->used = 0; e->playing = 0; update_rumble(); }
    RET(1, 0);
}
API(eff_Initialize) { RET(4, DI_OK); }
API(eff_GetEffectGuid) { RET(2, DI_OK); }
API(eff_GetParameters) { RET(3, DI_OK); }
API(eff_SetParameters) {
    Effect *e = eff_of(ARG(0));
    uint32_t flags = ARG(2);
    if (!e) RET(3, DIERR_INVALIDPARAM);
    fflog_params("SetParameters", (int)(e - g_eff), ARG(1), flags);
    read_effect(e, ARG(1), flags);
    if (flags & 0x20000000u) { e->playing = 1; e->start = plat_ticks_ms(); e->iterations = 1; }   /* DIEP_START */
    update_rumble();
    RET(3, DI_OK);
}
API(eff_Start) {
    Effect *e = eff_of(ARG(0));
    if (!e) RET(3, DIERR_INVALIDPARAM);
    e->playing = 1; e->start = plat_ticks_ms(); e->iterations = ARG(1);
    if (fflog()) rt_log("ff: Start #%d iterations %d flags %x", (int)(e - g_eff), (int32_t)ARG(1), ARG(2));
    update_rumble();
    RET(3, DI_OK);
}
API(eff_Stop) {
    Effect *e = eff_of(ARG(0));
    if (e) { e->playing = 0; update_rumble(); }
    if (e && fflog()) rt_log("ff: Stop #%d", (int)(e - g_eff));
    RET(1, DI_OK);
}
API(eff_GetEffectStatus) { Effect *e = eff_of(ARG(0)); if (ARG(1)) ST32(ARG(1), e && e->playing ? 1 : 0); RET(2, DI_OK); }
API(eff_Download) { RET(1, DI_OK); }
API(eff_Unload) { Effect *e = eff_of(ARG(0)); if (e) { e->playing = 0; update_rumble(); } RET(1, DI_OK); }
API(eff_Escape) { RET(2, E_NOTIMPL_); }

/* ---- IDirectInputDevice2A ------------------------------------------------------------ */
API(dev_QueryInterface) {
    Dev *d = dev_of(ARG(0));
    if (!d) RET(3, E_NOINTERFACE_);
    ST32(ARG(2), ARG(0));               /* every device interface version is this object */
    d->refs++;
    RET(3, DI_OK);
}
API(dev_AddRef) { Dev *d = dev_of(ARG(0)); RET(1, d ? (uint32_t)++d->refs : 0); }
API(dev_Release) {
    Dev *d = dev_of(ARG(0));
    if (d && d->refs > 0) d->refs--;
    if (d && !d->refs) {                /* gone: its effects with it, and di_CreateDevice may use its place */
        int i, n = (int)(d - g_devs);
        d->acquired = 0;
        for (i = 0; i < MAX_EFFECTS; i++)
            if (g_eff[i].used && g_eff[i].dev == n) g_eff[i].used = g_eff[i].playing = 0;
        update_rumble();
    }
    RET(1, d ? (uint32_t)d->refs : 0);
}
API(dev_GetCapabilities) {
    Dev *d = dev_of(ARG(0));
    uint32_t p = ARG(1);
    if (!d) RET(2, DIERR_INVALIDPARAM);
    memset(X86_PTR(p + 4), 0, LD32(p) > 4 ? LD32(p) - 4 : 0);
    if (d->kind == DEV_KEYBOARD) { ST32(p + 4, 1); ST32(p + 8, 0x403); ST32(p + 16, 128); }
    else if (d->kind == DEV_MOUSE) { ST32(p + 4, 1); ST32(p + 8, 0x202); ST32(p + 12, 3); ST32(p + 16, 4); }
    else {
        ST32(p + 4, 1 | 0x100);         /* attached, force feedback */
        ST32(p + 8, 0x10404);
        ST32(p + 12, PAD_AXES); ST32(p + 16, PAD_COUNT); ST32(p + 20, 1);
        if (LD32(p) >= 44) { ST32(p + 24, 10000); ST32(p + 28, 10000); }
    }
    RET(2, DI_OK);
}
static void fill_objinst(Dev *d, uint32_t p, int i) {
    /* DIDEVICEOBJECTINSTANCEA: dwSize, guidType, dwOfs, dwType, dwFlags, tszName[260], then FF fields */
    Obj o = obj_of(d->kind, i);
    uint32_t size = LD32(p);
    int k = fmt_index_of(d, i);
    memset(X86_PTR(p + 4), 0, size > 4 ? size - 4 : 0);
    put_guid(p + 4, o.guid);
    ST32(p + 20, k >= 0 ? d->fmt_ofs[k] : default_ofs(d->kind, i));
    ST32(p + 24, o.type);
    ST32(p + 28, (o.type & DIDFT_FFACTUATOR) ? 0x100u : 0);   /* DIDOI_FFACTUATOR */
    if (d->kind == DEV_KEYBOARD) {
        char n[16];
        snprintf(n, sizeof n, "Key %d", i);
        put_str(p + 32, n, 260);
    } else put_str(p + 32, o.name, 260);
    if (size >= 316 && (o.type & DIDFT_FFACTUATOR)) { ST32(p + 292, 10000); ST32(p + 296, 10000); }
}
API(dev_EnumObjects) {
    Dev *d = dev_of(ARG(0));
    uint32_t cb = ARG(1), ref = ARG(2), flags = ARG(3), inst;
    int i;
    if (!d) RET(4, DIERR_INVALIDPARAM);
    inst = galloc(320);
    for (i = 0; i < nobjs(d->kind); i++) {
        Obj o = obj_of(d->kind, i);
        uint32_t want = flags & 0xFF;
        if (want && !(want & o.type & 0xFF)) continue;
        if ((flags & DIDFT_FFACTUATOR) && !(o.type & DIDFT_FFACTUATOR)) continue;
        ST32(inst, 316);
        fill_objinst(d, inst, i);
        rt_call(c, cb, 2, inst, ref);
        if (!EAX) break;
    }
    gfree(inst);
    RET(4, DI_OK);
}
/* find the object a property or info request names: dwObj interpreted by dwHow */
static int find_obj(Dev *d, uint32_t obj, uint32_t how) {
    int i, k;
    if (how == 0) return -2;            /* DIPH_DEVICE */
    for (i = 0; i < nobjs(d->kind); i++) {
        Obj o = obj_of(d->kind, i);
        if (how == 1) { k = fmt_index_of(d, i); if ((k >= 0 ? d->fmt_ofs[k] : default_ofs(d->kind, i)) == obj) return i; }
        else if (how == 2 && (o.type & 0x00FFFFFFu) == (obj & 0x00FFFFFFu)) return i;
    }
    return -1;
}
API(dev_GetProperty) {
    Dev *d = dev_of(ARG(0));
    uint32_t prop = ARG(1), p = ARG(2);
    int o;
    if (!d) RET(3, DIERR_INVALIDPARAM);
    o = find_obj(d, LD32(p + 8), LD32(p + 12));
    switch (prop) {
    case 1: ST32(p + 16, d->buffer_size); break;
    case 4: if (o >= 0 && o < PAD_AXES) { ST32(p + 16, (uint32_t)d->rmin[o]); ST32(p + 20, (uint32_t)d->rmax[o]); } break;
    case 5: ST32(p + 16, o >= 0 && o < PAD_AXES ? d->dead[o] : 0); break;
    case 6: ST32(p + 16, o >= 0 && o < PAD_AXES ? d->sat[o] : 10000); break;
    case 7: ST32(p + 16, d->ffgain); break;
    case 9: ST32(p + 16, 0); break;
    default: RET(3, E_NOTIMPL_);
    }
    RET(3, DI_OK);
}
API(dev_SetProperty) {
    Dev *d = dev_of(ARG(0));
    uint32_t prop = ARG(1), p = ARG(2), v;
    int o, a;
    if (!d) RET(3, DIERR_INVALIDPARAM);
    o = find_obj(d, LD32(p + 8), LD32(p + 12));
    v = LD32(p + 16);
    API_TRACE("dinput: SetProperty(%s, prop %u, obj %d, %d)", d->kind == DEV_PAD ? "pad" : "keyboard", prop, o, (int32_t)v);
    for (a = 0; a < PAD_AXES; a++) {
        if (o == -1 || (o >= 0 && o != a)) continue;     /* -2: the whole device */
        if (prop == 4) { d->rmin[a] = (int32_t)v; d->rmax[a] = (int32_t)LD32(p + 20); }
        else if (prop == 5) d->dead[a] = v;
        else if (prop == 6) d->sat[a] = v;
    }
    if (prop == 1) d->buffer_size = v > 256 ? 256 : v;
    else if (prop == 7) { d->ffgain = v; update_rumble(); }
    RET(3, DI_OK);
}
API(dev_Acquire) {
    Dev *d = dev_of(ARG(0));
    if (!d) RET(1, DIERR_INVALIDPARAM);
    if (d->acquired) RET(1, S_FALSE_);
    d->acquired = 1;
    d->have_last = 0;
    RET(1, DI_OK);
}
API(dev_Unacquire) { Dev *d = dev_of(ARG(0)); if (d) d->acquired = 0; RET(1, DI_OK); }
API(dev_GetDeviceState) {
    Dev *d = dev_of(ARG(0));
    uint32_t size = ARG(1), out = ARG(2), k;
    if (!d) RET(3, DIERR_INVALIDPARAM);
    if (!d->acquired) RET(3, DIERR_NOTACQUIRED);
    sample();
    update_rumble();
    memset(X86_PTR(out), 0, size);
    for (k = 0; k < d->nfmt; k++) {
        Obj o;
        uint32_t v;
        if (d->fmt_obj[k] < 0) continue;
        o = obj_of(d->kind, d->fmt_obj[k]);
        v = obj_value(d, d->fmt_obj[k]);
        if (o.kind == O_AXIS || o.kind == O_POV) { if (d->fmt_ofs[k] + 4 <= size) ST32(out + d->fmt_ofs[k], v); }
        else if (d->fmt_ofs[k] < size) ST8(out + d->fmt_ofs[k], (uint8_t)v);
    }
    if (getenv("NFS5_INPUTLOG")) {       /* debug aid: what the game reads, once a second for each device */
        static uint32_t last[MAX_DEVS], cnt[MAX_DEVS];
        int n = (int)(d - g_devs);
        cnt[n]++;
        if (plat_ticks_ms() - last[n] >= 1000) {
            char b[200]; int o = 0;
            for (k = 0; k < size && o < 150; k++) if (LD8(out + k)) o += snprintf(b + o, sizeof b - o, " %x:%02x", k, LD8(out + k));
            b[o] = 0;
            rt_log("input: device %d kind %d read %u times, %u bytes, from %08x, set:%s", n, d->kind, cnt[n], size, LD32(ESP), b);
            last[n] = plat_ticks_ms(); cnt[n] = 0;
        }
    }
    if (d->kind == DEV_MOUSE) g_mouse.fresh = 0;
    RET(3, DI_OK);
}
API(dev_GetDeviceData) {
    Dev *d = dev_of(ARG(0));
    uint32_t objsize = ARG(1), out = ARG(2), pn = ARG(3), flags = ARG(4), want, n = 0, r;
    if (!d) RET(5, DIERR_INVALIDPARAM);
    if (!d->acquired) RET(5, DIERR_NOTACQUIRED);
    sample();
    want = LD32(pn);
    if (getenv("NFS5_INPUTLOG") && (d->evlen || want > 1000)) rt_log("input: device kind %d, buffered read of %u from %08x, %d waiting, first %x=%x", d->kind, want, LD32(ESP), d->evlen, d->ev[d->evhead].ofs, d->ev[d->evhead].data);
    while (n < want && n < d->evlen) {
        Ev *e = &d->ev[(d->evhead + n) & 255];
        if (out) {
            uint32_t o = out + n * objsize;
            ST32(o, e->ofs); ST32(o + 4, e->data); ST32(o + 8, e->time); ST32(o + 12, e->seq);
        }
        n++;
    }
    if (!(flags & 1)) { d->evhead = (d->evhead + n) & 255; d->evlen -= n; }
    ST32(pn, n);
    r = d->overflow ? DI_BUFFEROVERFLOW : DI_OK;
    d->overflow = 0;
    RET(5, r);
}
API(dev_SetDataFormat) {
    /* DIDATAFORMAT: dwSize, dwObjSize, dwFlags, dwDataSize, dwNumObjs, rgodf;
     * DIOBJECTDATAFORMAT: pguid, dwOfs, dwType, dwFlags */
    Dev *d = dev_of(ARG(0));
    uint32_t f = ARG(1), n, k, objs, osize;
    uint8_t taken[N_KEY_OBJS];
    if (!d) RET(2, DIERR_INVALIDPARAM);
    n = LD32(f + 16); objs = LD32(f + 20); osize = LD32(f + 4);
    d->data_size = LD32(f + 12);
    if (n > MAX_FMT) n = MAX_FMT;
    memset(taken, 0, sizeof taken);
    for (k = 0; k < n; k++) {
        uint32_t e = objs + k * osize, pg = LD32(e), type = LD32(e + 8);
        int i, found = -1;
        for (i = 0; i < nobjs(d->kind) && found < 0; i++) {
            Obj o = obj_of(d->kind, i);
            if (taken[i]) continue;
            if (pg && !is_guid(pg, o.guid)) continue;
            if (!(type & o.type & 0xFF)) continue;
            if ((type & DIDFT_ANYINSTANCE) != DIDFT_ANYINSTANCE && INSTANCE(type) != INSTANCE(o.type)) continue;
            if ((type & DIDFT_FFACTUATOR) && !(o.type & DIDFT_FFACTUATOR)) continue;
            found = i;
        }
        d->fmt_obj[k] = found;
        d->fmt_ofs[k] = LD32(e + 4);
        if (found >= 0) taken[found] = 1;
    }
    d->nfmt = n;
    API_TRACE("dinput: SetDataFormat(%s, %u objects, %u bytes)", d->kind == DEV_PAD ? "pad" : d->kind == DEV_MOUSE ? "mouse" : "keyboard", n, d->data_size);
    RET(2, DI_OK);
}
API(dev_SetEventNotification) { RET(2, DI_OK); }
API(dev_SetCooperativeLevel) { RET(3, DI_OK); }
API(dev_GetObjectInfo) {
    Dev *d = dev_of(ARG(0));
    int o;
    if (!d) RET(4, DIERR_INVALIDPARAM);
    o = find_obj(d, ARG(2), ARG(3));
    if (o < 0) RET(4, DIERR_NOTFOUND);
    fill_objinst(d, ARG(1), o);
    RET(4, DI_OK);
}
static void fill_devinst(int kind, uint32_t p, int pad) {
    /* DIDEVICEINSTANCEA: dwSize, guidInstance, guidProduct, dwDevType, tszInstanceName[260],
     * tszProductName[260], guidFFDriver, wUsagePage, wUsage */
    uint32_t size = LD32(p);
    memset(X86_PTR(p + 4), 0, size > 4 ? size - 4 : 0);
    if (kind == DEV_KEYBOARD) {
        put_guid(p + 4, &G_SysKeyboard); put_guid(p + 20, &G_SysKeyboard);
        ST32(p + 36, 0x403);
        put_str(p + 40, "Keyboard", 260); put_str(p + 300, "Keyboard", 260);
    } else if (kind == DEV_MOUSE) {
        put_guid(p + 4, &G_SysMouse); put_guid(p + 20, &G_SysMouse);
        ST32(p + 36, 0x202);
        put_str(p + 40, "Mouse", 260); put_str(p + 300, "Mouse", 260);
    } else {
        put_guid(p + 4, pad ? &G_PadInstance2 : &G_PadInstance); put_guid(p + 20, &G_PadProduct);
        ST32(p + 36, 0x10404);
        const char *n = NULL;
#if PAD_EXTRA
        n = input_pad_name(pad);        /* PC: the wheel's or controller's own name (#17) */
#endif
        put_str(p + 40, n ? n : pad ? "Controller 2" : "Controller", 260); put_str(p + 300, n ? n : "Controller", 260);
        if (size >= 576) put_guid(p + 560, &G_PadProduct);
    }
}
API(dev_GetDeviceInfo) { Dev *d = dev_of(ARG(0)); if (!d) RET(2, DIERR_INVALIDPARAM); fill_devinst(d->kind, ARG(1), d->pad); RET(2, DI_OK); }
API(dev_RunControlPanel) { RET(3, DI_OK); }
API(dev_Initialize) { RET(4, DI_OK); }
API(dev_CreateEffect) {
    Dev *d = dev_of(ARG(0));
    uint32_t guid = ARG(1), params = ARG(2), out = ARG(3), g;
    int i;
    if (!d || d->kind != DEV_PAD) RET(5, DIERR_INVALIDPARAM);
    for (i = 0; i < MAX_EFFECTS && g_eff[i].used; i++) {}
    if (i == MAX_EFFECTS) RET(5, 0x80040200u);   /* DIERR_DEVICEFULL */
    memset(&g_eff[i], 0, sizeof g_eff[i]);
    g_eff[i].used = 1;
    g_eff[i].gain = 10000;
    g_eff[i].duration_ms = 0xFFFFFFFFu;
    g_eff[i].kind = is_guid(guid, &G_ConstantForce) ? 0 : is_guid(guid, &G_RampForce) ? 1
                  : (LD32(guid) >= 0x13541C22u && LD32(guid) <= 0x13541C26u) ? 2 : 3;
    g = galloc(16);
    ST32(g, g_vt_eff); ST32(g + 4, (uint32_t)i + 1);
    g_eff[i].guest = g;
    g_eff[i].pad = d->pad;
    g_eff[i].dev = (int)(d - g_devs);
    g_eff[i].guid1 = LD32(guid);
    if (fflog()) rt_log("ff: CreateEffect #%d guid %08x", i, LD32(guid));
    fflog_params("Create", i, params, 0xFFFFFFFFu);
    read_effect(&g_eff[i], params, 0xFFFFFFFFu & ~0x20000000u);
    if (out) ST32(out, g);
    rt_log("dinput: CreateEffect(kind %d, magnitude %.2f, period %u us)", g_eff[i].kind, g_eff[i].magnitude, g_eff[i].period_us);
    RET(5, DI_OK);
}
API(dev_EnumEffects) {
    /* DIEFFECTINFOA: dwSize, guid, dwEffType, dwStaticParams, dwDynamicParams, tszName[260] */
    uint32_t cb = ARG(1), ref = ARG(2), type = ARG(3) & 0xFF, info = galloc(296);
    static const struct { uint32_t d1; uint32_t t; const char *n; } fx[] = {
        {0x13541C20, 1, "Constant"}, {0x13541C21, 2, "Ramp"}, {0x13541C22, 3, "Square"}, {0x13541C23, 3, "Sine"},
        {0x13541C24, 3, "Triangle"}, {0x13541C25, 3, "Sawtooth Up"}, {0x13541C26, 3, "Sawtooth Down"},
    };
    size_t i;
    for (i = 0; i < sizeof fx / sizeof fx[0]; i++) {
        Guid g = G_ConstantForce;
        if (type && type != fx[i].t) continue;
        g.d1 = fx[i].d1;
        memset(X86_PTR(info), 0, 296);
        ST32(info, 296); put_guid(info + 4, &g); ST32(info + 20, fx[i].t);
        ST32(info + 24, 0x3FF); ST32(info + 28, 0x3FF);
        put_str(info + 32, fx[i].n, 260);
        rt_call(c, cb, 2, info, ref);
        if (!EAX) break;
    }
    gfree(info);
    RET(4, DI_OK);
}
API(dev_GetEffectInfo) { RET(3, DIERR_NOTFOUND); }
API(dev_GetForceFeedbackState) { if (ARG(1)) ST32(ARG(1), 0x40); RET(2, DI_OK); }   /* DIGFFS_ACTUATORSON */
API(dev_SendForceFeedbackCommand) {
    uint32_t cmd = ARG(1);
    int i;
    if (fflog()) rt_log("ff: SendForceFeedbackCommand %x", cmd);
    if (cmd & (1 | 2))                  /* reset, stop all */
        for (i = 0; i < MAX_EFFECTS; i++) g_eff[i].playing = 0;
    update_rumble();
    RET(2, DI_OK);
}
API(dev_EnumCreatedEffectObjects) { RET(4, DI_OK); }
API(dev_Escape) { RET(2, E_NOTIMPL_); }
API(dev_Poll) { sample(); update_rumble(); RET(1, DI_OK); }
API(dev_SendDeviceData) { RET(5, E_NOTIMPL_); }

/* ---- IDirectInputA ------------------------------------------------------------------- */
API(di_QueryInterface) { RET(3, E_NOINTERFACE_); }
API(di_AddRef) { RET(1, 2); }
API(di_Release) { RET(1, 1); }
API(di_CreateDevice) {
    uint32_t guid = ARG(1), out = ARG(2), g;
    int kind, pad = 0, n;
    Dev *d;
    if (is_guid(guid, &G_PadInstance2)) { kind = DEV_PAD; pad = 1; }
    else if (is_guid(guid, &G_SysKeyboard)) kind = DEV_KEYBOARD;
    else if (is_guid(guid, &G_SysMouse)) kind = DEV_MOUSE;
    else if (is_guid(guid, &G_PadInstance) || is_guid(guid, &G_Joystick)) kind = DEV_PAD;
    else {
        API_TRACE("dinput: CreateDevice(%08x-...) not available", guid ? LD32(guid) : 0);
        RET(4, DIERR_DEVICENOTREG);
    }
    /* The game releases all its devices and makes them again whenever it enters or leaves a race: a
     * released one's place is used again. Without that the places ran out at the third time, and the
     * wheel or controller was missing from the Controllers page after a race (#7). */
    for (n = 0; n < g_ndevs && g_devs[n].refs; n++) ;
    if (n == MAX_DEVS) {
        rt_log("dinput: CreateDevice: all %d devices are in use", MAX_DEVS);
        RET(4, DIERR_INVALIDPARAM);
    }
    if (n == g_ndevs) g_ndevs++;
    d = &g_devs[n];
    g = d->guest;
    memset(d, 0, sizeof *d);
    d->kind = kind;
    d->pad = pad;
    d->refs = 1;
    d->ffgain = 10000;
    {
        int a;
        for (a = 0; a < PAD_AXES; a++) { d->rmin[a] = 0; d->rmax[a] = 65535; d->sat[a] = 10000; }
    }
    if (!g) g = galloc(16);
    ST32(g, g_vt_dev); ST32(g + 4, (uint32_t)n + 1);
    d->guest = g;
    ST32(out, g);
    API_TRACE("dinput: CreateDevice(%s) -> %08x", kind == DEV_PAD ? (pad ? "pad 2" : "pad") : kind == DEV_MOUSE ? "mouse" : "keyboard", g);
    RET(4, DI_OK);
}
API(di_EnumDevices) {
    uint32_t type = ARG(1) & 0xFF, cb = ARG(2), ref = ARG(3), flags = ARG(4), inst = galloc(580);
    InputPad pad;
    uint8_t keys[256];
    input_poll(keys, &pad);
    rt_log("dinput: EnumDevices(type %u, flags %x), pad %s", type, flags, pad.connected ? "connected" : "absent");
    if ((type == 0 || type == 3) && !(flags & 0x100)) {
        ST32(inst, 580); fill_devinst(DEV_KEYBOARD, inst, 0);
        rt_call(c, cb, 2, inst, ref);
        if (!EAX) { gfree(inst); RET(5, DI_OK); }
    }
    if ((type == 0 || type == 2) && !(flags & 0x100)) {
        ST32(inst, 580); fill_devinst(DEV_MOUSE, inst, 0);
        rt_call(c, cb, 2, inst, ref);
        if (!EAX) { gfree(inst); RET(5, DI_OK); }
    }
#if defined(__PS3__) || defined(__vita__)
    pad.connected = 1;                  /* a console always has one, switched on or not */
#endif
    /* on a PC only a connected pad: the game gives a new player the first joystick it finds, and the
     * keyboard would then do nothing in a race */
    if ((type == 0 || type == 4) && pad.connected) {
        ST32(inst, 580); fill_devinst(DEV_PAD, inst, 0);
        rt_call(c, cb, 2, inst, ref);
        if (EAX && input_pads() >= 2) {  /* player 2's pad (split screen) */
            rt_log("dinput: offering a second pad for player 2");
            ST32(inst, 580); fill_devinst(DEV_PAD, inst, 1);
            rt_call(c, cb, 2, inst, ref);
        }
    }
    gfree(inst);
    RET(5, DI_OK);
}
API(di_GetDeviceStatus) { RET(2, DI_OK); }
API(di_RunControlPanel) { RET(3, DI_OK); }
API(di_Initialize) { RET(3, DI_OK); }

static uint32_t vtable(const X86Fn *fns, const char *const *names, int n) {
    uint32_t v = galloc(4u * (uint32_t)n);
    int i;
    for (i = 0; i < n; i++) ST32(v + 4u * (uint32_t)i, rt_host_fn(fns[i], names[i]));
    return v;
}

API(DirectInputCreateA) {
    static const X86Fn di[] = { d_di_QueryInterface, d_di_AddRef, d_di_Release, d_di_CreateDevice, d_di_EnumDevices,
                                d_di_GetDeviceStatus, d_di_RunControlPanel, d_di_Initialize };
    static const char *const din[] = { "IDirectInput::QueryInterface", "IDirectInput::AddRef", "IDirectInput::Release",
                                       "IDirectInput::CreateDevice", "IDirectInput::EnumDevices",
                                       "IDirectInput::GetDeviceStatus", "IDirectInput::RunControlPanel",
                                       "IDirectInput::Initialize" };
    static const X86Fn dev[] = {
        d_dev_QueryInterface, d_dev_AddRef, d_dev_Release, d_dev_GetCapabilities, d_dev_EnumObjects, d_dev_GetProperty,
        d_dev_SetProperty, d_dev_Acquire, d_dev_Unacquire, d_dev_GetDeviceState, d_dev_GetDeviceData,
        d_dev_SetDataFormat, d_dev_SetEventNotification, d_dev_SetCooperativeLevel, d_dev_GetObjectInfo,
        d_dev_GetDeviceInfo, d_dev_RunControlPanel, d_dev_Initialize, d_dev_CreateEffect, d_dev_EnumEffects,
        d_dev_GetEffectInfo, d_dev_GetForceFeedbackState, d_dev_SendForceFeedbackCommand,
        d_dev_EnumCreatedEffectObjects, d_dev_Escape, d_dev_Poll, d_dev_SendDeviceData };
    static const char *const devn[] = {
        "Device::QueryInterface", "Device::AddRef", "Device::Release", "Device::GetCapabilities",
        "Device::EnumObjects", "Device::GetProperty", "Device::SetProperty", "Device::Acquire", "Device::Unacquire",
        "Device::GetDeviceState", "Device::GetDeviceData", "Device::SetDataFormat", "Device::SetEventNotification",
        "Device::SetCooperativeLevel", "Device::GetObjectInfo", "Device::GetDeviceInfo", "Device::RunControlPanel",
        "Device::Initialize", "Device::CreateEffect", "Device::EnumEffects", "Device::GetEffectInfo",
        "Device::GetForceFeedbackState", "Device::SendForceFeedbackCommand", "Device::EnumCreatedEffectObjects",
        "Device::Escape", "Device::Poll", "Device::SendDeviceData" };
    static const X86Fn eff[] = { d_eff_QueryInterface, d_eff_AddRef, d_eff_Release, d_eff_Initialize,
                                 d_eff_GetEffectGuid, d_eff_GetParameters, d_eff_SetParameters, d_eff_Start,
                                 d_eff_Stop, d_eff_GetEffectStatus, d_eff_Download, d_eff_Unload, d_eff_Escape };
    static const char *const effn[] = { "Effect::QueryInterface", "Effect::AddRef", "Effect::Release",
                                        "Effect::Initialize", "Effect::GetEffectGuid", "Effect::GetParameters",
                                        "Effect::SetParameters", "Effect::Start", "Effect::Stop",
                                        "Effect::GetEffectStatus", "Effect::Download", "Effect::Unload",
                                        "Effect::Escape" };
    uint32_t out = ARG(2), obj;
    API_TRACE("DirectInputCreateA(version %x)", ARG(1));
    if (!g_vt_di) {
        g_vt_di = vtable(di, din, 8);
        g_vt_dev = vtable(dev, devn, 27);
        g_vt_eff = vtable(eff, effn, 13);
    }
    obj = galloc(8);
    ST32(obj, g_vt_di);
    ST32(out, obj);
    RET(4, DI_OK);
}

const HleEntry hle_dinput[] = {
    {"DINPUT", "DirectInputCreateA", d_DirectInputCreateA},
    {NULL, NULL, NULL}
};

/* ---- the pad in the game's own controls ---------------------------------------------- */
/* The game keeps one binding per action (in its Controllers menu), keyboard by default. So that a pad
 * drives out of the box next to the keyboard, native.c asks here for the pad's share of an action
 * (its slot in the game's table) and takes the larger of the two. Sources: pad buttons as bits 0-15,
 * then the left stick's two directions, the triggers' axes and the right stick's directions. */
enum { SRC_LX_NEG = 16, SRC_LX_POS, SRC_L2_AXIS, SRC_R2_AXIS, SRC_RX_NEG, SRC_RX_POS };
#define B(x) (1u << PAD_##x)
#define S(x) (1u << SRC_##x)
static const struct { uint8_t slot; uint32_t src; } ACTIONS[] = {
    {2, S(LX_NEG) | B(LEFT)}, {3, S(LX_POS) | B(RIGHT)},           /* steer */
    {4, S(R2_AXIS)}, {5, S(L2_AXIS)},                                /* gas, brake */
#if defined(__vita__)
    {6, B(R1)}, {7, B(L1)}, {27, B(TRIANGLE)}, {28, B(CROSS)}, {30, B(L2)},
#else
    {6, B(CROSS)}, {7, B(L1)}, {27, B(TRIANGLE)}, {28, B(SQUARE)}, {30, B(R1)},
#endif
    {34, B(DOWN)}, {38, B(UP)},                                      /* slot 34 (no key by default), lights */
    {179, B(SELECT)}, {183, B(CIRCLE)}, {180, S(RX_NEG)}, {181, S(RX_POS)},  /* look behind, camera, look aside */
};
#undef B
#undef S

static int src_value(const InputPad *p, int src) {
    float v;
    if (src < 16) return (p->buttons >> src) & 1 ? 255 : 0;
    switch (src) {
    case SRC_LX_NEG: v = -p->lx / 32768.0f; break;
    case SRC_LX_POS: v = p->lx / 32767.0f; break;
    case SRC_L2_AXIS: return p->l2;
    case SRC_R2_AXIS: return p->r2;
    case SRC_RX_NEG: v = -p->rx / 32768.0f; return v > 0.5f ? 255 : 0;
    default: v = p->rx / 32767.0f; return v > 0.5f ? 255 : 0;
    }
    v = v <= 0.12f ? 0.0f : (v - 0.12f) / 0.88f;                    /* the stick's dead zone */
    return v >= 1 ? 255 : (int)(v * 255.0f);
}

uint32_t dinput_action_src(int slot) {
    unsigned i;
    for (i = 0; i < sizeof ACTIONS / sizeof ACTIONS[0]; i++) if (ACTIONS[i].slot == slot) return ACTIONS[i].src;
    return 0;
}

int dinput_action(int pad, int slot) {
    const InputPad *p = &g_pads[pad & 1];
    uint32_t src = dinput_action_src(slot);
    int v = 0, i;
    if (plat_ticks_ms() - g_sampled_ms > 8u) sample();     /* the game reads no joystick while it has none bound */
    if (!p->connected || !src || remap_waiting()) return 0;
    for (i = 0; i < 32; i++) if ((src >> i) & 1) { int x = src_value(p, i); if (x > v) v = x; }
    return v;
}

/* The pad sources a binding of the game's to joystick `pad` takes (device 1: a button, 2: an axis
 * range, 5: the D-pad), which the defaults above then leave alone. */
uint32_t dinput_joy_sources(uint32_t binding, int pad) {
    uint32_t dev = binding & 0xFF, code = binding >> 8;
    static const uint32_t AXIS[6] = {
        (1u << SRC_LX_NEG) | (1u << SRC_LX_POS), (1u << SRC_L2_AXIS) | (1u << SRC_R2_AXIS),
        1u << SRC_L2_AXIS, (1u << SRC_RX_NEG) | (1u << SRC_RX_POS), 0, 1u << SRC_R2_AXIS };
    switch (dev) {
    case 1: return (code >> 16) == (uint32_t)pad && (code & 0x1F) < PAD_COUNT ? 1u << SLOT_BUTTON[code & 0x1F] : 0;
    case 2: return (code >> 20) == (uint32_t)pad && ((code >> 16) & 7) < 6 ? AXIS[(code >> 16) & 7] : 0;
    case 5: return (code >> 16) == (uint32_t)pad ? (1u << PAD_UP) | (1u << PAD_DOWN) | (1u << PAD_LEFT) | (1u << PAD_RIGHT) : 0;
    }
    return 0;
}

/* ---- H-shifter and rev lights (#11) ------------------------------------------------------------------ */
/* The game only shifts one gear up or down at a time. rt_input_tick runs when player 1's controls for a tick have
 * been read and not yet sent (0x412E70 before 0x413800: to this race, its replay and a network game). The record is
 * four bytes at TICK_RECORD, the first an action's number << 3 and three held buttons: actions 2 and 3 shift up and
 * down (0x413890, from the car's present gear). While the lever is in another gear than the car, presses go out, one
 * gear each, until they agree; the player's other actions go first. The lever between gears leaves the car in its
 * gear, as every shift passes there, but after NEUTRAL_MS the car goes to neutral, if the lever put it in gear and
 * no other control has shifted since.
 * A press that did nothing is sent again after half a second, or an eighth out of neutral. */
#if PAD_EXTRA
#define TICK_RECORD 0x5E99DCu
#define ACT_SHIFT_UP 2u
#define ACT_SHIFT_DOWN 3u
#define PLAYER_AUTO 0x658098u           /* 1: automatic gearbox; one every PLAYER_SIZE bytes, by CAR_PLAYER */
#define PLAYER_SIZE 0x580u
#define CAR_PLAYER 0x520u
#define CAR_SPECS 0x760u                /* pointer: +0x50 the number of gears, R and N too; +0x94 the highest rpm */
#define CAR_GEAR 0xd82u                 /* byte: 0 R, 1 N, 2 first ... */
#define CAR_AI 0xda8u                   /* not 0: the computer drives it */
#define CAR_RPM 0xdb4u
#define NEUTRAL_MS 1000u
static uint32_t player_car(void) {      /* player 1's car in a race, 0 when there is none */
    uint32_t car = rt_race_display ? LD32(RS_CARS) : 0;
    if (car < 0x10000u || LD32(car + CAR_PLAYER) > 7u || LD32(car + CAR_SPECS) < 0x10000u || LD32(car + CAR_AI)) return 0;
    return car;
}
static int shifter_bound(uint32_t ext) {     /* one of the shifter's buttons has a job of its own in the game */
    uint32_t k;
    for (k = 0; k < 208; k++) {
        uint32_t b = LD32(0x5E9668u + 4u * k), n = b >> 8;
        if ((b & 0xFFu) == 1u && n >= PAD_COUNT && n < PAD_COUNT + PAD_EXTRA && (ext >> (n - PAD_COUNT) & 1)) return 1;
    }
    return 0;
}
static void shifter_tick(uint32_t car) {
    static int wait, last_lever, ours, out;     /* ours: the lever put the car in its gear */
    static uint32_t from, idle_since;
    uint32_t ext, n, gear, want, b = LD8(TICK_RECORD), act = b >> 3;
    int lever;
    if (!input_gear(&lever, &ext) || !car || LD32(PLAYER_AUTO + PLAYER_SIZE * LD32(car + CAR_PLAYER)) == 1 || shifter_bound(ext)) {
        wait = ours = out = last_lever = 0;
        return;
    }
    if (!lever && (act == ACT_SHIFT_UP || act == ACT_SHIFT_DOWN)) ours = 0;     /* another control shifts: its gear stays */
    n = LD32(LD32(car + CAR_SPECS) + 0x50u);
    if (n < 3 || n > 12) return;
    gear = LD8(car + CAR_GEAR);
    if (lever != last_lever) {
        if (lever) rt_log("shifter: lever %d, the car in %u of %u (0 R, 1 N, 2 first)", lever, gear, n);
        else idle_since = plat_ticks_ms();
        last_lever = lever; wait = 0;
    }
    if (lever) { want = lever < 0 ? 0 : (uint32_t)lever + 1u; ours = 1; }
    else if (ours && plat_ticks_ms() - idle_since >= NEUTRAL_MS) want = 1;
    else return;
    if (want > n - 1u) want = n - 1u;               /* a car with fewer gears: its top one */
    if (!lever && gear == want) { ours = 0; return; }       /* in neutral: the paddles may take it from here */
    if (act == ACT_SHIFT_UP || act == ACT_SHIFT_DOWN) act = 0;     /* the lever decides */
    if (wait && gear != from) wait = 0;             /* it has shifted */
    if (wait) wait--;
    if (out) out = 0;                               /* a tick without between two presses */
    else if (!act && gear != want && !wait) { act = want > gear ? ACT_SHIFT_UP : ACT_SHIFT_DOWN; out = 1; from = gear; wait = gear == 1 ? 8 : 32; }
    ST8(TICK_RECORD, (b & 7u) | act << 3);
}
/* A wheel's rev lights: the last comes on at 5/6 of the highest engine speed, the four before it on the way up, and
 * all flash close to the limit (as in the NFS3 port). */
static void lights_tick(uint32_t car) {
    static const float at[] = {0.60f, 0.66f, 0.72f, 0.78f, 5.0f / 6.0f, 0.97f};
    static int n;
    float r = 0, top;
    if (!input_has_rev_lights()) return;
    if (car && (top = LDF32(LD32(car + CAR_SPECS) + 0x94u)) > 0) r = LDF32(car + CAR_RPM) / top;
    while (n < 6 && r > at[n]) n++;
    while (n > 0 && r < at[n - 1] - 0.01f) n--;     /* a little lower on the way down: no flicker at a step */
    input_rev_lights(n);
}
void rt_input_tick(void) { if (!x86_det) { uint32_t car = player_car(); shifter_tick(car); lights_tick(car); } }
#endif
