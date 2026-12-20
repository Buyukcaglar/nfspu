/* The registry, as the game uses it: values under HKEY_LOCAL_MACHINE\Software\Electronic Arts\..., kept in
 * USER/registry.txt ("key<tab>value<tab>type<tab>data in hex" per line) and written when one changes. */
#include <ctype.h>
#include <stdlib.h>

#include "rt.h"

#define API(name) static void r_##name(Cpu *c)
#define MAX_KEYS 64
#define MAX_VALS 256
typedef struct { char path[200]; } Key;
typedef struct { char path[200], name[64]; uint32_t type, n; uint8_t *data; } Val;
static Key g_key[MAX_KEYS];
static Val g_val[MAX_VALS];
static uint32_t g_nval;
static int g_loaded, g_dirty;

static int same(const char *a, const char *b) {
    for (; *a && tolower((unsigned char)*a) == tolower((unsigned char)*b); a++, b++) {}
    return !*a && !*b;
}
static void reg_path(char *out, size_t n) { snprintf(out, n, "%s/registry.txt", g_user_root[0] ? g_user_root : g_host_root); }

static Val *find(const char *path, const char *name, int make) {
    uint32_t i;
    for (i = 0; i < g_nval; i++) if (same(g_val[i].path, path) && same(g_val[i].name, name)) return &g_val[i];
    if (!make || g_nval == MAX_VALS) return NULL;
    snprintf(g_val[g_nval].path, sizeof g_val[0].path, "%s", path);
    snprintf(g_val[g_nval].name, sizeof g_val[0].name, "%s", name);
    return &g_val[g_nval++];
}
static void store(Val *v, uint32_t type, const uint8_t *data, uint32_t n) {
    uint8_t *d = (uint8_t *)malloc(n + 1);
    memcpy(d, data, n); d[n] = 0;
    free(v->data);
    v->data = d; v->n = n; v->type = type;
}
static void load(void) {
    char p[1200], line[9000];
    FILE *f;
    if (g_loaded) return;
    g_loaded = 1;
    reg_path(p, sizeof p);
    if (!(f = fopen(p, "r"))) return;
    while (fgets(line, sizeof line, f)) {
        char *name = strchr(line, '\t'), *type, *hex;
        uint8_t data[4096];
        uint32_t n = 0;
        unsigned b;
        Val *v;
        if (!name) continue;
        *name++ = 0;
        if (!(type = strchr(name, '\t'))) continue;
        *type++ = 0;
        if (!(hex = strchr(type, '\t'))) continue;
        *hex++ = 0;
        while (n < sizeof data && sscanf(hex + 2 * n, "%2x", &b) == 1) data[n++] = (uint8_t)b;
        if ((v = find(line, name, 1))) store(v, (uint32_t)atoi(type), data, n);
    }
    fclose(f);
}
static void save(void) {
    char p[1200];
    FILE *f;
    uint32_t i, k;
    if (!g_dirty) return;
    g_dirty = 0;
    reg_path(p, sizeof p);
    if (!(f = fopen(p, "w"))) { rt_log("registry: cannot write %s", p); return; }
    for (i = 0; i < g_nval; i++) {
        fprintf(f, "%s\t%s\t%u\t", g_val[i].path, g_val[i].name, g_val[i].type);
        for (k = 0; k < g_val[i].n; k++) fprintf(f, "%02x", g_val[i].data[k]);
        fputc('\n', f);
    }
    fclose(f);
}

