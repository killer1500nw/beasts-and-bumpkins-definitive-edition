/*
 * The lifted game on Linux: its file at its own address, its imports, and the
 * calls both ways. The interface is pcrecomp's native32 (native32.h, MIT), of
 * which this is the part this game needs; how each piece works there is said
 * in native32.c.
 *
 * Out: an import is a shim of the host's or a function of the Linux layer
 * (lx_*.c), which all have the real ones' calling convention, so one bridge
 * serves them and the methods of our DirectDraw and DirectSound objects.
 * In: the game's code pages cannot be run. Whoever calls an address in them
 * faults, and the fault goes on as a call of the lifted function (on_fault).
 */
#define _GNU_SOURCE
#include "lx.h"
#include <mmsystem.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>
#include <errno.h>
#include "native32.h"
#include "bb.h"

uint32_t  g_eax, g_ecx, g_edx, g_esp, g_ebx, g_esi, g_edi, g_ebp;
double    g_st[8];
int       g_fp_top;
uint16_t  g_fpu_cw = 0x027F;
uint16_t  g_seg_cs, g_seg_ds, g_seg_es, g_seg_fs, g_seg_gs, g_seg_ss;
uint64_t  g_mm[8];
xmm_t     g_xmm[8];
uint32_t  g_mxcsr = 0x1F80, g_fs_base, g_gs_base, g_es_base, g_cs_base, g_ds_base, g_ss_base;
ptrdiff_t g_mem_base;
uint32_t  g_cur_func, g_icall_trace[ICALL_TRACE_SIZE], g_icall_from[ICALL_TRACE_SIZE], g_icall_trace_idx, g_icall_count;
int       native32_trace_native, native32_trace_callbacks;
extern const char* g_cur_import;           /* recomp_trace.c's */

/* ---- the machine: one thread at a time runs lifted code ---- */

typedef struct { uint32_t r[8], fs, cur; double st[8]; int top; uint16_t cw; uint32_t fl[4]; } regs;
typedef struct { regs r; int depth; } machine;
static __thread machine* t_m;
#define SLOTS 24
#define THREAD_STACK 0x100000u

static void regs_save(regs* r) {
    r->r[0] = g_eax; r->r[1] = g_ecx; r->r[2] = g_edx; r->r[3] = g_ebx; r->r[4] = g_esp; r->r[5] = g_ebp; r->r[6] = g_esi; r->r[7] = g_edi;
    r->fs = g_fs_base; r->cur = g_cur_func; memcpy(r->st, g_st, sizeof g_st); r->top = g_fp_top; r->cw = g_fpu_cw;
    r->fl[0] = g_flag_k; r->fl[1] = g_flag_a; r->fl[2] = g_flag_b; r->fl[3] = g_flag_cf;
}
static void regs_load(const regs* r) {
    g_eax = r->r[0]; g_ecx = r->r[1]; g_edx = r->r[2]; g_ebx = r->r[3]; g_esp = r->r[4]; g_ebp = r->r[5]; g_esi = r->r[6]; g_edi = r->r[7];
    g_fs_base = r->fs; g_cur_func = r->cur; memcpy(g_st, r->st, sizeof g_st); g_fp_top = r->top; g_fpu_cw = r->cw;
    g_flag_k = r->fl[0]; g_flag_a = r->fl[1]; g_flag_b = r->fl[2]; g_flag_cf = r->fl[3];
}

/* First come, first served: a timer's tick must not wait while the game's own
 * thread lets go and takes hold again thousands of times. */
static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_turn = PTHREAD_COND_INITIALIZER;
static unsigned g_ticket, g_serving;
static void take(void) {
    pthread_mutex_lock(&g_mx);
    unsigned me = g_ticket++;
    while (me != g_serving) pthread_cond_wait(&g_turn, &g_mx);
    pthread_mutex_unlock(&g_mx);
}
static void give(void) {
    pthread_mutex_lock(&g_mx);
    g_serving++;
    int waiting = g_ticket != g_serving;
    pthread_mutex_unlock(&g_mx);
    if (waiting) pthread_cond_broadcast(&g_turn);
}

