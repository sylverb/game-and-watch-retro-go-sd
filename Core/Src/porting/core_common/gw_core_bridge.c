/*
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Retro-Go SD core SDK contributors
 *
 * core_common bridge trampolines.
 *
 * One `core_<name>` function per entry of gw_firmware_abi_t that a classic
 * core is expected to call. Each simply forwards to the firmware through
 * gw_firmware_abi() — see gw_core_bridge.h for the overall design and
 * gw_core_bridge_redefine_syms.txt for the objcopy renaming that makes the
 * core's own code (which still calls "fopen", "lcd_swap", ...) resolve to
 * these instead of a real local implementation. The exception is
 * memcpy/memset/memmove/__aeabi_mem* (see their own comment below): real
 * local implementations, not ABI trampolines — too hot a path for the
 * extra indirection.
 *
 * NOT implemented here (add if/when a future core needs them):
 *   - __aeabi_ldivmod / __aeabi_uldivmod: return a {quot,rem} pair in
 *     r0-r3 per AAPCS, which a plain C function pointer can't express.
 *     ldivmod_quot/ldivmod_rem (and the u* variants) ARE in the ABI for
 *     when this is needed.
 * If a core's link fails with "undefined reference to __aeabi_*", that
 * core is the first to need the above.
 *
 * setjmp/longjmp ARE implemented (see core_setjmp/core_longjmp below), but
 * NOT as plain wrappers like everything else in this file: a normal C
 * function calling gw_firmware_abi()->setjmp(env) would have setjmp save
 * *its own* (the trampoline's) stack frame, which is gone by the time the
 * m68k core (the first caller here — Musashi's read/write bus-error path)
 * later calls longjmp, since core_setjmp already returned 0 to ITS caller
 * on the direct-call path. They're naked asm tail calls instead (`bx`, no
 * `bl`, no prologue/epilogue) so the real setjmp/longjmp execute with
 * EXACTLY the original caller's r0-r3/LR/SP — indistinguishable from that
 * caller having called the firmware's real setjmp/longjmp directly.
 */

#include "gw_core_bridge.h"

#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <sys/types.h>
#include <sys/time.h>
#include <time.h>
#include <ctype.h>
#include <setjmp.h>
#include <time.h>

/* newlib defines these as function-like macros (isalnum(c) -> ctype-table
 * lookup, feof(f)/ferror(f) -> flag-bit check on the FILE struct); left
 * alone they'd macro-expand `gw_firmware_abi()->isalnum(c)` into nonsense
 * instead of a struct member call. Undef so the plain trampoline names
 * below resolve to newlib's real (non-macro) function symbols instead —
 * which we never call anyway, we only need the identifier to not expand. */
#undef isalnum
#undef isalpha
#undef isspace
#undef isupper
#undef islower
#undef isxdigit
#undef tolower
#undef toupper
#undef feof
#undef ferror

void gw_core_bridge_init(void)
{
    /* Nothing to snapshot yet — see gw_core_bridge.h. */
}

/* Plain-C cores call fputs(stderr, …) which expands to
 * _impure_ptr->_stderr. Alias the firmware's reent so stderr/stdout work.
 * Runs from .init_array before CORE_ENTRY (see gw_core_entry.S). */
struct _reent;
struct _reent *_impure_ptr;
static void __attribute__((constructor)) gw_core_impure_ptr_init(void)
{
    _impure_ptr = *(struct _reent **)(gw_firmware_abi()->impure_ptr_ptr);
}

/* libm (linked directly via CORE_LDLIBS=-lm, see cores/md/Makefile) expects
 * newlib's non-reentrant `errno` macro, `#define errno (*__errno())`. Its
 * .a member (math_err.o) is prebuilt and never passes through this build's
 * --redefine-syms pass (that only touches OUR object files, see
 * gw_core_bridge_redefine_syms.txt's header comment), so unlike everything
 * else in this file the real `__errno` symbol name must exist as-is — no
 * `core_` trampoline/rename pair for this one. Purely local per-core state
 * (single core running at a time, no threads), no need to round-trip
 * through the firmware ABI either. */
static int core_errno_storage;
int *__errno(void) { return &core_errno_storage; }

/* Baked-in record of the ABI surface this core was actually compiled
 * against — read by tools/pack_core.py (via `nm` + a raw byte read at this
 * symbol's file offset, since the payload isn't executed on the packaging
 * host) to fill gnw_core_meta_t.required_abi_version/required_abi_min_size
 * without duplicating gw_firmware_abi_t's layout logic in Python. */
/* Explicit named section + KEEP() in core_ram_emu.ld: with -ffunction-
 * sections/-fdata-sections + --gc-sections, an otherwise-unreferenced
 * const global (nothing in this core ever reads these, they exist only
 * for the packaging tool to read post-link) gets garbage-collected despite
 * __attribute__((used)) — that attribute only stops the *compiler* from
 * dropping it, --gc-sections is a *linker* decision that needs KEEP(). */
__attribute__((used, section(".gw_core_bridge_probe")))
const uint32_t GW_CORE_BUILT_ABI_VERSION = GW_FIRMWARE_ABI_VERSION;
__attribute__((used, section(".gw_core_bridge_probe")))
const uint32_t GW_CORE_BUILT_ABI_SIZE = sizeof(gw_firmware_abi_t);

/* ====================================================================
 * libc: string.h
 * ==================================================================== */
void  *core_memchr(const void *s, int c, size_t n) { return gw_firmware_abi()->memchr(s, c, n); }
int    core_memcmp(const void *a, const void *b, size_t n) { return gw_firmware_abi()->memcmp(a, b, n); }
char  *core_strchr(const char *s, int c) { return gw_firmware_abi()->strchr(s, c); }
int    core_strcmp(const char *a, const char *b) { return gw_firmware_abi()->strcmp(a, b); }
size_t core_strlen(const char *s) { return gw_firmware_abi()->strlen(s); }
int    core_strncmp(const char *a, const char *b, size_t n) { return gw_firmware_abi()->strncmp(a, b, n); }
char  *core_strncpy(char *d, const char *s, size_t n) { return gw_firmware_abi()->strncpy(d, s, n); }
char  *core_strrchr(const char *s, int c) { return gw_firmware_abi()->strrchr(s, c); }
char  *core_strstr(const char *h, const char *n) { return gw_firmware_abi()->strstr(h, n); }
char  *core_strcpy(char *d, const char *s) { return gw_firmware_abi()->strcpy(d, s); }
/* strcat is not on the ABI; compose from strlen+strcpy (FCEUmm ines.c). */
char  *core_strcat(char *dest, const char *src)
{
    core_strcpy(dest + core_strlen(dest), src);
    return dest;
}
long   core_strtol(const char *nptr, char **endptr, int base) { return gw_firmware_abi()->strtol(nptr, endptr, base); }
double core_strtod(const char *nptr, char **endptr) { return gw_firmware_abi()->strtod(nptr, endptr); }

/* ====================================================================
 * memcpy/memset/memmove + the compiler-generated __aeabi_mem* family:
 * LOCAL implementations, NOT routed through gw_firmware_abi() like
 * everything else in this file.
 *
 * These are by far the hottest calls a classic emulator core makes —
 * every scanline blit, DMA-style buffer fill, CD sector read (2048B),
 * ADPCM/CD-DA sample buffer copy, etc. Going through the ABI indirection
 * (redefine-syms rename -> real function call -> load abi->memcpy from
 * the struct -> indirect branch -> firmware's memcpy) on every single one
 * of those, even 4-byte ones the compiler would normally inline away,
 * was measured to cause visible frameskip/audio glitches on PCE-CD (heavy
 * memcpy use: SCSI sectors, ADPCM, CD-DA mixing) — hence local
 * implementations that the linker resolves directly, no indirection, no
 * ABI round-trip. This file is exempt from gw_core_bridge_redefine_syms.txt
 * (see cores/_template/Makefile's `if "$@" != "$(BRIDGE_OBJECTS)"`), so
 * these real-named definitions are what every other object in the core
 * link's plain "memcpy"/"memset"/... calls resolve to.
 *
 * -mno-unaligned-access (must match the firmware's MCU flags, see
 * cores/_template/Makefile) means Cortex-M7 unaligned word loads/stores
 * are NOT assumed safe here — memcpy/memmove/memset fall back to a byte
 * loop unless dst (and, for memcpy/memmove, dst-vs-src) is/are provably
 * word-aligned. __aeabi_memcpy4/8 and __aeabi_memset4/8/__aeabi_memclr4/8
 * are compiler-guaranteed 4/8-byte aligned by construction (the compiler
 * only emits them when it has proven the alignment itself), so those skip
 * the runtime check and go straight to the word-copy loop.
 *
 * Define GW_CORE_BRIDGE_DISABLE_SDK_MEMCPY / _MEMSET / _MEMMOVE to
 * selectively exclude those real functions (the __aeabi_mem* helpers
 * remain and call into memcpy/memset/memmove).
 * Define GW_CORE_BRIDGE_DISABLE_SDK_MEMOPS to exclude the whole block. */
