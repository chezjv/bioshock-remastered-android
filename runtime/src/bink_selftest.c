/* BSR_BINK_SELFTEST=1 (diagnostics): bink2w32.dll picks its audio code from CPUID -- three tables of
 * ten transform functions (plain x87 / SSE / SSE3) and plain or SSE2 sample conversion. The game sounds
 * right with the plain set and crackles with the SSE one, so one of the SSE functions is mistranslated.
 * This runs both sets on the same input, on the device, and logs where they differ: whole tables first,
 * then the plain table with a single entry taken from the SSE one.
 *
 * Addresses are those of the bink2w32.dll shipped with BioShock Remastered (preferred base 0x10000000),
 * checked against the table contents before anything is called. Called from IDirectSoundBuffer::Unlock,
 * i.e. on a guest thread once Bink has opened an audio track (its tables are built by then). */
#include "tmrt.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BK_PREF        0x10000000u
#define BK_TAB_PTR     0x1004CF8Cu   /* -> table in use */
#define BK_TAB_PLAIN   0x1003B360u
#define BK_TAB_SSE     0x1003B388u
#define BK_TAB_SSE3    0x1003B3B0u
#define BK_DCT         0x100316B0u   /* esi = n, edi = coefficients, stack: destination (callee pops) */
#define BK_RDFT        0x10031620u   /* eax = n, ecx = buffer, stack: destination (callee pops) */
#define BK_CONV2_X87   0x10026EC0u   /* cdecl (dst, left, right, float scale, n) */
#define BK_CONV2_SSE   0x10027000u   /* ecx = right, edx = n, xmm1 = scale, stack: dst, left */
#define BK_CONV1_X87   0x10026DF0u   /* cdecl (dst, src, float scale, n) */
#define BK_CONV1_SSE   0x10026FA0u   /* ecx = dst, edx = n, xmm0 = scale, stack: src */
#define BK_FADE_C      0x100272F0u   /* eax = samples, ecx = bytes, stack: previous tail, shift */
#define BK_FADE_SSE    0x10027160u   /* ecx = previous tail, stack: samples, bytes, shift */

static uint32_t g_bk;        /* load delta */
static uint32_t st_rng;

static float st_rand(void) {  /* deterministic, in [-1, 1) */
    st_rng = st_rng * 1664525u + 1013904223u;
    return (float)(int32_t)st_rng / 2147483648.0f;
}
static uint32_t st_alloc(uint32_t bytes) {
    uint32_t p = tm_galloc(bytes + 64);
    return p ? (p + 15u) & ~15u : 0;
}
static void st_fill_coeffs(uint32_t va, uint32_t n) {
    float *f = (float *)G2H(va);
    st_rng = 12345;
    for (uint32_t i = 0; i < n; i++) f[i] = st_rand() * 8.0f / (1.0f + (float)i * 0.02f);
}

/* One transform with the table `tab` in place; `out` receives the destination then the work buffer
 * (2 * n floats: the two entries do not leave their result in the same one). */
static void st_transform(uint32_t entry, uint32_t tab, uint32_t n, uint32_t src, uint32_t dst, float *out) {
    uint32_t saved_tab = rd32(g_bk + BK_TAB_PTR);
    uint32_t se = g_eax, sc = g_ecx, sd = g_edx, ssi = g_esi, sdi = g_edi;
    st_fill_coeffs(src, n);
    memset(G2H(dst), 0, n * 4);
    wr32(g_bk + BK_TAB_PTR, tab);
    uint32_t a[1];
    if (entry == BK_DCT) { g_esi = n; g_edi = src; a[0] = dst; }
    else                 { g_eax = n; g_ecx = src; a[0] = dst; }
    tm_call_guest_v(g_bk + entry, 1, a);
    wr32(g_bk + BK_TAB_PTR, saved_tab);
    g_eax = se; g_ecx = sc; g_edx = sd; g_esi = ssi; g_edi = sdi;
    memcpy(out, G2H(dst), n * 4);
    memcpy(out + n, G2H(src), n * 4);
}