static uint32_t g_first_below, g_first_size;
void native32_guest_stack(uint32_t below, uint32_t size) { g_first_below = below; g_first_size = size; }
static void* fixed(uint32_t at, uint32_t size) {
    void* p = mmap(PTR(at), size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
    if (p == PTR(at)) return p;
    if (p != MAP_FAILED) munmap(p, size);
    fprintf(stderr, "[native] 0x%X bytes at 0x%08X: %s\n", size, at, strerror(errno));
    return NULL;
}
static machine* machine_new(void) {
    machine* m = (machine*)calloc(1, sizeof *m);
    uint32_t size = THREAD_STACK, lo = 0, *t;
    if (g_first_size) { size = g_first_size; lo = VA(fixed(g_first_below - size, size)); g_first_size = 0; if (!lo) exit(1); }
    if (!lo) lo = VA(mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0));
    t = (uint32_t*)calloc(1, 4096);
    t[0] = ~0u; t[1] = lo + size; t[2] = lo; t[6] = VA(t); t[9] = (uint32_t)syscall(SYS_gettid);
    m->r.r[4] = lo + size - SLOTS * 4 - 64; m->r.fs = VA(t); m->r.cw = 0x027F;
    return m;
}
void mach_enter(void) {
    if (t_m && t_m->depth) { t_m->depth++; return; }
    take();
    if (!t_m) t_m = machine_new();
    t_m->depth = 1;
    regs_load(&t_m->r);
}
void mach_leave(void) { if (--t_m->depth == 0) { regs_save(&t_m->r); give(); } }
static void yield(void) { if (t_m->depth == 1 && g_ticket != g_serving + 1) { mach_leave(); mach_enter(); } }

/* ---- calls into the game ---- */

static recomp_func_t find(uint32_t va) {
    uint32_t lo = 0, hi = recomp_dispatch_count;
    while (lo < hi) { uint32_t m = (lo + hi) / 2; if (recomp_dispatch_table[m].address < va) lo = m + 1; else hi = m; }
    return lo < recomp_dispatch_count && recomp_dispatch_table[lo].address == va ? recomp_dispatch_table[lo].func : NULL;
}
recomp_func_t recomp_lookup(uint32_t va) { return find(va); }
static uint32_t g_code_lo, g_code_hi;
int lx_is_guest(const void* p) { return VA(p) >= g_code_lo && VA(p) < g_code_hi; }

/* A call that came as a fault: its arguments are on this thread's own stack. */
__attribute__((used, regparm(0))) uint64_t lx_guest_call(uint32_t va, const uint32_t* arg, uint32_t ecx) {
    recomp_func_t f = find(va);
    regs was;
    if (!f) { fprintf(stderr, "[native] a call to 0x%08X, where no function begins\n", va); fflush(stderr); _exit(3); }
    mach_enter();
    regs_save(&was);
    uint32_t top = g_esp;
    for (int i = 15; i >= 0; i--) PUSH32(g_esp, arg[i]);
    uint32_t base = g_esp;
    PUSH32(g_esp, RECOMP_RETADDR);
    g_ecx = ecx;
    if (native32_trace_callbacks) fprintf(stderr, "[callback] sub_%08X(%08X %08X %08X %08X)\n", va, arg[0], arg[1], arg[2], arg[3]);
    f();
    uint32_t result = g_eax, purge = g_esp - base;
    if (purge > 64) { fprintf(stderr, "[native] sub_%08X left its stack %d bytes off\n", va, (int)purge); purge = 0; }
    regs_load(&was);
    g_esp = top;
    mach_leave();
    return (uint64_t)purge << 32 | result;
}
/* eax: the address that was called; the return address and the arguments are
 * at esp, as the caller left them. */
__asm__(".text\n.globl lx_guest_entry\nlx_guest_entry:\n"
        "  pushl %ebp\n  movl %esp, %ebp\n  pushl %ebx\n  pushl %esi\n  pushl %edi\n"
        "  andl $-16, %esp\n  subl $16, %esp\n"
        "  movl %eax, (%esp)\n  leal 8(%ebp), %edx\n  movl %edx, 4(%esp)\n  movl %ecx, 8(%esp)\n"
        "  call lx_guest_call\n"
        "  leal -12(%ebp), %esp\n  popl %edi\n  popl %esi\n  popl %ebx\n  popl %ebp\n"
        "  popl %ecx\n  addl %edx, %esp\n  jmp *%ecx\n");
extern char lx_guest_entry[];

void native32_call_guest(uint32_t va, int nargs, const uint32_t* args) {
    recomp_func_t f = find(va);
    if (!f) { fprintf(stderr, "[native] no function at 0x%08X\n", va); exit(3); }
    mach_enter();
    for (int i = nargs - 1; i >= 0; i--) PUSH32(g_esp, args[i]);
    PUSH32(g_esp, RECOMP_RETADDR);
    f();
    mach_leave();
}

/* ---- faults ---- */