#ifndef GW_CORE_BRIDGE_DISABLE_SDK_MEMOPS
/* Byte loops written through a volatile destination. Plain byte loops here get
 * rewritten by GCC's loop-distribution pass (-ftree-loop-distribute-patterns,
 * on from -O2/-Os) into calls to memcpy/memset — that is, these very functions
 * calling themselves with unchanged arguments, which recurses until the stack
 * faults. It only bites when a copy/fill ends on a non-multiple-of-4 tail, so
 * it hides until some caller passes a misaligned buffer.
 *
 * The Makefile also passes -fno-tree-loop-distribute-patterns for this file;
 * the volatile keeps the source correct on its own if that flag is ever lost.
 * memset's tail is at most 3 bytes; memcpy/memmove use these for their
 * unaligned fallback too (already the slow path under -mno-unaligned-access). */
static void gw_bytes_set(uint8_t *d, uint8_t b, size_t n)
{
    volatile uint8_t *vd = d;
    while (n--) *vd++ = b;
}

static void gw_bytes_copy_fwd(uint8_t *d, const uint8_t *s, size_t n)
{
    volatile uint8_t *vd = d;
    while (n--) *vd++ = *s++;
}

static void gw_bytes_copy_bwd(uint8_t *d, const uint8_t *s, size_t n)
{
    volatile uint8_t *vd = d + n;
    s += n;
    while (n--) *--vd = *--s;
}

#ifndef GW_CORE_BRIDGE_DISABLE_SDK_MEMCPY
void *memcpy(void *dst, const void *src, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;

    if (n >= 4 && (((uintptr_t)d ^ (uintptr_t)s) & 3u) == 0) {
        while (((uintptr_t)d & 3u) && n) { *d++ = *s++; n--; }
        while (n >= 16) {
            uint32_t *dw = (uint32_t *)d;
            const uint32_t *sw = (const uint32_t *)s;
            dw[0] = sw[0]; dw[1] = sw[1]; dw[2] = sw[2]; dw[3] = sw[3];
            d += 16; s += 16; n -= 16;
        }
        while (n >= 4) {
            *(uint32_t *)d = *(const uint32_t *)s;
            d += 4; s += 4; n -= 4;
        }
    }
    gw_bytes_copy_fwd(d, s, n);
    return dst;
}
#endif /* GW_CORE_BRIDGE_DISABLE_SDK_MEMCPY */

#ifndef GW_CORE_BRIDGE_DISABLE_SDK_MEMMOVE
void *memmove(void *dst, const void *src, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;

    if (d == s || n == 0)
        return dst;
    if (d < s || d >= s + n)
        return memcpy(dst, src, n); /* non-overlapping (or dst before src): forward copy is safe */

    gw_bytes_copy_bwd(d, s, n);
    return dst;
}
#endif /* GW_CORE_BRIDGE_DISABLE_SDK_MEMMOVE */

#ifndef GW_CORE_BRIDGE_DISABLE_SDK_MEMSET
void *memset(void *dst, int c, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    uint8_t b = (uint8_t)c;

    if (n >= 4) {
        while (((uintptr_t)d & 3u) && n) { *d++ = b; n--; }
        uint32_t w = 0x01010101u * (uint32_t)b;
        while (n >= 16) {
            uint32_t *dw = (uint32_t *)d;
            dw[0] = w; dw[1] = w; dw[2] = w; dw[3] = w;
            d += 16; n -= 16;
        }
        while (n >= 4) { *(uint32_t *)d = w; d += 4; n -= 4; }
    }
    gw_bytes_set(d, b, n);
    return dst;
}
#endif /* GW_CORE_BRIDGE_DISABLE_SDK_MEMSET */

/* ARM EABI memory helpers the compiler emits instead of plain memcpy/
 * memset/memmove for struct copies, local-array init, etc. (AAPCS
 * __aeabi_mem* family, gcc/config/arm/aeabi-*). NOT simple aliases:
 * __aeabi_memset/memclr take (dest, n, c) — n and c SWAPPED versus libc's
 * memset(dest, c, n). Getting this wrong silently corrupts memory instead
 * of failing to link, so they're spelled out explicitly below. */
void __aeabi_memcpy(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memcpy4(void *d, const void *s, size_t n)
{
    uint32_t *dw = (uint32_t *)d;
    const uint32_t *sw = (const uint32_t *)s;
    while (n >= 4) { *dw++ = *sw++; n -= 4; }
    gw_bytes_copy_fwd((uint8_t *)dw, (const uint8_t *)sw, n);
}
void __aeabi_memcpy8(void *d, const void *s, size_t n) { __aeabi_memcpy4(d, s, n); }
void __aeabi_memmove(void *d, const void *s, size_t n) { memmove(d, s, n); }
void __aeabi_memmove4(void *d, const void *s, size_t n) { memmove(d, s, n); }
void __aeabi_memmove8(void *d, const void *s, size_t n) { memmove(d, s, n); }
void __aeabi_memset(void *d, size_t n, int c) { memset(d, c, n); }
void __aeabi_memset4(void *d, size_t n, int c)
{
    uint32_t *dw = (uint32_t *)d;
    uint32_t w = 0x01010101u * (uint32_t)(uint8_t)c;
    while (n >= 4) { *dw++ = w; n -= 4; }
    gw_bytes_set((uint8_t *)dw, (uint8_t)c, n);
}
void __aeabi_memset8(void *d, size_t n, int c) { __aeabi_memset4(d, n, c); }
void __aeabi_memclr(void *d, size_t n) { memset(d, 0, n); }
void __aeabi_memclr4(void *d, size_t n) { __aeabi_memset4(d, n, 0); }
void __aeabi_memclr8(void *d, size_t n) { __aeabi_memset4(d, n, 0); }
#endif /* GW_CORE_BRIDGE_DISABLE_SDK_MEMOPS */

/* ====================================================================
 * libc: ctype.h
 * ==================================================================== */
int core_isalnum(int c)  { return gw_firmware_abi()->isalnum(c); }
int core_isalpha(int c)  { return gw_firmware_abi()->isalpha(c); }
int core_isspace(int c)  { return gw_firmware_abi()->isspace(c); }
int core_isupper(int c)  { return gw_firmware_abi()->isupper(c); }
int core_islower(int c)  { return gw_firmware_abi()->islower(c); }
int core_isxdigit(int c) { return gw_firmware_abi()->isxdigit(c); }
int core_tolower(int c)  { return gw_firmware_abi()->tolower(c); }
int core_toupper(int c)  { return gw_firmware_abi()->toupper(c); }

/* ====================================================================
 * libc: stdlib.h
 * ==================================================================== */
void  core_abort(void) { gw_firmware_abi()->abort(); while (1) {} /* noreturn */ }
void  core_qsort(void *base, size_t nmemb, size_t size, int (*compar)(const void *, const void *))
{
    gw_firmware_abi()->qsort(base, nmemb, size, compar);
}
double core_pow(double x, double y) { return gw_firmware_abi()->pow(x, y); }
#ifndef GW_CORE_BRIDGE_DISABLE_SDK_MALLOC
void  *core_malloc(size_t size) { return gw_firmware_abi()->malloc(size); }
void   core_free(void *ptr) { gw_firmware_abi()->free(ptr); }
void  *core_realloc(void *ptr, size_t size) { return gw_firmware_abi()->realloc(ptr, size); }
/* Standard calloc matches malloc/free: AHB newlib heap, so free() works.
 * Pool-specific callers keep using itc_calloc/dtc_calloc/ahb_calloc. */
void  *core_calloc(size_t nmemb, size_t size)
{
    return (void *)gw_firmware_abi()->mem_ctl(GW_MEM_OP_ALLOC, GW_MEM_AHB, nmemb, size);
}
#endif

/* ====================================================================
 * libc: stdio.h
 * ==================================================================== */
FILE  *core_fopen(const char *path, const char *mode) { return gw_firmware_abi()->fopen(path, mode); }
int    core_fclose(FILE *stream) { return gw_firmware_abi()->fclose(stream); }
size_t core_fread(void *ptr, size_t size, size_t nmemb, FILE *stream) { return gw_firmware_abi()->fread(ptr, size, nmemb, stream); }
size_t core_fwrite(const void *ptr, size_t size, size_t nmemb, FILE *stream) { return gw_firmware_abi()->fwrite(ptr, size, nmemb, stream); }
int    core_fseek(FILE *stream, long offset, int whence) { return gw_firmware_abi()->fseek(stream, offset, whence); }
long   core_ftell(FILE *stream) { return gw_firmware_abi()->ftell(stream); }
int    core_feof(FILE *stream) { return gw_firmware_abi()->feof(stream); }
int    core_ferror(FILE *stream) { return gw_firmware_abi()->ferror(stream); }
int    core_fgetc(FILE *stream) { return gw_firmware_abi()->fgetc(stream); }
char  *core_fgets(char *s, int size, FILE *stream) { return gw_firmware_abi()->fgets(s, size, stream); }
int    core_remove(const char *path) { return gw_firmware_abi()->remove(path); }
int    core_puts(const char *s) { return gw_firmware_abi()->puts(s); }

int core_printf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = gw_firmware_abi()->vprintf(fmt, ap);
    va_end(ap);
    return r;
}