static void st_compare(const char *what, const float *a, const float *b, uint32_t n) {
    double maxd = 0, rms_a[4] = {0}, rms_b[4] = {0}, dif[4] = {0};
    uint32_t imax = 0, nbad = 0;
    for (uint32_t i = 0; i < n; i++) {
        double d = fabs((double)a[i] - (double)b[i]);
        if (!(d <= maxd)) { maxd = d; imax = i; }
        if (!(d <= 1e-3 * (1.0 + fabs((double)a[i])))) nbad++;
        rms_a[i & 3] += (double)a[i] * a[i]; rms_b[i & 3] += (double)b[i] * b[i]; dif[i & 3] += d;
    }
    for (int k = 0; k < 4; k++) { rms_a[k] = sqrt(rms_a[k] / (n / 4)); rms_b[k] = sqrt(rms_b[k] / (n / 4)); dif[k] /= n / 4; }
    TM_INFO("binktest: %s: %s  differing=%u/%u  max|d|=%.6g at %u (%.6g vs %.6g)  mean|d| by index%%4: %.4g %.4g %.4g %.4g  rms by index%%4: A %.4g %.4g %.4g %.4g  B %.4g %.4g %.4g %.4g",
            what, nbad ? "DIFFERENT" : "same", nbad, n, maxd, imax, (double)a[imax], (double)b[imax],
            dif[0], dif[1], dif[2], dif[3], rms_a[0], rms_a[1], rms_a[2], rms_a[3], rms_b[0], rms_b[1], rms_b[2], rms_b[3]);
}

static void st_compare16(const char *what, const int16_t *a, const int16_t *b, uint32_t n) {
    uint32_t nbad = 0, imax = 0, by[8] = {0}; int maxd = 0;
    for (uint32_t i = 0; i < n; i++) {
        int d = abs((int)a[i] - (int)b[i]);
        if (d > maxd) { maxd = d; imax = i; }
        if (d > 1) { nbad++; by[i & 7]++; }
    }
    TM_INFO("binktest: %s: %s  differing=%u/%u  max|d|=%d at %u (%d vs %d)  differing by index%%8: %u %u %u %u %u %u %u %u",
            what, nbad ? "DIFFERENT" : "same", nbad, n, maxd, imax, a[imax], b[imax],
            by[0], by[1], by[2], by[3], by[4], by[5], by[6], by[7]);
}