static uint32_t key_path(uint32_t h, const char *sub, char *out, size_t n) {
    Handle *x = h >= 0x80000000u ? NULL : handle_get(h, H_KEY);
    const char *base = h == 0x80000002u ? "HKLM" : h == 0x80000001u ? "HKCU" : h >= 0x80000000u ? "HK" : x ? ((Key *)x->p)->path : NULL;
    if (!base) return 0;
    if (sub && *sub) snprintf(out, n, "%.90s\\%.100s", base, sub); else snprintf(out, n, "%s", base);
    n = strlen(out);
    if (n && out[n - 1] == '\\') out[n - 1] = 0;
    return 1;
}
static uint32_t open_key(uint32_t h, uint32_t sub, uint32_t out, int make) {
    char path[200];
    uint32_t i, k, l;
    load();
    if (!key_path(h, sub ? gstr(sub) : "", path, sizeof path)) return 6;
    l = (uint32_t)strlen(path);
    if (!make) {                                /* a key exists when something is stored under it */
        for (i = 0; i < g_nval; i++) {
            char head[200];
            snprintf(head, sizeof head, "%.*s", (int)l, g_val[i].path);
            if (same(head, path) && (!g_val[i].path[l] || g_val[i].path[l] == '\\')) break;
        }
        if (i == g_nval) { API_TRACE("registry: no key %s", path); return 2; }
    }
    for (k = 0; k < MAX_KEYS && g_key[k].path[0]; k++) {}
    if (k == MAX_KEYS) return 8;
    snprintf(g_key[k].path, sizeof g_key[k].path, "%s", path);
    ST32(out, handle_new(H_KEY, &g_key[k]));
    API_TRACE("registry: key %s -> %x", path, LD32(out));
    return 0;
}
API(RegOpenKeyExA) { RET(5, open_key(ARG(0), ARG(1), ARG(4), 0)); }
API(RegOpenKeyA) { RET(3, open_key(ARG(0), ARG(1), ARG(2), 0)); }
API(RegCreateKeyA) { RET(3, open_key(ARG(0), ARG(1), ARG(2), 1)); }
API(RegCloseKey) {
    Handle *x = ARG(0) >= 0x80000000u ? NULL : handle_get(ARG(0), H_KEY);
    if (x) { ((Key *)x->p)->path[0] = 0; handle_free(ARG(0)); }
    save();
    RET(1, 0);
}
API(RegFlushKey) { save(); RET(1, 0); }
API(RegQueryValueExA) {                         /* key, name, reserved, type, data, size */
    char path[200];
    Val *v;
    uint32_t pn = ARG(5), room;
    load();
    if (!key_path(ARG(0), "", path, sizeof path)) RET(6, 6);
    v = find(path, ARG(1) ? gstr(ARG(1)) : "", 0);
    API_TRACE("registry: query %s : %s -> %s", path, ARG(1) ? gstr(ARG(1)) : "", !v ? "none" : v->type == 1 ? (char *)v->data : "found");
    if (!v) RET(6, 2);
    if (ARG(3)) ST32(ARG(3), v->type);
    room = pn ? LD32(pn) : 0;
    if (pn) ST32(pn, v->n);
    if (ARG(4)) {
        if (room < v->n) RET(6, 234);           /* ERROR_MORE_DATA */
        memcpy(X86_PTR(ARG(4)), v->data, v->n);
    }
    RET(6, 0);
}
API(RegSetValueExA) {                           /* key, name, reserved, type, data, size */
    char path[200];
    Val *v;
    uint32_t n = ARG(5), type = ARG(3);
    load();
    if (!key_path(ARG(0), "", path, sizeof path)) RET(6, 6);
    if (type == 1) n = (uint32_t)strlen(gstr(ARG(4))) + 1;      /* the game leaves the end mark out of the size */
    v = find(path, ARG(1) ? gstr(ARG(1)) : "", 1);
    if (!v || n > 4096) { rt_log("registry: %s not stored", path); RET(6, 8); }
    API_TRACE("registry: set %s : %s (type %u, %u bytes)", path, v->name, type, n);
    if (!v->data || v->type != type || v->n != n || memcmp(v->data, X86_PTR(ARG(4)), n)) { store(v, type, X86_PTR(ARG(4)), n); g_dirty = 1; }
    RET(6, 0);
}

const HleEntry hle_reg[] = {
#define R(n) {"ADVAPI32", #n, r_##n}
    R(RegOpenKeyExA), R(RegOpenKeyA), R(RegCreateKeyA), R(RegCloseKey), R(RegFlushKey), R(RegQueryValueExA), R(RegSetValueExA),
    {NULL, NULL, NULL}
};