int core_fprintf(FILE *stream, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = gw_firmware_abi()->vfprintf(stream, fmt, ap);
    va_end(ap);
    return r;
}

/* Passthrough (not variadic): a caller building its own va_list (e.g. a
 * printf-style wrapper like PCE's osd_log()) needs the real vprintf, not
 * another variadic layer on top of it. */
int core_vprintf(const char *fmt, va_list ap) { return gw_firmware_abi()->vprintf(fmt, ap); }
int core_vfprintf(FILE *stream, const char *fmt, va_list ap) { return gw_firmware_abi()->vfprintf(stream, fmt, ap); }

int core_sprintf(char *s, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = gw_firmware_abi()->vsprintf(s, fmt, ap);
    va_end(ap);
    return r;
}

int core_vsprintf(char *s, const char *fmt, va_list ap)
{
    return gw_firmware_abi()->vsprintf(s, fmt, ap);
}

int core_snprintf(char *s, size_t n, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = gw_firmware_abi()->vsnprintf(s, n, fmt, ap);
    va_end(ap);
    return r;
}

int core_vsnprintf(char *s, size_t n, const char *fmt, va_list ap)
{
    return gw_firmware_abi()->vsnprintf(s, n, fmt, ap);
}

/* Minimal LCG. Must span 0..RAND_MAX (newlib: 0x7fffffff). Returning only
 * 15 bits silently kills callers that do rand()/RAND_MAX (Celeste INST_NOISE
 * dash whoosh, etc.). */
static unsigned long core_rand_state = 1;
int core_rand(void)
{
    core_rand_state = core_rand_state * 1103515245UL + 12345UL;
    return (int)((core_rand_state >> 1) & 0x7fffffffUL);
}

/*
 * newlib ctype.h macros (isdigit, etc.) index this table. Provide a minimal
 * ASCII-oriented table so FCEUmm cheat/GG parsers link without pulling libc.
 * Layout matches newlib: _ctype_[c+1], bit flags.
 */
#define _C_U  0x01
#define _C_L  0x02
#define _C_N  0x04
#define _C_S  0x08
#define _C_P  0x10
#define _C_C  0x20
#define _C_X  0x40
#define _C_B  0x80
const char _ctype_[1 + 256] = {
    0,
    _C_C, _C_C, _C_C, _C_C, _C_C, _C_C, _C_C, _C_C,
    _C_C, _C_C|_C_S, _C_C|_C_S, _C_C|_C_S, _C_C|_C_S, _C_C|_C_S, _C_C, _C_C,
    _C_C, _C_C, _C_C, _C_C, _C_C, _C_C, _C_C, _C_C,
    _C_C, _C_C, _C_C, _C_C, _C_C, _C_C, _C_C, _C_C,
    _C_S|_C_B, _C_P, _C_P, _C_P, _C_P, _C_P, _C_P, _C_P,
    _C_P, _C_P, _C_P, _C_P, _C_P, _C_P, _C_P, _C_P,
    _C_N, _C_N, _C_N, _C_N, _C_N, _C_N, _C_N, _C_N,
    _C_N, _C_N, _C_P, _C_P, _C_P, _C_P, _C_P, _C_P,
    _C_P, _C_U|_C_X, _C_U|_C_X, _C_U|_C_X, _C_U|_C_X, _C_U|_C_X, _C_U|_C_X, _C_U,
    _C_U, _C_U, _C_U, _C_U, _C_U, _C_U, _C_U, _C_U,
    _C_U, _C_U, _C_U, _C_U, _C_U, _C_U, _C_U, _C_U,
    _C_U, _C_U, _C_U, _C_P, _C_P, _C_P, _C_P, _C_P,
    _C_P, _C_L|_C_X, _C_L|_C_X, _C_L|_C_X, _C_L|_C_X, _C_L|_C_X, _C_L|_C_X, _C_L,
    _C_L, _C_L, _C_L, _C_L, _C_L, _C_L, _C_L, _C_L,
    _C_L, _C_L, _C_L, _C_L, _C_L, _C_L, _C_L, _C_L,
    _C_L, _C_L, _C_L, _C_P, _C_P, _C_P, _C_P, _C_C,
};

/* ====================================================================
 * libc: assert.h
 * ==================================================================== */
void core_assert_func(const char *file, int line, const char *func, const char *expr)
{
    gw_firmware_abi()->__assert_func(file, line, func, expr);
    while (1) {} /* noreturn */
}

/* ====================================================================
 * libc: setjmp.h — naked tail-call trampolines, see the file header
 * comment for why these can't be plain wrapper functions.
 *
 * gw_firmware_abi() (gw_firmware_abi.h) is itself just
 * `*(uint32_t *)GW_VTOR_ADDRESS + GW_FIRMWARE_ABI_OFFSET`; movw/movt build
 * that same constant inline instead of calling the helper, since a naked
 * function's body may contain nothing but asm. r0 (env) / r1 (val, for
 * longjmp) are never touched, so they reach the real function exactly as
 * the original caller set them up; r2/r3 are free per AAPCS (caller-saved,
 * not yet used for an argument here).
 * ==================================================================== */
__attribute__((naked))
int core_setjmp(jmp_buf env)
{
    (void)env;
    __asm volatile(
        "movw r2, #%[vtor_lo]\n"
        "movt r2, #%[vtor_hi]\n"
        "ldr  r2, [r2]\n"
        "ldr  r1, [r2, %[off]]\n"
        "bx   r1\n"
        :
        : [vtor_lo] "i" (GW_VTOR_ADDRESS & 0xFFFFu),
          [vtor_hi] "i" (GW_VTOR_ADDRESS >> 16),
          [off] "i" (GW_FIRMWARE_ABI_OFFSET + offsetof(gw_firmware_abi_t, setjmp))
    );
}