static void st_run(void) {
    enum { NMAX = 2048 };
    static const uint32_t sizes[] = { 512, 1024, 2048 };
    static const struct { uint32_t va; const char *name; } entries[] = { { BK_DCT, "dct" }, { BK_RDFT, "rdft" } };
    uint32_t src = st_alloc(NMAX * 4 + 64), dst = st_alloc(NMAX * 4 + 64), hyb = st_alloc(64);
    float *ref = malloc(2 * NMAX * sizeof(float)), *got = malloc(2 * NMAX * sizeof(float));
    if (!src || !dst || !hyb || !ref || !got) { TM_INFO("binktest: out of memory"); return; }
    uint32_t plain = g_bk + BK_TAB_PLAIN, sse = g_bk + BK_TAB_SSE, sse3 = g_bk + BK_TAB_SSE3;
    TM_INFO("binktest: bink at %08X, table in use %08X (plain %08X, sse %08X, sse3 %08X), cpu flags %08X",
            g_bk + BK_PREF, rd32(g_bk + BK_TAB_PTR), plain, sse, sse3, rd32(g_bk + 0x1004D148u));

    for (unsigned e = 0; e < 2; e++) for (unsigned s = 0; s < 3; s++) {
        uint32_t n = sizes[s];
        char what[96];
        if (e == 0) {
            uint32_t tab = g_bk + (n * 4 <= 0x800 ? 0x10046340u + n * 8 : 0x10047340u + (n / 2) * 8), nz = 0;
            for (unsigned i = 0; i < 16; i++) nz += rd32(tab + 4 * i) != 0;
            TM_INFO("binktest: n=%u: dct table at %08X, %u of its first 16 words are non-zero", n, tab, nz);
        }
        st_transform(entries[e].va, plain, n, src, dst, ref);
        st_transform(entries[e].va, plain, n, src, dst, got);
        snprintf(what, sizeof what, "%s n=%u plain twice", entries[e].name, n); st_compare(what, ref, got, 2 * n);
        st_transform(entries[e].va, sse, n, src, dst, got);
        snprintf(what, sizeof what, "%s n=%u plain vs sse", entries[e].name, n); st_compare(what, ref, got, 2 * n);
        st_transform(entries[e].va, sse3, n, src, dst, got);
        snprintf(what, sizeof what, "%s n=%u plain vs sse3", entries[e].name, n); st_compare(what, ref, got, 2 * n);
        for (unsigned k = 0; k < 10; k++) {
            if (rd32(plain + 4 * k) == rd32(sse + 4 * k)) continue;
            for (unsigned j = 0; j < 10; j++) wr32(hyb + 4 * j, rd32((j == k ? sse : plain) + 4 * j));
            st_transform(entries[e].va, hyb, n, src, dst, got);
            snprintf(what, sizeof what, "%s n=%u plain with sse entry %u (%08X)", entries[e].name, n, k, rd32(sse + 4 * k) - g_bk);
            st_compare(what, ref, got, 2 * n);
        }
    }

    /* float -> 16-bit conversion, stereo and mono */
    {
        enum { N = 1024 };
        uint32_t l = st_alloc(N * 8 + 64), o1 = st_alloc(N * 4 + 64), o2 = st_alloc(N * 4 + 64);
        if (!l || !o1 || !o2) return;
        uint32_t r = l + N * 4;
        float *f = (float *)G2H(l);
        st_rng = 777;
        for (unsigned i = 0; i < 2 * N; i++) f[i] = st_rand() * 1.3f;
        float scale = 32767.0f; uint32_t sbits; memcpy(&sbits, &scale, 4);
        uint32_t se = g_eax, sc = g_ecx, sd = g_edx;
        V128 x0 = g_xmm[0], x1 = g_xmm[1];
        memset(G2H(o1), 0, N * 4); memset(G2H(o2), 0, N * 4);
        { uint32_t a[5] = { o1, l, r, sbits, N }; tm_call_guest_v(g_bk + BK_CONV2_X87, 5, a); }
        { uint32_t a[2] = { o2, l }; memset(&g_xmm[1], 0, sizeof g_xmm[1]); g_xmm[1].f32[0] = scale; g_ecx = r; g_edx = N;
          tm_call_guest_v(g_bk + BK_CONV2_SSE, 2, a); }
        st_compare16("convert stereo x87 vs sse2", (const int16_t *)G2H(o1), (const int16_t *)G2H(o2), 2 * N);
        memset(G2H(o1), 0, N * 4); memset(G2H(o2), 0, N * 4);
        { uint32_t a[4] = { o1, l, sbits, N }; tm_call_guest_v(g_bk + BK_CONV1_X87, 4, a); }
        { uint32_t a[1] = { l }; memset(&g_xmm[0], 0, sizeof g_xmm[0]); g_xmm[0].f32[0] = scale; g_ecx = o2; g_edx = N;
          tm_call_guest_v(g_bk + BK_CONV1_SSE, 1, a); }
        st_compare16("convert mono x87 vs sse2", (const int16_t *)G2H(o1), (const int16_t *)G2H(o2), N);

        /* cross-fade with the tail of the previous block: 512 bytes = 256 samples, weights 0..255, shift 8 */
        uint32_t t = st_alloc(1024);
        int16_t *p1 = (int16_t *)G2H(o1), *p2 = (int16_t *)G2H(o2), *pt = (int16_t *)G2H(t);
        st_rng = 4242;
        for (unsigned i = 0; i < 256; i++) { p1[i] = p2[i] = (int16_t)(st_rand() * 30000.0f); pt[i] = (int16_t)(st_rand() * 30000.0f); }
        { uint32_t a[2] = { t, 8 }; g_eax = o1; g_ecx = 512; tm_call_guest_v(g_bk + BK_FADE_C, 2, a); }
        { uint32_t a[3] = { o2, 512, 8 }; g_ecx = t; tm_call_guest_v(g_bk + BK_FADE_SSE, 3, a); }
        st_compare16("cross-fade plain vs sse2", p1, p2, 256);
        g_eax = se; g_ecx = sc; g_edx = sd; g_xmm[0] = x0; g_xmm[1] = x1;
    }
    free(ref); free(got);
    TM_INFO("binktest: done");
}

void tm_bink_selftest_poll(void) {
    static int state = -1, calls;
    if (__builtin_expect(state < 0, 0)) {
        const char *e = getenv("BSR_BINK_SELFTEST");
        state = (e && *e && strcmp(e, "0")) ? 1 : 0;
    }
    if (state != 1) return;
    if (++calls < 30 || (calls & 15)) return;
    uint32_t base = tm_loaded_module_base("bink2w32.dll");
    if (!base) return;
    g_bk = base - BK_PREF;
    if (rd32(g_bk + BK_TAB_SSE + 4) != g_bk + 0x10030BE0u || rd32(g_bk + BK_TAB_PLAIN + 4) != g_bk + 0x1002E880u) {
        TM_INFO("binktest: not the expected bink2w32.dll, skipped"); state = 0; return;
    }
    if (!rd32(g_bk + BK_TAB_PTR)) return;   /* no audio track opened yet */
    state = 0;
    st_run();
}
