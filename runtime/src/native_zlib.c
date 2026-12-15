/* The game links zlib 1.2.3 statically. Translated, its inflate() costs a third of the time from launch
 * to the main menu: it is a big switch whose cases leave the translated code through an indirect jump, and
 * the Flash player (Scaleform) feeds it one byte at a time, so it never reaches the fast inner loop.
 * This replaces inflate() alone by the system zlib. The guest still creates, resets and frees its own
 * inflate_state with its own allocator; that block only carries a marker and the index of the native
 * stream here (its window is never allocated, so the inlined inflateEnd has nothing more to free).
 * BSR_NO_NATIVE_ZLIB=1 keeps the guest code. */
#include "tmrt.h"
#ifdef AC_LAZY_JIT
#include "ac_jit.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define NZ_INFLATE   0x10D6F690u          /* int inflate(ecx = strm, edx = flush) */

/* guest z_stream */
#define ZS_NEXT_IN   0x00u
#define ZS_AVAIL_IN  0x04u
#define ZS_TOTAL_IN  0x08u
#define ZS_NEXT_OUT  0x0Cu
#define ZS_AVAIL_OUT 0x10u
#define ZS_TOTAL_OUT 0x14u
#define ZS_MSG       0x18u
#define ZS_STATE     0x1Cu
#define ZS_DATA_TYPE 0x2Cu
#define ZS_ADLER     0x30u
/* guest inflate_state (zlib 1.2.3) */
#define IS_MODE      0x00u                /* 0 = HEAD: set by inflateInit and inflateReset */
#define IS_WRAP      0x08u
#define IS_WBITS     0x24u
#define IS_SLOT      0x38u                /* `hold`, unused by anything but inflate() */
#define MODE_RUN     0x4E5A0001u
#define MODE_DONE    0x4E5A0002u
#define MODE_BAD     0x4E5A0003u

typedef struct { uint32_t owner; int open; z_stream z; } nz_slot;   /* owner: guest inflate_state */
#define NZ_MAX 4096
static nz_slot *g_slots[NZ_MAX];
static uint32_t g_nslots;
static pthread_mutex_t g_nz_mu = PTHREAD_MUTEX_INITIALIZER;
static uint32_t g_nz_msg;

/* The slot of a stream that starts (or restarts): the guest frees its streams without telling us, so a
 * slot is taken back when its inflate_state address starts again. */
static int nz_open(uint32_t st) {
    int32_t wrap = (int32_t)rd32(st + IS_WRAP), bits = (int32_t)rd32(st + IS_WBITS), free_i = -1, i;
    int wb = wrap == 0 ? -bits : wrap == 1 ? bits : wrap == 2 ? bits + 16 : bits + 32;
    pthread_mutex_lock(&g_nz_mu);
    for (i = 0; i < (int32_t)g_nslots; i++) {
        if (g_slots[i]->owner == st) break;
        if (!g_slots[i]->owner && free_i < 0) free_i = i;
    }
    if (i == (int32_t)g_nslots) {
        if (free_i >= 0) i = free_i;
        else {
            nz_slot *s = g_nslots < NZ_MAX ? calloc(1, sizeof *s) : NULL;
            if (!s) { pthread_mutex_unlock(&g_nz_mu); return -1; }
            g_slots[g_nslots++] = s;
        }
    }
    g_slots[i]->owner = st;
    pthread_mutex_unlock(&g_nz_mu);
    nz_slot *s = g_slots[i];
    int r = s->open ? inflateReset2(&s->z, wb) : (memset(&s->z, 0, sizeof s->z), inflateInit2(&s->z, wb));
    if (r != Z_OK) return -1;
    s->open = 1;
    return i;
}

static void nz_inflate(void) {
    uint32_t strm = g_ecx; int flush = (int)g_edx;
    uint32_t st = strm ? rd32(strm + ZS_STATE) : 0;
    if (!st) RETC(Z_STREAM_ERROR);
    uint32_t in = rd32(strm + ZS_NEXT_IN), nin = rd32(strm + ZS_AVAIL_IN);
    uint32_t out = rd32(strm + ZS_NEXT_OUT), nout = rd32(strm + ZS_AVAIL_OUT);
    if (!out || (!in && nin)) RETC(Z_STREAM_ERROR);
    uint32_t mode = rd32(st + IS_MODE), idx;
    if (mode == MODE_DONE) RETC(Z_STREAM_END);
    if (mode == MODE_BAD) RETC(Z_DATA_ERROR);
    if (mode == 0) {
        int i = nz_open(st);
        if (i < 0) RETC(Z_MEM_ERROR);
        idx = (uint32_t)i;
        wr32(st + IS_SLOT, idx); wr32(st + IS_MODE, MODE_RUN);
    } else {
        idx = rd32(st + IS_SLOT);
        if (mode != MODE_RUN || idx >= g_nslots || g_slots[idx]->owner != st) RETC(Z_STREAM_ERROR);
    }
    nz_slot *s = g_slots[idx];
    z_stream *z = &s->z;
    z->next_in = in ? (Bytef *)G2H(in) : NULL; z->avail_in = nin;
    z->next_out = (Bytef *)G2H(out); z->avail_out = nout;
    int r = inflate(z, flush);
    uint32_t used = nin - z->avail_in, made = nout - z->avail_out;
    wr32(strm + ZS_NEXT_IN, in + used);   wr32(strm + ZS_AVAIL_IN, z->avail_in);
    wr32(strm + ZS_TOTAL_IN, rd32(strm + ZS_TOTAL_IN) + used);
    wr32(strm + ZS_NEXT_OUT, out + made); wr32(strm + ZS_AVAIL_OUT, z->avail_out);
    wr32(strm + ZS_TOTAL_OUT, rd32(strm + ZS_TOTAL_OUT) + made);
    wr32(strm + ZS_DATA_TYPE, (uint32_t)z->data_type);
    if (rd32(st + IS_WRAP)) wr32(strm + ZS_ADLER, (uint32_t)z->adler);
    if (r == Z_STREAM_END || r == Z_DATA_ERROR || r == Z_MEM_ERROR) {
        if (r != Z_STREAM_END) {
            TM_WARN("native zlib: inflate returned %d (%s)", r, z->msg ? z->msg : "");
            if (g_nz_msg) wr32(strm + ZS_MSG, g_nz_msg);
        }
        wr32(st + IS_MODE, r == Z_STREAM_END ? MODE_DONE : MODE_BAD);
        inflateEnd(z);
        s->open = 0;
        __atomic_store_n(&s->owner, 0u, __ATOMIC_RELEASE);
    }
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    RETC(r);
}