__attribute__((naked, noreturn))
void core_longjmp(jmp_buf env, int val)
{
    (void)env; (void)val;
    __asm volatile(
        "movw r2, #%[vtor_lo]\n"
        "movt r2, #%[vtor_hi]\n"
        "ldr  r2, [r2]\n"
        "ldr  r3, [r2, %[off]]\n"
        "bx   r3\n"
        :
        : [vtor_lo] "i" (GW_VTOR_ADDRESS & 0xFFFFu),
          [vtor_hi] "i" (GW_VTOR_ADDRESS >> 16),
          [off] "i" (GW_FIRMWARE_ABI_OFFSET + offsetof(gw_firmware_abi_t, longjmp))
    );
}

/* ====================================================================
 * FatFs (ff.h)
 * ==================================================================== */
FRESULT core_f_opendir(DIR *dp, const TCHAR *path)
{
    return gw_firmware_abi()->f_opendir(dp, path);
}
FRESULT core_f_closedir(DIR *dp)
{
    return gw_firmware_abi()->f_closedir(dp);
}
FRESULT core_f_readdir(DIR *dp, FILINFO *fno)
{
    return gw_firmware_abi()->f_readdir(dp, fno);
}

/* ====================================================================
 * G&W hardware: LCD
 * ==================================================================== */
void core_lcd_swap(void)
{
    gw_firmware_abi()->lcd_swap();
}
void *core_lcd_get_active_buffer(void)
{
    return gw_firmware_abi()->lcd_get_active_buffer();
}
void *core_lcd_get_inactive_buffer(void)
{
    return gw_firmware_abi()->lcd_get_inactive_buffer();
}
void *core_lcd_clear_active_buffer(void)
{
    return gw_firmware_abi()->lcd_clear_active_buffer();
}
void *core_lcd_clear_inactive_buffer(void)
{
    return gw_firmware_abi()->lcd_clear_inactive_buffer();
}
void core_lcd_clear_buffers(void)
{
    gw_firmware_abi()->lcd_clear_buffers();
}
void core_lcd_wait_for_vblank(void)
{
    gw_firmware_abi()->lcd_wait_for_vblank();
}
void core_lcd_set_refresh_rate(uint32_t frequency)
{
    gw_firmware_abi()->lcd_set_refresh_rate(frequency);
}
void core_lcd_sync(void)
{
    gw_firmware_abi()->lcd_sync();
}
void core_lcd_clone(void)
{
    gw_firmware_abi()->lcd_clone();
}
bool core_lcd_sleep_while_swap_pending(void)
{
    return gw_firmware_abi()->lcd_sleep_while_swap_pending();
}
uint32_t core_lcd_get_pixel_position(void)
{
    return gw_firmware_abi()->lcd_get_pixel_position();
}
uint32_t core_lcd_is_swap_pending(void)
{
    return gw_firmware_abi()->lcd_is_swap_pending();
}
void core_lcd_backlight_set(uint8_t brightness)
{
    gw_firmware_abi()->lcd_backlight_set(brightness);
}
uint8_t core_lcd_backlight_get(void)
{
    return gw_firmware_abi()->lcd_backlight_get();
}
void core_lcd_backlight_on(void)
{
    gw_firmware_abi()->lcd_backlight_on();
}
void core_lcd_backlight_off(void)
{
    gw_firmware_abi()->lcd_backlight_off();
}
void core_lcd_setup_framebuffers(int lcd_mode)
{
    gw_firmware_abi()->lcd_setup_framebuffers(lcd_mode);
}
void core_lcd_get_bonus_pool(uint8_t **out_ptr, size_t *out_size)
{
    gw_firmware_abi()->lcd_get_bonus_pool(out_ptr, out_size);
}
void core_lcd_set_clut(const uint32_t *clut, uint16_t count)
{
    gw_firmware_abi()->lcd_set_clut(clut, count);
}

/* ====================================================================
 * G&W hardware: audio
 * ==================================================================== */
void core_audio_start_playing(uint16_t length)
{
    gw_firmware_abi()->audio_start_playing(length);
}
int16_t *core_audio_get_active_buffer(void)
{
    return gw_firmware_abi()->audio_get_active_buffer();
}
void core_audio_clear_active_buffer(void)
{
    gw_firmware_abi()->audio_clear_active_buffer();
}
void core_audio_clear_inactive_buffer(void)
{
    gw_firmware_abi()->audio_clear_inactive_buffer();
}
uint16_t core_audio_get_buffer_length(void)
{
    return gw_firmware_abi()->audio_get_buffer_length();
}
void core_audio_clear_buffers(void)
{
    gw_firmware_abi()->audio_clear_buffers();
}
uint16_t core_audio_get_buffer_size(void)
{
    return gw_firmware_abi()->audio_get_buffer_size();
}
void core_audio_start_playing_full_length(uint16_t length)
{
    gw_firmware_abi()->audio_start_playing_full_length(length);
}
uint16_t core_audio_get_buffer_full_length(void)
{
    return gw_firmware_abi()->audio_get_buffer_full_length();
}
void core_audio_stop_playing(void)
{
    gw_firmware_abi()->audio_stop_playing();
}
void core_odroid_audio_mute(bool mute)
{
    gw_firmware_abi()->odroid_audio_mute(mute);
}
void core_odroid_audio_init(int sample_rate)
{
    gw_firmware_abi()->odroid_audio_init(sample_rate);
}
int core_odroid_audio_sample_rate_get(void)
{
    return gw_firmware_abi()->odroid_audio_sample_rate_get();
}
int core_odroid_audio_volume_get(void)
{
    return gw_firmware_abi()->odroid_audio_volume_get();
}
void core_odroid_audio_volume_set(int level)
{
    gw_firmware_abi()->odroid_audio_volume_set(level);
}

/* ====================================================================
 * G&W hardware: allocators
 *
 * All of these route through mem_ctl() (see gw_firmware_abi.h) — kept as
 * separate trampolines/names so core source keeps calling the familiar
 * itc_malloc()/ahb_calloc()/etc. via objcopy --redefine-syms.
 * ==================================================================== */
void *core_itc_malloc(size_t size)
{
    return (void *)gw_firmware_abi()->mem_ctl(GW_MEM_OP_ALLOC, GW_MEM_ITC, 1, size);
}
void *core_itc_calloc(size_t count, size_t size)
{
    return (void *)gw_firmware_abi()->mem_ctl(GW_MEM_OP_ALLOC, GW_MEM_ITC, count, size);
}
void core_itc_init(void)
{
    (void)gw_firmware_abi()->mem_ctl(GW_MEM_OP_INIT, GW_MEM_ITC, 0, 0);
}
size_t core_itc_get_free_size(void)
{
    return (size_t)gw_firmware_abi()->mem_ctl(GW_MEM_OP_FREE_SIZE, GW_MEM_ITC, 0, 0);
}
void *core_ram_malloc(size_t size)
{
    return (void *)gw_firmware_abi()->mem_ctl(GW_MEM_OP_ALLOC, GW_MEM_RAM, 1, size);
}
void *core_ram_calloc(size_t count, size_t size)
{
    return (void *)gw_firmware_abi()->mem_ctl(GW_MEM_OP_ALLOC, GW_MEM_RAM, count, size);
}
size_t core_ram_get_free_size(void)
{
    return (size_t)gw_firmware_abi()->mem_ctl(GW_MEM_OP_FREE_SIZE, GW_MEM_RAM, 0, 0);
}
void *core_dtc_malloc(size_t size)
{
    return (void *)gw_firmware_abi()->mem_ctl(GW_MEM_OP_ALLOC, GW_MEM_DTC, 1, size);
}
void *core_dtc_calloc(size_t count, size_t size)
{
    return (void *)gw_firmware_abi()->mem_ctl(GW_MEM_OP_ALLOC, GW_MEM_DTC, count, size);
}
void core_dtc_init(void)
{
    (void)gw_firmware_abi()->mem_ctl(GW_MEM_OP_INIT, GW_MEM_DTC, 0, 0);
}
size_t core_dtc_get_free_size(void)
{
    return (size_t)gw_firmware_abi()->mem_ctl(GW_MEM_OP_FREE_SIZE, GW_MEM_DTC, 0, 0);
}

