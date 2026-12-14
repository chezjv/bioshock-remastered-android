#define _GNU_SOURCE
/* Desktop debug host: runs BioShock Remastered (Win32 D3D11) on Linux x86-64 (Xvfb + RADV/Lavapipe).
 * usage: bsrhost <game>/Build/Final/BioshockHD.exe [user_dir] */
#include "tmrt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>

#include <ucontext.h>
#include <execinfo.h>
static void on_sig(int sig, siginfo_t *si, void *uc) {
    uintptr_t a = (uintptr_t)si->si_addr, b = (uintptr_t)g_mem_base;
    char m[256];
    const char *imp = (g_esp >= 0x10000 && g_esp < 0xF0000000u) ? tm_import_name(rd32(g_esp)) : NULL;
    if (a >= b && a < b + 0x100000000ull) snprintf(m, sizeof m, "signal %d at guest %08X in func %08X (top=%08X imp=%s)", sig, (unsigned)(a - b), g_cur_func, g_esp ? rd32(g_esp) : 0, imp ? imp : "-");
    else snprintf(m, sizeof m, "signal %d at host %p in func %08X (top=%08X imp=%s)", sig, si->si_addr, g_cur_func, g_esp ? rd32(g_esp) : 0, imp ? imp : "-");
    tm_dump_state(m);
    if (uc) {
        ucontext_t *u = (ucontext_t *)uc;
        uintptr_t rip = (uintptr_t)u->uc_mcontext.gregs[REG_RIP];
        fprintf(stderr, "host rip=%p rax=%llx rbx=%llx rcx=%llx rdx=%llx rsi=%llx rdi=%llx rbp=%llx rsp=%llx\n",
                (void*)rip,
                (unsigned long long)u->uc_mcontext.gregs[REG_RAX],
                (unsigned long long)u->uc_mcontext.gregs[REG_RBX],
                (unsigned long long)u->uc_mcontext.gregs[REG_RCX],
                (unsigned long long)u->uc_mcontext.gregs[REG_RDX],
                (unsigned long long)u->uc_mcontext.gregs[REG_RSI],
                (unsigned long long)u->uc_mcontext.gregs[REG_RDI],
                (unsigned long long)u->uc_mcontext.gregs[REG_RBP],
                (unsigned long long)u->uc_mcontext.gregs[REG_RSP]);
        if (rip > 0x10000) {
            const unsigned char *ip = (const unsigned char *)rip;
            fprintf(stderr, "rip bytes:");
            for (int i = 0; i < 16; i++) fprintf(stderr, " %02x", ip[i]);
            fprintf(stderr, "\n");
        }
    }
    uint32_t bp = g_ebp;
    fprintf(stderr, "guest ebp walk:");
    for (int i = 0; i < 12 && bp >= 0x10000u && bp < 0xF0000000u && !(bp & 3u); i++) {
        fprintf(stderr, " %08X", rd32(bp + 4));
        uint32_t nbp = rd32(bp);
        if (nbp <= bp) break;
        bp = nbp;
    }
    fprintf(stderr, "\n");
    void *bt[16]; int nb = backtrace(bt, 16);
    backtrace_symbols_fd(bt, nb, 2);
    fflush(stderr); _exit(139);
}

void *tm_wsi_host_open(uint32_t w, uint32_t h);
void tm_user32_set_screen(int w, int h);
void tm_dxvk_log(int level, const char *line) {
    if (level >= 2) fprintf(stderr, "[dxvk] %s\n", line ? line : "");
}

int main(int argc, char **argv) {
    struct sigaction sa; memset(&sa, 0, sizeof sa); sa.sa_sigaction = on_sig; sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, 0); sigaction(SIGBUS, &sa, 0); sigaction(SIGFPE, &sa, 0); sigaction(SIGILL, &sa, 0);
    if (argc < 2) { fprintf(stderr, "usage: %s <game>/Build/Final/BioshockHD.exe [user_dir]\n", argv[0]); return 2; }
    if (getenv("TM_TRACE")) tm_log_level = TM_LOG_TRACE;
    char game[1024]; snprintf(game, sizeof game, "%s", argv[1]);
    char *s = strrchr(game, '/'); if (s) *s = 0; else strcpy(game, ".");
    /* BioshockHD.exe sits in <game_root>/Build/Final; strip both so ContentBaked/ShaderCache sit under game_root */
    char *s2 = strrchr(game, '/');
    if (s2 && !strcasecmp(s2 + 1, "Final")) {
        *s2 = 0;
        char *s3 = strrchr(game, '/');
        if (s3 && !strcasecmp(s3 + 1, "Build")) *s3 = 0;
    }
    const char *user = argc > 2 ? argv[2] : "/tmp/bsr-user";
    char temp[1100]; snprintf(temp, sizeof temp, "%s/Temp", user);
    char cache[1100]; snprintf(cache, sizeof cache, "%s/dxvk_cache", user);
    setenv("DXVK_STATE_CACHE_PATH", cache, 0);
    tm_path_set_roots(game, user, temp);
    int w = 1280, h = 720;
    const char *er = getenv("BSR_RES");
    if (er) sscanf(er, "%dx%d", &w, &h);
    tm_user32_set_screen(w, h);
    if (getenv("DISPLAY")) {
        void *win = tm_wsi_host_open((uint32_t)w, (uint32_t)h);
        if (!win) fprintf(stderr, "no X display: rendering unavailable\n");
    }
    int r = tm_run(argv[1]);
    fprintf(stderr, "tm_run returned %d\n", r);
    return r;
}