/* Scaleform's reader for zlib blocks inside a movie (lossless bitmaps):
 *     void read_zlib(ecx = reader { ?, ctx, read(buf, n, ctx), ... }, edx = destination, [esp+4] = size)
 * It reads the file one byte at a time because it does not know where the block ends, and each byte costs
 * five virtual calls on the archive. When the reader is the game's FArchive one, read blocks instead, and
 * put the archive back right after the last byte the block used. */
#define NZ_READZ       0x10E65430u
#define NZ_AR_READ     0x10BD5FF0u        /* read callback over an FArchive: ctx = archive */
#define AR_TELL        0x38u              /* FArchive vtable */
#define AR_SEEK        0x4Cu
#define NZ_CHUNK       16384u

static void nz_read_zlib(void) {
    uint32_t rdr = g_ecx, dst = g_edx, size = ARG(0);
    uint32_t ar = rd32(rdr + 4), read = rd32(rdr + 8);
    uint32_t buf = tm_galloc(NZ_CHUNK);
    z_stream z; memset(&z, 0, sizeof z);
    if (!buf || inflateInit(&z) != Z_OK) { TM_WARN("native zlib: out of memory"); if (buf) tm_gfree(buf); RETC(0); }
    /* any other reader cannot be put back: feed it byte by byte, as the game does */
    uint32_t step = read == NZ_AR_READ ? NZ_CHUNK : 1u, pos = 0;
    if (step > 1) pos = tm_call_guest_this(rd32(rd32(ar) + AR_TELL), ar, 0);
    z.next_out = (Bytef *)G2H(dst); z.avail_out = size;
    int r = Z_OK;
    while (r == Z_OK) {
        uint32_t n = tm_call_guest(read, 3, buf, step, ar);
        if ((int32_t)n <= 0 || n > step) { r = Z_BUF_ERROR; break; }
        z.next_in = (Bytef *)G2H(buf); z.avail_in = n;
        r = inflate(&z, Z_SYNC_FLUSH);
    }
    if (step > 1) tm_call_guest_this(rd32(rd32(ar) + AR_SEEK), ar, 1, pos + (uint32_t)z.total_in);
    if (r != Z_STREAM_END) TM_WARN("native zlib: movie block of %u bytes: inflate returned %d (%s)", size, r, z.msg ? z.msg : "");
    inflateEnd(&z);
    tm_gfree(buf);
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    RETC(0);
}

/* Before ac_jit_init: the cached translation of inflate() must not be loaded in front of the override. */
void tm_native_zlib_install(uint32_t image_base) {
    static const uint8_t sig[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x44, 0x8B, 0xC1 };
    const char *e = getenv("BSR_NO_NATIVE_ZLIB");
    if ((e && *e && strcmp(e, "0")) || image_base != 0x10900000u) return;
    if (memcmp(G2H(NZ_INFLATE), sig, sizeof sig)) return;
    static const char msg[] = "native zlib error";
    g_nz_msg = tm_galloc(sizeof msg);
    if (g_nz_msg) memcpy(G2H(g_nz_msg), msg, sizeof msg);
    ac_jit_set_uncached_range(NZ_INFLATE, NZ_INFLATE + 1);
    tm_add_override_lockfree(NZ_INFLATE, nz_inflate);
    static const uint8_t sig2[] = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x83, 0xEC, 0x40 };
    static const uint8_t sig3[] = { 0x55, 0x8B, 0xEC, 0x53, 0x8B, 0x5D, 0x10, 0x56, 0x8B, 0x03 };
    if (!memcmp(G2H(NZ_READZ), sig2, sizeof sig2) && !memcmp(G2H(NZ_AR_READ), sig3, sizeof sig3)) {
        ac_jit_set_uncached_range(NZ_READZ, NZ_READZ + 1);
        tm_add_override_lockfree(NZ_READZ, nz_read_zlib);
    }
    TM_INFO("native zlib: inflate() at %08X runs on the system zlib %s", NZ_INFLATE, zlibVersion());
}
#endif