/* ====================================================================
 * G&W hardware: RTC. Per-field getters and GW_GetUnixTM/mktime were
 * dropped from the firmware table during external-core development
 * (still ABI v2). Every core reads "now" through core_time() +
 * core_localtime() instead. GW_SetUnixTM (below) stays — writing the
 * RTC has no portable libc equivalent wired into the ABI.
 * Millis/SubSeconds composed from gettimeofday — firmware _gettimeofday
 * is itself backed by GW_GetCurrentMillis(); kept as their own
 * trampolines since struct tm/time_t have no sub-second field.
 * ==================================================================== */
time_t core_time(time_t *t) { return gw_firmware_abi()->time(t); }
uint64_t core_GW_GetCurrentMillis(void)
{
    struct timeval tv;
    if (gw_firmware_abi()->gettimeofday(&tv, NULL) != 0)
        return 0;
    return (uint64_t)tv.tv_sec * 1000ULL + (uint64_t)tv.tv_usec / 1000ULL;
}
uint8_t core_GW_GetCurrentSubSeconds(void)
{
    struct timeval tv;
    if (gw_firmware_abi()->gettimeofday(&tv, NULL) != 0)
        return 0;
    return (uint8_t)((tv.tv_usec * 256L) / 1000000L);
}

/* ====================================================================
 * G&W hardware: watchdog + HAL
 * ==================================================================== */
void     core_wdog_refresh(void) { gw_firmware_abi()->wdog_refresh(); }
void     core_HAL_Delay(uint32_t ms) { gw_firmware_abi()->HAL_Delay(ms); }
uint32_t core_HAL_GetTick(void) { return gw_firmware_abi()->HAL_GetTick(); }

/* ====================================================================
 * retro-go: system
 * ==================================================================== */
void core_odroid_system_init(int app_id, int sample_rate) { gw_firmware_abi()->odroid_system_init(app_id, sample_rate); }

void core_odroid_system_emu_init(state_handler_t load_cb,
                                 state_handler_t save_cb,
                                 screenshot_handler_t screenshot_cb,
                                 shutdown_handler_t shutdown_cb,
                                 sleep_post_wakeup_handler_t sleep_post_wakeup_cb,
                                 sram_save_handler_t sram_save_cb,
                                 cheat_update_handler_t cheat_update_cb)
{
    gw_firmware_abi()->odroid_system_emu_init(load_cb, save_cb, screenshot_cb,
                                              shutdown_cb, sleep_post_wakeup_cb,
                                              sram_save_cb, cheat_update_cb);
}

bool core_odroid_system_emu_load_state(int slot) { return gw_firmware_abi()->odroid_system_emu_load_state(slot); }

rg_app_desc_t *core_odroid_system_get_app(void)
{
    return gw_firmware_abi()->odroid_system_get_app();
}

uint32_t core_dma2d_m2m_rgb565_start(uint32_t src, uint32_t dst, uint16_t width, uint16_t height)
{
    return gw_firmware_abi()->dma2d_m2m_rgb565_start(src, dst, width, height);
}

uint32_t core_dma2d_m2m_rgb565_start_ex(uint32_t src, uint32_t dst, uint16_t width, uint16_t height,
                                        uint16_t src_offset, uint16_t dst_offset)
{
    return gw_firmware_abi()->dma2d_m2m_rgb565_start_ex(src, dst, width, height,
                                                        src_offset, dst_offset);
}

uint32_t core_dma2d_r2m_rgb565_start(uint32_t color, uint32_t dst, uint16_t width, uint16_t height,
                                     uint16_t dst_offset)
{
    return gw_firmware_abi()->dma2d_r2m_rgb565_start(color, dst, width, height, dst_offset);
}

uint32_t core_dma2d_poll(uint32_t timeout_ms)
{
    return gw_firmware_abi()->dma2d_poll(timeout_ms);
}

/* ====================================================================
 * retro-go: input / display
 * ==================================================================== */
void core_odroid_input_read_gamepad(odroid_gamepad_state_t *out_state)
{
    gw_firmware_abi()->odroid_input_read_gamepad(out_state);
}
odroid_battery_state_t core_odroid_input_read_battery(void)
{
    return gw_firmware_abi()->odroid_input_read_battery();
}
odroid_display_scaling_t core_odroid_display_get_scaling_mode(void)
{
    return gw_firmware_abi()->odroid_display_get_scaling_mode();
}
void core_odroid_display_set_scaling_mode(odroid_display_scaling_t mode)
{
    gw_firmware_abi()->odroid_display_set_scaling_mode(mode);
}
/* Real return type is odroid_display_filter_t; ABI forwards it as plain int
 * so this header doesn't have to pull odroid_display.h's enum in — the enum
 * values themselves are ABI-stable (see gw_firmware_abi.h). */
int core_odroid_display_get_filter_mode(void)
{
    return gw_firmware_abi()->odroid_display_get_filter_mode();
}

/* ====================================================================
 * retro-go: overlay / SD / settings
 * ==================================================================== */
int core_odroid_overlay_draw_text(uint16_t x, uint16_t y, uint16_t width,
                                  const char *text, uint16_t color, uint16_t color_bg)
{
    return gw_firmware_abi()->odroid_overlay_draw_text(x, y, width, text, color, color_bg);
}
uint8_t *core_odroid_overlay_cache_file_in_flash(const char *file_path, uint32_t *file_size_p, bool byte_swap)
{
    return gw_firmware_abi()->odroid_overlay_cache_file_in_flash(file_path, file_size_p, byte_swap);
}
size_t core_odroid_overlay_cache_file_in_ram(const char *file_path, uint8_t *dest_address)
{
    return gw_firmware_abi()->odroid_overlay_cache_file_in_ram(file_path, dest_address);
}
int core_odroid_sdcard_mkdir(const char *path) { return gw_firmware_abi()->odroid_sdcard_mkdir(path); }
int32_t core_odroid_settings_app_int32_get(const char *key, int32_t default_value)
{
    return gw_firmware_abi()->odroid_settings_app_int32_get(key, default_value);
}
void core_odroid_settings_app_int32_set(const char *key, int32_t value)
{
    gw_firmware_abi()->odroid_settings_app_int32_set(key, value);
}

/* ====================================================================
 * retro-go: common emulator loop
 * ==================================================================== */
bool core_common_emu_frame_loop(void) { return gw_firmware_abi()->common_emu_frame_loop(); }
void core_common_emu_input_loop(odroid_gamepad_state_t *joystick, odroid_dialog_choice_t *game_options, void_callback_t repaint)
{
    gw_firmware_abi()->common_emu_input_loop(joystick, game_options, repaint);
}
void core_common_emu_input_loop_handle_turbo(odroid_gamepad_state_t *joystick)
{
    gw_firmware_abi()->common_emu_input_loop_handle_turbo(joystick);
}
uint8_t core_common_emu_sound_get_volume(void) { return gw_firmware_abi()->common_emu_sound_get_volume(); }
bool    core_common_emu_sound_loop_is_muted(void) { return gw_firmware_abi()->common_emu_sound_loop_is_muted(); }
void    core_common_emu_sound_sync(bool use_nops) { gw_firmware_abi()->common_emu_sound_sync(use_nops); }
void    core_common_ingame_overlay(void)
{
    gw_firmware_abi()->common_ingame_overlay();
}
/* DWT cycle counter — fixed CMSIS MMIO, no ABI slot (hot path; same
 * addresses as firmware common.c). */
void core_common_emu_enable_dwt_cycles(void)
{
    volatile unsigned int *DEMCR = (volatile unsigned int *)0xE000EDFCu;
    volatile unsigned int *LAR = (volatile unsigned int *)0xE0001FB0u;
    volatile unsigned int *DWT_CYCCNT = (volatile unsigned int *)0xE0001004u;
    volatile unsigned int *DWT_CONTROL = (volatile unsigned int *)0xE0001000u;

    *DEMCR = *DEMCR | 0x01000000u;
    *LAR = 0xC5ACCE55u;
    *DWT_CYCCNT = 0;
    *DWT_CONTROL = *DWT_CONTROL | 1u;
}
unsigned int core_common_emu_get_dwt_cycles(void)
{
    return *(volatile unsigned int *)0xE0001004u;
}
void core_common_emu_clear_dwt_cycles(void)
{
    *(volatile unsigned int *)0xE0001004u = 0;
}