static PVECTORED_EXCEPTION_HANDLER g_handler;
PVOID WINAPI AddVectoredExceptionHandler(ULONG first, PVECTORED_EXCEPTION_HANDLER h) { (void)first; g_handler = h; return (PVOID)h; }
static void on_fault(int sig, siginfo_t* si, void* uv) {
    ucontext_t* u = (ucontext_t*)uv;
    uint32_t ip = (uint32_t)u->uc_mcontext.gregs[REG_EIP];
    if (sig == SIGSEGV && ip >= g_code_lo && ip < g_code_hi) {
        u->uc_mcontext.gregs[REG_EAX] = (greg_t)ip;
        u->uc_mcontext.gregs[REG_EIP] = (greg_t)VA(lx_guest_entry);
        return;
    }
    static volatile LONG once;
    if (InterlockedExchange(&once, 1)) { signal(sig, SIG_DFL); return; }
    EXCEPTION_RECORD r = { sig == SIGFPE ? 0xC0000094u : sig == SIGILL ? 0xC000001Du : 0xC0000005u, 0, NULL, PTR(ip), 2, { 0, VA(si->si_addr) } };
    EXCEPTION_POINTERS p = { &r, uv };
    fprintf(stderr, "[fault] signal %d at 0x%08X, esp 0x%08lX\n", sig, ip, (unsigned long)u->uc_mcontext.gregs[REG_ESP]);
    if (g_handler) g_handler(&p);
    _exit(3);
}
void lx_native_thread(void) {
    stack_t s = { .ss_size = 128 << 10 };
    s.ss_sp = mmap(NULL, s.ss_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    sigaltstack(&s, NULL);
}
void native32_init(void) {
    struct sigaction a = { .sa_sigaction = on_fault, .sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER };
    lx_native_thread();
    sigaction(SIGSEGV, &a, NULL); sigaction(SIGBUS, &a, NULL); sigaction(SIGILL, &a, NULL); sigaction(SIGFPE, &a, NULL);
    recomp_yield_hook = yield;
}

/* ---- the program's file ---- */

int  native32_hold_image(const char* path, uint32_t base) { (void)path; (void)base; return 1; }     /* nothing of ours is near */
void native32_hold_range(uint32_t base, uint32_t size) { (void)base; (void)size; }

uint32_t native32_map(const char* path, uint32_t base) {
    FILE* f = lx_fopen(path, "rb");
    uint8_t* img;
    long n;
    if (!f) return 0;
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f);
    uint8_t* d = (uint8_t*)malloc(n > 0 ? n : 1);
    int ok = d && fread(d, 1, n, f) == (size_t)n && n > 4096;
    fclose(f);
    IMAGE_NT_HEADERS32* nt = (IMAGE_NT_HEADERS32*)(d + (ok ? ((IMAGE_DOS_HEADER*)d)->e_lfanew : 0));
    ok = ok && (uint8_t*)(nt + 1) < d + n && nt->Signature == 0x4550 && nt->OptionalHeader.ImageBase == base &&
         (img = (uint8_t*)fixed(base, (nt->OptionalHeader.SizeOfImage + 0xFFF) & ~0xFFFu)) != NULL;
    if (!ok) { free(d); return 0; }
    memcpy(img, d, nt->OptionalHeader.SizeOfHeaders);
    IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (s[i].PointerToRawData + s[i].SizeOfRawData <= (DWORD)n && s[i].VirtualAddress + s[i].SizeOfRawData <= nt->OptionalHeader.SizeOfImage)
            memcpy(img + s[i].VirtualAddress, d + s[i].PointerToRawData, s[i].SizeOfRawData);
        if (s[i].Characteristics & 0x20000000) { g_code_lo = base + s[i].VirtualAddress; g_code_hi = g_code_lo + s[i].Misc.VirtualSize; }
    }
    free(d);
    return base;
}

/* ---- calls out of it ---- */

static native32_shim_t* g_shims;
static int g_nshims;
static uint32_t g_page;                   /* an address for each shim: nothing is there */
#include "lx_imports.h"

const char* native32_name(uint32_t va) {
    if (g_page && va - g_page < (uint32_t)g_nshims * 4) return g_shims[(va - g_page) / 4].name;
    for (int i = 0; i < (int)(sizeof k_imports / sizeof k_imports[0]); i++) if (VA(k_imports[i].fn) == va) return k_imports[i].name;
    return NULL;
}
static uint32_t g_target;
static void missing(void) { fprintf(stderr, "[native] an import that is not there was called from sub_%08X\n", g_cur_func); fflush(stderr); _exit(3); }

/* The arguments copied to this thread's stack, the call, and how much the
 * callee took off it: the same for stdcall, cdecl and COM. */
