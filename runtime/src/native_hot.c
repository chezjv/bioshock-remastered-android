/* Native versions of two small guest functions that profiles of the GOG build put on top, and the
 * address range of its Flash player for the translator.
 *
 * In a heavy scene the render thread waits for the Flash thread (HUD) at every frame, about 16 ms. Half
 * of that went into memory barriers of the translated code, and a quarter into the hash of symbol names,
 * which calls the CRT's tolower() for every character.
 * BSR_NO_NATIVE_HOT=1 keeps the guest code, BSR_NO_RELAXED=1 all the barriers. */
#include "tmrt.h"
#ifdef AC_LAZY_JIT
#include "ac_jit.h"
#include <stdlib.h>
#include <string.h>
#ifdef __aarch64__
#include <arm_neon.h>
#endif

#define NH_HASH       0x10E5BE70u         /* uint32 hash(ecx = chars, edx = length), case-insensitive */
#define NH_ADDUNIQUE  0x10D513B0u         /* int TArray<int>::AddUniqueItem(ecx = array, const int *item), ret 4 */
#define NH_REALLOC    0x10C36640u         /* void *(ecx = old, edx = old bytes, new bytes, old), caller pops */
#define NH_FLASH_LO   0x10E5B000u         /* the Flash player: run by the Flash thread, then drawn by the */
#define NH_FLASH_HI   0x10E98000u         /* render thread, handed over through events */

static int env_on(const char *n) { const char *e = getenv(n); return e && *e && strcmp(e, "0"); }

static void nh_hash(void) {
    const uint8_t *s = (const uint8_t *)G2H(g_ecx);
    uint32_t h = 0x1505u;
    for (int32_t i = (int32_t)g_edx; i > 0; i--) {
        uint32_t c = s[i - 1];
        if (c - 'A' < 26u) c += 32u;
        h = (h * 33u) ^ c;
    }
    RETC(h);
}

static int32_t find_u32(const uint32_t *p, int32_t n, uint32_t v) {
    int32_t i = 0;
#ifdef __aarch64__
    uint32x4_t w = vdupq_n_u32(v);
    for (; i + 16 <= n; i += 16) {
        uint32x4_t a = vceqq_u32(vld1q_u32(p + i), w), b = vceqq_u32(vld1q_u32(p + i + 4), w);
        uint32x4_t c = vceqq_u32(vld1q_u32(p + i + 8), w), d = vceqq_u32(vld1q_u32(p + i + 12), w);
        if (vmaxvq_u32(vorrq_u32(vorrq_u32(a, b), vorrq_u32(c, d)))) break;
    }
#endif
    for (; i < n; i++) if (p[i] == v) return i;
    return -1;
}

static void nh_add_unique(void) {
    uint32_t arr = g_ecx, v = rd32(ARG(0)), data = rd32(arr);
    int32_t n = (int32_t)rd32(arr + 4);
    int32_t i = n > 0 ? find_u32((const uint32_t *)G2H(data), n, v) : -1;
    if (i < 0) {
        int32_t cap = (int32_t)rd32(arr + 8);
        i = n;
        wr32(arr + 4, (uint32_t)(n + 1));
        if (n + 1 > cap) {
            int32_t want = n + 1 + 32 + (n + 1) * 3 / 8;      /* the engine's own growth */
            if (data || want) {
                g_ecx = data; g_edx = (uint32_t)cap * 4u;
                data = tm_call_guest(NH_REALLOC, 2, (uint32_t)want * 4u, data);
                wr32(arr, data);
            }
            wr32(arr + 8, (uint32_t)want);
        }
        if (data + (uint32_t)n * 4u) wr32(data + (uint32_t)n * 4u, v);
        __atomic_thread_fence(__ATOMIC_RELEASE);
    }
    g_eax = (uint32_t)i;
    g_esp += 8u;
}

/* Before ac_jit_init, like tm_native_zlib_install. */
void tm_native_hot_install(uint32_t image_base) {
    static const uint8_t sig1[] = { 0x55, 0x8B, 0xEC, 0x51, 0x56, 0x8B, 0xF2, 0x8B, 0xC1, 0x57, 0x89, 0x45, 0xFC, 0xBF, 0x05, 0x15 };
    static const uint8_t sig2[] = { 0x55, 0x8B, 0xEC, 0x56, 0x8B, 0xF1, 0x57, 0x8B, 0x7E, 0x04, 0x33, 0xC0, 0x85, 0xFF, 0x7E, 0x13 };
    static const uint8_t sig3[] = { 0x55, 0x8B, 0xEC, 0x51, 0x53, 0x8B, 0x5D, 0x08 };
    if (image_base != 0x10900000u || memcmp(G2H(NH_HASH), sig1, sizeof sig1)) return;
    if (!env_on("BSR_NO_RELAXED")) ac_jit_set_relaxed_range(NH_FLASH_LO, NH_FLASH_HI);
    if (env_on("BSR_NO_NATIVE_HOT")) return;
    ac_jit_set_uncached_range(NH_HASH, NH_HASH + 1);
    tm_add_override_lockfree(NH_HASH, nh_hash);
    if (!memcmp(G2H(NH_ADDUNIQUE), sig2, sizeof sig2) && !memcmp(G2H(NH_REALLOC), sig3, sizeof sig3)) {
        ac_jit_set_uncached_range(NH_ADDUNIQUE, NH_ADDUNIQUE + 1);
        tm_add_override_lockfree(NH_ADDUNIQUE, nh_add_unique);
    }
    TM_INFO("native hot functions installed");
}
#else
void tm_native_hot_install(uint32_t image_base) { (void)image_base; }
#endif