/* ====================================================================
 * v1 append: Mega Drive / gwenesis porting surface
 * ==================================================================== */
void *core_ahb_malloc(size_t size)
{
    return (void *)gw_firmware_abi()->mem_ctl(GW_MEM_OP_ALLOC, GW_MEM_AHB, 1, size);
}
void *core_ahb_calloc(size_t count, size_t size)
{
    return (void *)gw_firmware_abi()->mem_ctl(GW_MEM_OP_ALLOC, GW_MEM_AHB, count, size);
}
size_t core_ahb_get_free_size(void)
{
    return (size_t)gw_firmware_abi()->mem_ctl(GW_MEM_OP_FREE_SIZE, GW_MEM_AHB, 0, 0);
}

uint8_t core_odroid_settings_cpu_oc_level_get(void) { return gw_firmware_abi()->odroid_settings_cpu_oc_level_get(); }
void    core_SystemClock_Config(uint8_t new_oc_level) { gw_firmware_abi()->SystemClock_Config(new_oc_level); }

bool core_get_ofw_is_mario(void) { return gw_firmware_abi()->get_ofw_is_mario(); }

char *core_odroid_system_get_path(int type, const char *romPath)
{
    return gw_firmware_abi()->odroid_system_get_path(type, romPath);
}

/* ====================================================================
 * v2 append: PC Engine / PC Engine CD porting surface
 * ==================================================================== */
unsigned int core_crc32_le(unsigned int crc, const unsigned char *buf, unsigned int len) { return gw_firmware_abi()->crc32_le(crc, buf, len); }
void     core_cpumon_sleep(void) { gw_firmware_abi()->cpumon_sleep(); }
char    *core_strncat(char *dest, const char *src, size_t n) { return gw_firmware_abi()->strncat(dest, src, n); }
bool     core_odroid_settings_ActiveGameGenieCodes_is_enabled(char *game_path, int code_index)
{
    return gw_firmware_abi()->odroid_settings_ActiveGameGenieCodes_is_enabled(game_path, code_index);
}

int core_sscanf(const char *str, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = gw_firmware_abi()->vsscanf(str, fmt, ap);
    va_end(ap);
    return r;
}

/* ====================================================================
 * v2 append: palette settings (external GB/GBC and others)
 * ==================================================================== */
int32_t core_odroid_settings_Palette_get(void) { return gw_firmware_abi()->odroid_settings_Palette_get(); }
void    core_odroid_settings_Palette_set(int32_t value) { gw_firmware_abi()->odroid_settings_Palette_set(value); }

/* strtok keeps a static "where was I" pointer between calls — like memcpy/
 * memset above, this is a real LOCAL implementation, not an ABI trampoline:
 * a single core runs at a time (no threads), so per-core static state is
 * safe, and routing a stateful libc function through the ABI would mean
 * the *firmware's* static buffer gets used, which is shared with whatever
 * the firmware itself last tokenized — silently wrong the moment both
 * sides call strtok in the same frame. Not in
 * gw_core_bridge_redefine_syms.txt for the same reason memcpy isn't. */
static char *saved_strtok;
char *strtok(char *str, const char *delim)
{
    /* This bridge object is exempt from gw_core_bridge_redefine_syms.txt
     * (see cores/_template/Makefile), so a plain strchr(...) call here
     * would emit a real "strchr" symbol reference that nothing in a
     * -nostdlib link resolves — go through the ABI struct field
     * directly instead, exactly like every other trampoline in this
     * file does. */
    const gw_firmware_abi_t *abi = gw_firmware_abi();
    char *s = str ? str : saved_strtok;
    if (!s)
        return NULL;

    while (*s && abi->strchr(delim, *s))
        s++;
    if (!*s) {
        saved_strtok = NULL;
        return NULL;
    }

    char *tok = s;
    while (*s && !abi->strchr(delim, *s))
        s++;
    if (*s) {
        *s = '\0';
        saved_strtok = s + 1;
    } else {
        saved_strtok = NULL;
    }
    return tok;
}

/* ====================================================================
 * Lynx (handy-go) helpers composed from existing ABI entries — no ABI
 * append needed. handy-go's LSS savestate path uses
 * `#define lss_printf(fp, str) (fputs(str, fp) >= 0)` (system.h).
 * lynxdec.cpp calloc()/free() go through the standard AHB trampolines.
 * ==================================================================== */
int core_fputs(const char *s, FILE *stream)
{
    const gw_firmware_abi_t *abi = gw_firmware_abi();
    size_t len = abi->strlen(s);
    return (abi->fwrite(s, 1, len, stream) == len) ? 0 : EOF;
}

/* ====================================================================
 * Atari 2600 (Stella) helpers composed from existing ABI entries —
 * atoi via strtol; strcasecmp/strncasecmp via tolower. No ABI append.
 * ==================================================================== */
int core_atoi(const char *nptr)
{
    return (int)gw_firmware_abi()->strtol(nptr, NULL, 10);
}

int core_strcasecmp(const char *s1, const char *s2)
{
    const gw_firmware_abi_t *abi = gw_firmware_abi();
    while (*s1 && *s2) {
        int c1 = abi->tolower((unsigned char)*s1++);
        int c2 = abi->tolower((unsigned char)*s2++);
        if (c1 != c2)
            return c1 - c2;
    }
    return abi->tolower((unsigned char)*s1) - abi->tolower((unsigned char)*s2);
}

int core_strncasecmp(const char *s1, const char *s2, size_t n)
{
    const gw_firmware_abi_t *abi = gw_firmware_abi();
    while (n-- > 0) {
        int c1 = abi->tolower((unsigned char)*s1++);
        int c2 = abi->tolower((unsigned char)*s2++);
        if (c1 != c2)
            return c1 - c2;
        if (c1 == 0)
            return 0;
    }
    return 0;
}

int core_fputc(int c, FILE *stream)
{
    unsigned char ch = (unsigned char)c;
    return (gw_firmware_abi()->fwrite(&ch, 1, 1, stream) == 1) ? (int)ch : EOF;
}

void core_rewind(FILE *stream)
{
    (void)gw_firmware_abi()->fseek(stream, 0, SEEK_SET);
}

char *core_getenv(const char *name)
{
    (void)name;
    return NULL;
}

unsigned long core_strtoul(const char *nptr, char **endptr, int base)
{
    return (unsigned long)gw_firmware_abi()->strtol(nptr, endptr, base);
}

/* ====================================================================
 * FCEUmm (NES): ranged SD→RAM copy for /cores/nes_fceumm_mappers/mappers.pak blobs.
 * ==================================================================== */
size_t core_rg_storage_copy_file_range_to_ram(char *file_path, uint8_t *ram_dest,
                                              uint32_t offset, uint32_t length,
                                              gw_file_progress_cb_t file_progress_cb)
{
    return gw_firmware_abi()->rg_storage_copy_file_range_to_ram(
        file_path, ram_dest, offset, length, file_progress_cb);
}

/* ====================================================================
 * MSX external core: SHA1 + RAM_EMU bump reset.
 * ==================================================================== */
void core_ram_init(void)
{
    (void)gw_firmware_abi()->mem_ctl(GW_MEM_OP_INIT, GW_MEM_RAM, 0, 0);
}
int8_t core_calculate_sha1_file(const char *file_path, uint8_t *output)
{
    return gw_firmware_abi()->calculate_sha1_file(file_path, output);
}
int8_t core_calculate_sha1_file_limit(const char *file_path, ssize_t max_bytes, uint8_t *output)
{
    return gw_firmware_abi()->calculate_sha1_file_limit(file_path, max_bytes, output);
}
int8_t core_calculate_sha1_hw(const uint8_t *data, size_t len, uint8_t *output)
{
    return gw_firmware_abi()->calculate_sha1_hw(data, len, output);
}

/* libc localtime/gettimeofday — core_time (above) pairs with this one for
 * every "get now as calendar fields" need (time()+localtime(), see the RTC
 * block above). gettimeofday is real RTC access (e.g. MSX Timer / Millis
 * composition above). mktime is not exported: convert
 * "now" with time(); convert an arbitrary time_t with localtime only. */