static uint32_t call_out(uint32_t fn, const uint32_t* src, uint32_t ecx, uint32_t* edx, uint32_t* purge) {
    uint32_t a, d, p;
    __asm__ volatile(
        "pushl %%ebx\n\tpushl %%esi\n\tpushl %%edi\n\tpushl %%ebp\n\t"
        "movl %%esp, %%ebp\n\t"
        "andl $-16, %%esp\n\tsubl %[room], %%esp\n\t"
        "movl %%esp, %%ebx\n\t"
        "movl %%esp, %%edi\n\tmovl $24, %%ecx\n\tcld\n\trep movsl\n\t"
        "movl %%edx, %%ecx\n\t"
        "call *%%eax\n\t"
        "movl %%esp, %%ecx\n\tsubl %%ebx, %%ecx\n\t"
        "movl %%ebp, %%esp\n\t"
        "popl %%ebp\n\tpopl %%edi\n\tpopl %%esi\n\tpopl %%ebx\n\t"
        : "=a"(a), "=d"(d), "=c"(p), "+S"(src)
        : "a"(fn), "d"(ecx), [room] "i"(SLOTS * 4)
        : "memory", "cc", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7");
    *edx = d; *purge = p;
    return a;
}
static void bridge(void) {
    uint32_t fn = g_target, edx, purge, ecx = g_ecx;
    const uint32_t* src = (const uint32_t*)PTR(g_esp + 4);
    const char* was = g_cur_import;
    g_cur_import = native32_name(fn);
    if (!g_cur_import) g_cur_import = "(a method)";
    if (native32_trace_native) fprintf(stderr, "[native] %s(%08X %08X %08X %08X) from sub_%08X\n", g_cur_import, src[0], src[1], src[2], src[3], g_cur_func);
    mach_leave();
    uint32_t eax = call_out(fn, src, ecx, &edx, &purge);
    mach_enter();
    g_cur_import = was;
    g_eax = eax; g_edx = edx; g_esp += 4 + purge;
}
recomp_func_t recomp_lookup_import(uint32_t va) {
    if (g_page && va - g_page < (uint32_t)g_nshims * 4) return g_shims[(va - g_page) / 4].fn;
    if (va < 0x10000u || lx_is_guest(PTR(va))) return NULL;
    g_target = va;
    return bridge;
}
int native32_bind(uint32_t base, native32_shim_t* shims, int nshims) {
    IMAGE_NT_HEADERS32* nt = (IMAGE_NT_HEADERS32*)PTR(base + ((IMAGE_DOS_HEADER*)PTR(base))->e_lfanew);
    int bad = 0;
    g_shims = shims; g_nshims = nshims;
    g_page = VA(mmap(NULL, 0x1000, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    struct { uint32_t names, r[2], dll, iat; }* d = PTR(base + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; d->dll; d++)
        for (uint32_t *n = (uint32_t*)PTR(base + (d->names ? d->names : d->iat)), *at = (uint32_t*)PTR(base + d->iat); *n; n++, at++) {
            const char* name = *n & 0x80000000u ? "(an ordinal)" : (const char*)PTR(base + *n + 2);
            uint32_t to = 0;
            for (int i = 0; i < nshims && !to; i++) if (!strcmp(shims[i].name, name)) to = shims[i].va = g_page + 4 * i;
            for (int i = 0; i < (int)(sizeof k_imports / sizeof k_imports[0]) && !to; i++) if (!strcmp(k_imports[i].name, name)) to = VA(k_imports[i].fn);
            if (!to) { fprintf(stderr, "[native] no %s for the game\n", name); bad++; to = VA(missing); }
            *at = to;
        }
    if (bad) fprintf(stderr, "[native] %d imports have no answer\n", bad);
    return 0;
}

/* ---- what the lifted code's macros name ---- */

static __thread recomp_ehframe_t* t_frames;
void recomp_eh_push(recomp_ehframe_t* f) { f->prev = t_frames; t_frames = f; }
void recomp_eh_pop(recomp_ehframe_t* f) { for (recomp_ehframe_t* p = t_frames; p; p = p->prev) if (p == f) { t_frames = f->prev; return; } }
recomp_ehframe_t* recomp_eh_owner(uint32_t esp) { (void)esp; return NULL; }
void recomp_eh_resume(recomp_ehframe_t* f, uint32_t resume) { (void)f; fprintf(stderr, "[native] an exception was to go on at 0x%08X\n", resume); _exit(3); }
void native32_dump_icalls(int n) {
    fprintf(stderr, "last indirect calls (newest first):\n");
    for (int i = 1; i <= n && i <= (int)g_icall_trace_idx; i++) {
        uint32_t k = (g_icall_trace_idx - i) & (ICALL_TRACE_SIZE - 1);
        const char* s = native32_name(g_icall_trace[k]);
        fprintf(stderr, "  0x%08X  from 0x%08X  %s\n", g_icall_trace[k], g_icall_from[k], s ? s : "");
    }
}