struct tm *core_localtime(const time_t *timer) { return gw_firmware_abi()->localtime(timer); }
int core_gettimeofday(struct timeval *tv, void *tz)
{
    return gw_firmware_abi()->gettimeofday(tv, tz);
}

rg_stat_t core_rg_storage_stat(const char *path)
{
    return gw_firmware_abi()->rg_storage_stat(path);
}
/* External cores (e.g. PokeMini) call rg_storage_exists for optional BIOS
 * load. Compose from rg_storage_stat — no ABI append. */
bool core_rg_storage_exists(const char *path)
{
    return gw_firmware_abi()->rg_storage_stat(path).exists;
}
bool core_rg_storage_get_adjacent_files(const char *path, char *prev_path, char *next_path)
{
    return gw_firmware_abi()->rg_storage_get_adjacent_files(path, prev_path, next_path);
}
const char *core_rg_basename(const char *path)
{
    return gw_firmware_abi()->rg_basename(path);
}

/* ====================================================================
 * LCD-Game-Emulator (external Game & Watch core): RTC write-back, LCD
 * swap poll, hardware JPEG (background images), LZ4/LZMA ROM unpack.
 * odroid_system_switch_app was already on the ABI but missing a
 * trampoline — first consumer is the GW core on ROM-load failure.
 *
 * JPEG: ABI exposes JPEG_DecodeToFrameInit/ToFrame/GetSize/DeInit
 * directly so the external core's gw_romloader.c is unchanged
 * (redefine-syms still maps those names → core_*).
 * ==================================================================== */
void core_GW_SetUnixTM(struct tm *tm) { gw_firmware_abi()->GW_SetUnixTM(tm); }
uint32_t core_JPEG_DecodeToFrameInit(uint32_t JPEG_Buffer, uint32_t JPEG_Buffer_Size)
{
    return gw_firmware_abi()->JPEG_DecodeToFrameInit(JPEG_Buffer, JPEG_Buffer_Size);
}
uint32_t core_JPEG_DecodeToFrame(uint32_t SrcAddress, uint32_t DestAddress,
                                 uint16_t x, uint16_t y, uint8_t luma_alpha)
{
    return gw_firmware_abi()->JPEG_DecodeToFrame(SrcAddress, DestAddress, x, y, luma_alpha);
}
uint32_t core_JPEG_DecodeGetSize(uint32_t SrcAddress, uint32_t *width, uint32_t *height)
{
    return gw_firmware_abi()->JPEG_DecodeGetSize(SrcAddress, width, height);
}
uint32_t core_JPEG_DecodeDeInit(void)
{
    return gw_firmware_abi()->JPEG_DecodeDeInit();
}
size_t core_lzma_inflate(uint8_t *dst, size_t dst_size, const uint8_t *src, size_t src_size)
{
    return gw_firmware_abi()->lzma_inflate(dst, dst_size, src, src_size);
}
unsigned int core_lz4_uncompress(const void *src, void *dst)
{
    return gw_firmware_abi()->lz4_uncompress(src, dst);
}
unsigned int core_lz4_get_file_size(const void *src)
{
    return gw_firmware_abi()->lz4_get_file_size(src);
}
void core_odroid_system_switch_app(int app)
{
    gw_firmware_abi()->odroid_system_switch_app(app);
    while (1) {} /* noreturn */
}

void core_exit(int status)
{
    (void)status;
    gw_firmware_abi()->odroid_system_switch_app(0);
    while (1) {} /* noreturn */
}

void core_common_emu_frame_loop_reset(void)
{
    gw_firmware_abi()->common_emu_frame_loop_reset();
}

uint32_t core_get_SystemCoreClock(void)
{
    return gw_firmware_abi()->get_SystemCoreClock();
}

uint8_t *core_odroid_overlay_cache_file_in_flash_relocate(
    const char *file_path, uint32_t *file_size_p, bool byte_swap,
    gw_flash_relocate_cb_t relocate_cb)
{
    return gw_firmware_abi()->odroid_overlay_cache_file_in_flash_relocate(
        file_path, file_size_p, byte_swap, relocate_cb);
}

/* ====================================================================
 * v2 append: Music / media
 * ==================================================================== */
void core_pcm_attach(int16_t *ring, int size, volatile uint16_t *head, volatile uint16_t *tail)
{
    gw_firmware_abi()->pcm_attach(ring, size, head, tail);
}
void core_pcm_audio_enable(int on)
{
    gw_firmware_abi()->pcm_audio_enable(on);
}
void core_pcm_audio_set(int vol, int play)
{
    gw_firmware_abi()->pcm_audio_set(vol, play);
}
void core_pcm_audio_setpos(uint32_t samples)
{
    gw_firmware_abi()->pcm_audio_setpos(samples);
}
uint32_t core_pcm_audio_pos(void)
{
    return gw_firmware_abi()->pcm_audio_pos();
}

int core_i18n_get_text_width(const char *text)
{
    return gw_firmware_abi()->i18n_get_text_width(text);
}
int core_i18n_draw_text_line(uint16_t x_pos, uint16_t y_pos, uint16_t width,
                             const char *text, uint16_t color, uint16_t color_bg,
                             char transparent)
{
    return gw_firmware_abi()->i18n_draw_text_line(x_pos, y_pos, width, text,
                                                  color, color_bg, transparent);
}
int core_odroid_overlay_dialog(const char *header, odroid_dialog_choice_t *options,
                               int selected, void_callback_t repaint,
                               odroid_menu_flags_t flags)
{
    return gw_firmware_abi()->odroid_overlay_dialog(header, options, selected,
                                                    repaint, flags);
}
void core_odroid_overlay_draw_logo(uint16_t x_pos, uint16_t y_pos, int16_t logo_idx,
                                   uint16_t color)
{
    gw_firmware_abi()->odroid_overlay_draw_logo(x_pos, y_pos, logo_idx, color);
}
void core_odroid_overlay_draw_battery(odroid_battery_state_t battery, int x, int y)
{
    gw_firmware_abi()->odroid_overlay_draw_battery(battery, x, y);
}
void core_odroid_overlay_clock(int x_pos, int y_pos)
{
    gw_firmware_abi()->odroid_overlay_clock(x_pos, y_pos);
}
void core_sd_io_set_poll(void (*fn)(void))
{
    gw_firmware_abi()->sd_io_set_poll(fn);
}

bool core_rg_storage_scandir(const char *path, rg_scandir_cb_t *callback, void *arg, uint32_t flags)
{
    return gw_firmware_abi()->rg_storage_scandir(path, callback, arg, flags);
}
bool core_rg_storage_delete(const char *path)
{
    return gw_firmware_abi()->rg_storage_delete(path);
}
uint16_t core_get_darken_pixel_d(uint16_t color, uint16_t color1, uint16_t darken)
{
    return gw_firmware_abi()->get_darken_pixel_d(color, color1, darken);
}
int core_i18n_get_text_height(void)
{
    return gw_firmware_abi()->i18n_get_text_height();
}
int core_odroid_overlay_get_font_size(void)
{
    return gw_firmware_abi()->odroid_overlay_get_font_size();
}
int core_odroid_overlay_get_font_width(void)
{
    return gw_firmware_abi()->odroid_overlay_get_font_width();
}
void core_odroid_overlay_draw_fill_rect(int x, int y, int width, int height, uint16_t color)
{
    gw_firmware_abi()->odroid_overlay_draw_fill_rect(x, y, width, height, color);
}
odroid_display_backlight_t core_odroid_display_get_backlight(void)
{
    return gw_firmware_abi()->odroid_display_get_backlight();
}
void core_odroid_display_set_backlight(odroid_display_backlight_t level)
{
    gw_firmware_abi()->odroid_display_set_backlight(level);
}
float core_cosf(float x)
{
    return gw_firmware_abi()->cosf(x);
}
float core_sqrtf(float x)
{
    return gw_firmware_abi()->sqrtf(x);
}
double core_log10(double x)
{
    return gw_firmware_abi()->log10(x);
}

/* ====================================================================
 * v2 append: soft bilinear blit (OpenMV imlib_draw_image)
 * ==================================================================== */
void core_imlib_draw_image(image_t *dst_img, image_t *src_img,
                           int dst_x_start, int dst_y_start, int dst_stride,
                           float x_scale, float y_scale, rectangle_t *roi,
                           int rgb_channel, int alpha,
                           const uint16_t *color_palette,
                           const uint8_t *alpha_palette, image_hint_t hint,
                           imlib_draw_row_callback_t callback,
                           void *dst_row_override)
{
    gw_firmware_abi()->imlib_draw_image(dst_img, src_img,
        dst_x_start, dst_y_start, dst_stride, x_scale, y_scale, roi,
        rgb_channel, alpha, color_palette, alpha_palette, hint,
        callback, dst_row_override);
}

/* ====================================================================
 * Un-renamed libc exports for archives that still call malloc/strlen/...
 * by their real names (notably toolchain libstdc++.a when a core sets
 * CORE_LDLIBS=-lstdc++). Core .o files go through --redefine-syms so they
 * call core_*; this bridge object does NOT, so these wrappers stay as
 * malloc/free/... and satisfy libstdc++ without dragging in newlib.
 * ==================================================================== */
#ifndef GW_CORE_BRIDGE_DISABLE_SDK_MALLOC
void  *malloc(size_t size) { return core_malloc(size); }
void  *calloc(size_t nmemb, size_t size) { return core_calloc(nmemb, size); }
void   free(void *ptr) { core_free(ptr); }
void  *realloc(void *ptr, size_t size) { return core_realloc(ptr, size); }
#endif
void   abort(void) { core_abort(); while (1) {} }
void   exit(int status) { core_exit(status); while (1) {} }
int    memcmp(const void *a, const void *b, size_t n) { return core_memcmp(a, b, n); }
char  *strchr(const char *s, int c) { return core_strchr(s, c); }
int    strcmp(const char *a, const char *b) { return core_strcmp(a, b); }
size_t strlen(const char *s) { return core_strlen(s); }
int    strncmp(const char *a, const char *b, size_t n) { return core_strncmp(a, b, n); }
int    sprintf(char *s, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = gw_firmware_abi()->vsprintf(s, fmt, ap);
    va_end(ap);
    return r;
}
size_t fwrite(const void *ptr, size_t size, size_t nmemb, FILE *stream)
{
    return core_fwrite(ptr, size, nmemb, stream);
}
int    fputs(const char *s, FILE *stream) { return core_fputs(s, stream); }
int    fputc(int c, FILE *stream) { return core_fputc(c, stream); }
void   rewind(FILE *stream) { core_rewind(stream); }
char  *getenv(const char *name) { return core_getenv(name); }
unsigned long strtoul(const char *nptr, char **endptr, int base)
{
    return core_strtoul(nptr, endptr, base);
}

/* ---- ours: derived-blob flash cache + four small slots ---------------
 * A core that decodes or weaves an asset once caches it in external flash
 * under a key and gets a memory-mapped pointer back on every later launch
 * (the arcade master's woven 68000 program, its Z80 flag tables, the
 * YM2610 LFO table). See gw_firmware_abi.h.
 *
 * KEEP THESE RESIDENT. The streaming trampolines run while OSPI is
 * unmapped, so a core that sweeps them into a flash-resident cold section
 * faults on the first blob. They are ~230 bytes in total. */
const uint8_t *core_lookup_data_in_flash(const char *key, uint32_t *size_out)
{
    return gw_firmware_abi()->lookup_data_in_flash(key, size_out);
}
const uint8_t *core_store_data_in_flash(const char *key, const uint8_t *data, uint32_t data_size)
{
    return gw_firmware_abi()->store_data_in_flash(key, data, data_size);
}
void core_store_data_set_progress_cb(void (*cb)(uint32_t done, uint32_t total))
{
    gw_firmware_abi()->store_data_set_progress_cb(cb);
}
bool core_store_data_begin(void *st, const char *key, uint32_t total_size)
{
    return gw_firmware_abi()->store_data_begin(st, key, total_size);
}
bool core_store_data_append(void *st, const uint8_t *buf, uint32_t len)
{
    return gw_firmware_abi()->store_data_append(st, buf, len);
}
const uint8_t *core_store_data_finish(void *st)
{
    return gw_firmware_abi()->store_data_finish(st);
}
void core_store_data_abort(void *st)
{
    gw_firmware_abi()->store_data_abort(st);
}
uint32_t core_flash_cache_usable_size(void)
{
    const gw_firmware_abi_t *abi = gw_firmware_abi();
    if (!abi->flash_cache_usable_size)
        return 0;
    return abi->flash_cache_usable_size();
}
int core_lcd_get_mode(void)
{
    return gw_firmware_abi()->lcd_get_mode();
}
void core_odroid_overlay_draw_progress_bar(const char *header, uint8_t progress)
{
    gw_firmware_abi()->odroid_overlay_draw_progress_bar(header, progress);
}
bool core_odroid_overlay_progress_poll_cancel(void)
{
    const gw_firmware_abi_t *abi = gw_firmware_abi();
    if (!abi->odroid_overlay_progress_poll_cancel)
        return false;
    return abi->odroid_overlay_progress_poll_cancel();
}
bool core_odroid_overlay_draw_progress_bar_cancellable(const char *header, uint8_t progress)
{
    const gw_firmware_abi_t *abi = gw_firmware_abi();
    if (!abi->odroid_overlay_draw_progress_bar_cancellable)
        return true; /* old firmware: keep going */
    return abi->odroid_overlay_draw_progress_bar_cancellable(header, progress);
}
uint8_t *core_odroid_overlay_cache_file_in_flash_cancellable(const char *file_path,
                                                             uint32_t *file_size_p,
                                                             bool byte_swap)
{
    const gw_firmware_abi_t *abi = gw_firmware_abi();
    if (!abi->odroid_overlay_cache_file_in_flash_cancellable)
        return abi->odroid_overlay_cache_file_in_flash(file_path, file_size_p, byte_swap);
    return abi->odroid_overlay_cache_file_in_flash_cancellable(file_path, file_size_p, byte_swap);
}
uint8_t *core_odroid_overlay_cache_file_in_flash_relocate_cancellable(
    const char *file_path, uint32_t *file_size_p, bool byte_swap,
    gw_flash_relocate_cb_t relocate_cb)
{
    const gw_firmware_abi_t *abi = gw_firmware_abi();
    if (!abi->odroid_overlay_cache_file_in_flash_relocate_cancellable)
        return abi->odroid_overlay_cache_file_in_flash_relocate(
            file_path, file_size_p, byte_swap, relocate_cb);
    return abi->odroid_overlay_cache_file_in_flash_relocate_cancellable(
        file_path, file_size_p, byte_swap, relocate_cb);
}
bool core_rg_storage_mkdir(const char *dir)
{
    return gw_firmware_abi()->rg_storage_mkdir(dir);
}
const char *core_rg_dirname(const char *path)
{
    return gw_firmware_abi()->rg_dirname(path);
}

/* File-manager helpers (appended to the ABI after the v2 cancellable-cache block).
 * Older firmware ends its table before them, and whatever follows the table in flash is
 * not guaranteed to be NULL, so check `size` before reading the slot. */
#define CORE_ABI_HAS(field) \
    (gw_firmware_abi()->size >= offsetof(gw_firmware_abi_t, field) + sizeof(void *) && \
     gw_firmware_abi()->field != NULL)
bool core_rg_storage_rename(const char *old_path, const char *new_path)
{
    if (!CORE_ABI_HAS(rg_storage_rename))
        return false;
    return gw_firmware_abi()->rg_storage_rename(old_path, new_path);
}
bool core_rg_storage_free_space(const char *path, uint64_t *free_bytes, uint64_t *total_bytes)
{
    if (!CORE_ABI_HAS(rg_storage_free_space))
        return false;
    return gw_firmware_abi()->rg_storage_free_space(path, free_bytes, total_bytes);
}
