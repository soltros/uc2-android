/* Portable guest ABI for non-x86 hosts (arm64 Android).
 *
 * Same contract as guest.h (API version 5), but the guest x87/SSE state is
 * kept entirely in GuestContext and the helpers compute in plain C double /
 * float. Simplified on purpose, like the other Android recomp ports: x87
 * arithmetic is evaluated in binary64 (matching the Windows default 53-bit
 * x87 precision), MXCSR rounding/FTZ/DAZ and sticky exception flags are not
 * modelled, and x87 exceptions are masked. Physical stack layout, tags,
 * TOP, FIP/FDP-free environment images and MMX aliasing are the same as on
 * x86. */
#ifndef UC2RT_GUEST_PORTABLE_H
#define UC2RT_GUEST_PORTABLE_H

#include <math.h>
#include <setjmp.h>
#include <stdint.h>
#include <string.h>
#ifdef UC2_DBG_WATCH
#include <stdio.h>
#define UC2_DBG_WATCH_HOOK(a, v) do { if ((a) == (uint32_t)(UC2_DBG_WATCH)) fprintf(stderr, "DBG store %s %08x\n", __func__, (unsigned)(v)); } while (0)
#else
#define UC2_DBG_WATCH_HOOK(a, v) ((void)0)
#endif

#include "sse_portable.h"

typedef double uc2_real;

#ifdef __cplusplus
extern "C" {
static_assert(sizeof(double) == 8, "double is the portable x87 value type");
#else
_Static_assert(sizeof(double) == 8, "double is the portable x87 value type");
#endif

/* ---- Guest CPU state ---------------------------------------------------- */

enum { EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI };

typedef union { float f[4]; uint32_t u[4]; uint64_t q[2]; } uc2_xmm;

typedef struct GuestContext {
  uint32_t r[8];
  uint8_t cf, pf, af, zf, sf, of, df;
  uint32_t eflags_rest;
  double st[8]; uint32_t ftop; uint16_t fcw, fsw, ftw;
  uc2_xmm xmm[8];
  uint32_t mxcsr;
  uint64_t mm[8];
  uint32_t fs_base;
  uint32_t eip;
  volatile uint32_t preempt;
} GuestContext;

/* ---- Guest memory ------------------------------------------------------- */

extern uint8_t *uc2_mem;

typedef uint8_t  uc2_u8u  __attribute__((aligned(1), may_alias));
typedef uint16_t uc2_u16u __attribute__((aligned(1), may_alias));
typedef uint32_t uc2_u32u __attribute__((aligned(1), may_alias));
typedef uint64_t uc2_u64u __attribute__((aligned(1), may_alias));
typedef float    uc2_f32u __attribute__((aligned(1), may_alias));
typedef double   uc2_f64u __attribute__((aligned(1), may_alias));

#define M8(a)   (*(uc2_u8u *)(uc2_mem + (uint32_t)(a)))
#define M16(a)  (*(uc2_u16u *)(uc2_mem + (uint32_t)(a)))
#define M32(a)  (*(uc2_u32u *)(uc2_mem + (uint32_t)(a)))
#define M64(a)  (*(uc2_u64u *)(uc2_mem + (uint32_t)(a)))

#define UC2_MMIO_BASE 0xFD000000u
#define UC2_ST_(bits, ty, a, v)                                                      \
  do {                                                                               \
    uint32_t uc2_sa_ = (uint32_t)(a);                                                \
    ty uc2_sv_ = (ty)(v);                                                            \
    M##bits(uc2_sa_) = uc2_sv_;                                                      \
    if (__builtin_expect(uc2_sa_ >= UC2_MMIO_BASE, 0))                               \
      uc2_mmio_write(uc2_sa_, (uint32_t)uc2_sv_, (bits) / 8);                         \
    UC2_DBG_WATCH_HOOK(uc2_sa_, (uint32_t)uc2_sv_);                                   \
  } while (0)
#define UC2_ST8(a, v)  UC2_ST_(8, uint8_t, a, v)
#define UC2_ST16(a, v) UC2_ST_(16, uint16_t, a, v)
#define UC2_ST32(a, v) UC2_ST_(32, uint32_t, a, v)
#define MF32(a) (*(uc2_f32u *)(uc2_mem + (uint32_t)(a)))
#define MF64(a) (*(uc2_f64u *)(uc2_mem + (uint32_t)(a)))

#define MA8(a)  ((uint8_t  *)(uc2_mem + (uint32_t)(a)))
#define MA16(a) ((uint16_t *)(uc2_mem + (uint32_t)(a)))
#define MA32(a) ((uint32_t *)(uc2_mem + (uint32_t)(a)))
#define MA64(a) ((uint64_t *)(uc2_mem + (uint32_t)(a)))

/* Guest memory holds the 10-byte x87 image; the guest stack holds numeric
 * values so generated C can do ordinary double arithmetic on them. */
static inline double uc2_p80_img_to_ld(const uint8_t *b) {
  uint64_t mant;
  uint16_t se;
  memcpy(&mant, b, 8);
  memcpy(&se, b + 8, 2);
  const int sign = se >> 15, exp = se & 0x7FFF;
  double v;
  if (exp == 0 && mant == 0) return sign ? -0.0 : 0.0;
  if (exp == 0x7FFF) v = (mant << 1) ? (double)NAN : (double)INFINITY;
  else v = ldexp((double)mant, (exp ? exp : 1) - 16383 - 63);
  return sign ? -v : v;
}
static inline void uc2_ld_to_p80_img(double v, uint8_t *b) {
  uint64_t mant = 0;
  uint16_t se = signbit(v) ? 0x8000u : 0u;
  if (v != v) { se |= 0x7FFFu; mant = 0xC000000000000000ull; }
  else if (isinf(v)) { se |= 0x7FFFu; mant = 0x8000000000000000ull; }
  else if (v != 0) {
    int e;
    double m = frexp(fabs(v), &e);
    mant = (uint64_t)ldexp(m, 64);
    se |= (uint16_t)(e + 16382);
  }
  memcpy(b, &mant, 8);
  memcpy(b + 8, &se, 2);
}
static inline double uc2_ld80(uint32_t a) {
  uint8_t b[10];
  memcpy(b, uc2_mem + a, 10);
  return uc2_p80_img_to_ld(b);
}
static inline void uc2_st80(uint32_t a, double v) {
  uint8_t b[10];
  uc2_ld_to_p80_img(v, b);
  memcpy(uc2_mem + a, b, 10);
}

/* ---- Flags -------------------------------------------------------------- */

static inline uint8_t uc2_parity(uint32_t v) {
  return (uint8_t)(!(__builtin_popcount(v & 0xFFu) & 1));
}
static inline uint32_t uc2_eflags_get(const GuestContext *c) {
  return (c->eflags_rest & ~0xCD5u) | 0x2u
       | (uint32_t)c->cf | ((uint32_t)c->pf << 2) | ((uint32_t)c->af << 4)
       | ((uint32_t)c->zf << 6) | ((uint32_t)c->sf << 7)
       | ((uint32_t)c->df << 10) | ((uint32_t)c->of << 11);
}
static inline void uc2_eflags_set(GuestContext *c, uint32_t v) {
  c->cf = v & 1; c->pf = (v >> 2) & 1; c->af = (v >> 4) & 1; c->zf = (v >> 6) & 1;
  c->sf = (v >> 7) & 1; c->df = (v >> 10) & 1; c->of = (v >> 11) & 1;
  c->eflags_rest = v & ~0xCD5u;
}

/* ---- Host FP control (no host FPU state is used on this path) ----------- */

#ifdef __cplusplus
#define UC2_TLS thread_local
#else
#define UC2_TLS _Thread_local
#endif
static UC2_TLS uint32_t uc2_portable_host_mxcsr = 0x1F80u;

static inline void uc2_set_host_fcw(uint16_t fcw) { (void)fcw; }
static inline void uc2_set_host_mxcsr(uint32_t v) { uc2_portable_host_mxcsr = v; }

/* ---- x87 value helpers (numeric values in st[]) ------------------------- */

static inline double uc2_lv(double v) { return (double)v; }
static inline double uc2_mk(double v) { return (double)v; }

/* ---- x87 helpers --------------------------------------------------------- */

#define UC2_FSW_IE 0x0001u
#define UC2_FSW_SF 0x0040u
#define UC2_FSW_ES 0x0080u
#define UC2_FSW_C0 0x0100u
#define UC2_FSW_C1 0x0200u
#define UC2_FSW_C2 0x0400u
#define UC2_FSW_C3 0x4000u
#define UC2_FSW_CC 0x4700u
#define UC2_FSW_B  0x8000u

#define UC2_ST(c, i) ((c)->st[((c)->ftop + (uint32_t)(i)) & 7u])

static inline uint32_t uc2_x87_phys(const GuestContext *c, uint32_t i) {
  return (c->ftop + i) & 7u;
}
static inline uint32_t uc2_x87_full(const GuestContext *c, uint32_t i) {
  return ((uint32_t)c->ftw >> uc2_x87_phys(c, i)) & 1u;
}
static inline double uc2_x87_indefinite(void) { return (double)NAN; }
static inline void uc2_x87_set_c1(GuestContext *c, uint32_t v) {
  c->fsw = (uint16_t)((c->fsw & ~UC2_FSW_C1) | (v ? UC2_FSW_C1 : 0u));
}
static inline void uc2_x87_set_cc(GuestContext *c, uint32_t w) {
  c->fsw = (uint16_t)((c->fsw & ~UC2_FSW_CC) | (w & UC2_FSW_CC));
}
static inline void uc2_x87_set_cc_bits(GuestContext *c, uint32_t w, uint32_t mask) {
  c->fsw = (uint16_t)((c->fsw & ~mask) | (w & mask));
}
static inline void uc2_x87_stack_fault(GuestContext *c, uint32_t overflow) {
  c->fsw = (uint16_t)((c->fsw & ~UC2_FSW_C1) | UC2_FSW_IE | UC2_FSW_SF | (overflow ? UC2_FSW_C1 : 0u));
}
static inline void uc2_x87_put(GuestContext *c, uint32_t i, double v) {
  uint32_t p = uc2_x87_phys(c, i);
  c->st[p] = v;
  c->ftw = (uint16_t)(c->ftw | (1u << p));
}
static inline double uc2_x87_get(GuestContext *c, uint32_t i) {
  if (__builtin_expect(uc2_x87_full(c, i), 1)) return UC2_ST(c, i);
  uc2_x87_stack_fault(c, 0);
  return uc2_x87_indefinite();
}
static inline uint32_t uc2_x87_have(GuestContext *c, uint32_t a, uint32_t b) {
  if (__builtin_expect(uc2_x87_full(c, a) & uc2_x87_full(c, b), 1)) return 1;
  uc2_x87_stack_fault(c, 0);
  return 0;
}
static inline uint32_t uc2_x87_need(GuestContext *c, uint32_t d, uint32_t a, uint32_t b) {
  if (__builtin_expect(uc2_x87_have(c, a, b), 1)) return 1;
  uc2_x87_put(c, d, uc2_x87_indefinite());
  return 0;
}
static inline uint32_t uc2_x87_push(GuestContext *c) {
  uint32_t p = (c->ftop - 1u) & 7u;
  c->ftop = p;
  if (__builtin_expect(!((c->ftw >> p) & 1u), 1)) {
    c->ftw = (uint16_t)(c->ftw | (1u << p));
    uc2_x87_set_c1(c, 0);
    return 1;
  }
  uc2_x87_stack_fault(c, 1);
  c->st[p] = uc2_x87_indefinite();
  return 0;
}
static inline void uc2_x87_pop(GuestContext *c) {
  c->ftw = (uint16_t)(c->ftw & ~(1u << c->ftop));
  c->ftop = (c->ftop + 1u) & 7u;
}
static inline void uc2_x87_ffree(GuestContext *c, uint32_t i) {
  c->ftw = (uint16_t)(c->ftw & ~(1u << uc2_x87_phys(c, i)));
}
static inline void uc2_x87_fxch(GuestContext *c, uint32_t i) {
  double a = uc2_x87_get(c, 0), b = uc2_x87_get(c, i);
  uc2_x87_put(c, 0, b);
  uc2_x87_put(c, i, a);
  uc2_x87_set_c1(c, 0);
}

static inline uint16_t uc2_fpu_fnstsw(void) { return 0; }
static inline void uc2_fpu_fnclex(void) {}
static inline uint16_t uc2_x87_fsw(const GuestContext *c) {
  uint32_t s = (c->fsw & (0xFFu | UC2_FSW_CC)) | ((c->ftop & 7u) << 11);
  if (s & UC2_FSW_ES) s |= UC2_FSW_B;
  return (uint16_t)s;
}
static inline void uc2_x87_fldcw(GuestContext *c, uint16_t v) {
  c->fcw = (uint16_t)((v & 0x1F3Fu) | 0x40u);
}
static inline void uc2_x87_fnclex(GuestContext *c) {
  c->fsw = (uint16_t)(c->fsw & 0x7F00u);
}
static inline void uc2_x87_fninit(GuestContext *c) {
  uc2_x87_fldcw(c, 0x037F);
  c->fsw = 0;
  c->ftw = 0;
  c->ftop = 0;
}

/* x87 math: binary64 approximations (rounding mode ignored). */
static inline double uc2_fpu_fsqrt(double x) {
  double d = uc2_lv(x);
  return uc2_mk(sqrt(d));
}
static inline double uc2_fpu_frndint(double x) {
  double d = uc2_lv(x), r;
  if (!(d == d) || isinf(d)) return x;
  r = rint(d);
  return uc2_mk(r);
}
static inline double uc2_fpu_f2xm1(double x) { return uc2_mk(exp2(uc2_lv(x)) - 1.0); }
static inline double uc2_fpu_fscale(double x, double y) {
  double d = uc2_lv(x), e = uc2_lv(y);
  if (!(e == e)) return uc2_mk(d + e);
  if (e > 5000) e = 5000;
  if (e < -5000) e = -5000;
  return uc2_mk(ldexp(d, (int)e));
}
static inline double uc2_fpu_fpatan(double x, double y) {
  return uc2_mk(atan2(uc2_lv(y), uc2_lv(x)));
}
static inline double uc2_fpu_fyl2x(double x, double y) {
  return uc2_mk(uc2_lv(y) * log2(uc2_lv(x)));
}
static inline double uc2_fpu_fyl2xp1(double x, double y) {
  return uc2_mk(uc2_lv(y) * log2(uc2_lv(x) + 1.0));
}
static inline double uc2_fpu_fldpi(void) { return uc2_mk(3.141592653589793238462643383279502884); }
static inline double uc2_fpu_fldl2e(void) { return uc2_mk(1.442695040888963407359924681001892137); }
static inline double uc2_fpu_fldl2t(void) { return uc2_mk(3.321928094887362347870319429489390176); }
static inline double uc2_fpu_fldlg2(void) { return uc2_mk(0.301029995663981195213738894724493027); }
static inline double uc2_fpu_fldln2(void) { return uc2_mk(0.693147180559945309417232121458176568); }

static inline int64_t uc2_pfist(double x, double lo, double hi, int64_t indef) {
  double d = uc2_lv(x);
  if (!(d == d)) return indef;
  double r = rint(d);
  if (r < lo || r > hi) return indef;
  return (int64_t)r;
}
static inline int16_t uc2_fpu_fist16(double x) { return (int16_t)uc2_pfist(x, -32768.0, 32767.0, (int64_t)INT16_MIN); }
static inline int32_t uc2_fpu_fist32(double x) { return (int32_t)uc2_pfist(x, -2147483648.0, 2147483647.0, (int64_t)INT32_MIN); }
static inline int64_t uc2_fpu_fist64(double x) { return uc2_pfist(x, -9223372036854775808.0, 9223372036854775807.0, INT64_MIN); }

static inline uint16_t uc2_pcom(double a, double b) {
  if (a != a || b != b) return (uint16_t)(UC2_FSW_C0 | UC2_FSW_C2 | UC2_FSW_C3);
  if (a > b) return 0;
  if (a < b) return UC2_FSW_C0;
  return UC2_FSW_C3;
}
static inline uint16_t uc2_fpu_fcom(double x, double y) { return uc2_pcom(uc2_lv(x), uc2_lv(y)); }
static inline uint16_t uc2_fpu_fucom(double x, double y) { return uc2_pcom(uc2_lv(x), uc2_lv(y)); }
static inline uint16_t uc2_fpu_ftst(double x) { return uc2_pcom(uc2_lv(x), 0.0); }

#define UC2_PMEM_OP(name, expr)                                                   \
  static inline double name(double x, uint32_t a) {                     \
    double l = uc2_lv(x), r;                                                      \
    r = (double)(MF32(a));                                                        \
    return uc2_mk(expr);                                                          \
  }
#define UC2_PMEM_OP64(name, expr)                                                 \
  static inline double name##_m64(double x, uint32_t a) {               \
    double l = uc2_lv(x), r = MF64(a);                                            \
    return uc2_mk(expr);                                                          \
  }
#define UC2_PMEM_BOTH(op, expr)                                                   \
  static inline double uc2_fpu_##op##_m32(double x, uint32_t a) {       \
    double l = uc2_lv(x), r = (double)MF32(a);                                    \
    return uc2_mk(expr);                                                          \
  }                                                                               \
  static inline double uc2_fpu_##op##_m64(double x, uint32_t a) {       \
    double l = uc2_lv(x), r = MF64(a);                                            \
    return uc2_mk(expr);                                                          \
  }
UC2_PMEM_BOTH(fadd, l + r)
UC2_PMEM_BOTH(fsub, l - r)
UC2_PMEM_BOTH(fsubr, r - l)
UC2_PMEM_BOTH(fmul, l * r)
UC2_PMEM_BOTH(fdiv, l / r)
UC2_PMEM_BOTH(fdivr, r / l)
#undef UC2_PMEM_BOTH
#undef UC2_PMEM_OP
#undef UC2_PMEM_OP64

static inline uint16_t uc2_fpu_fcom_m32(double x, uint32_t a) { return uc2_pcom(uc2_lv(x), (double)MF32(a)); }
static inline uint16_t uc2_fpu_fcom_m64(double x, uint32_t a) { return uc2_pcom(uc2_lv(x), MF64(a)); }

#define UC2_X87_UNORDERED (UC2_FSW_C0 | UC2_FSW_C2 | UC2_FSW_C3)

static inline void uc2_x87_fxam(GuestContext *c) {
  uint32_t w = 0;
  if (!uc2_x87_full(c, 0)) {
    w = UC2_FSW_C3 | UC2_FSW_C0;
  } else {
    const double v = UC2_ST(c, 0);
    if (signbit(v)) w |= UC2_FSW_C1;
    if (isnan(v)) w |= UC2_FSW_C0;
    else if (isinf(v)) w |= UC2_FSW_C2 | UC2_FSW_C0;
    else if (v == 0) w |= UC2_FSW_C3;
    else if (fabs(v) < ldexp(1.0, -16382)) w |= UC2_FSW_C3 | UC2_FSW_C2;
    else w |= UC2_FSW_C2;
  }
  uc2_x87_set_cc(c, w);
}
static inline uint32_t uc2_x87_need_c2(GuestContext *c, uint32_t d, uint32_t a, uint32_t b) {
  if (__builtin_expect(uc2_x87_need(c, d, a, b), 1)) return 1;
  c->fsw = (uint16_t)(c->fsw & ~UC2_FSW_C2);
  return 0;
}
static inline uint32_t uc2_x87_two_results(GuestContext *c, uint32_t c2) {
  uint32_t under = !uc2_x87_full(c, 0), over = uc2_x87_full(c, 7);
  if (__builtin_expect(!(under | over), 1)) return 1;
  uc2_x87_put(c, 0, uc2_x87_indefinite());
  c->ftop = (c->ftop - 1u) & 7u;
  uc2_x87_put(c, 0, uc2_x87_indefinite());
  uc2_x87_stack_fault(c, !under);
  if (c2) c->fsw = (uint16_t)(c->fsw & ~UC2_FSW_C2);
  return 0;
}
static inline void uc2_x87_fsin(GuestContext *c) {
  if (!uc2_x87_need_c2(c, 0, 0, 0)) return;
  double d = uc2_lv(UC2_ST(c, 0));
  if (fabs(d) < 9223372036854775808.0) {
    UC2_ST(c, 0) = uc2_mk(sin(d));
    uc2_x87_set_cc_bits(c, 0, UC2_FSW_C1 | UC2_FSW_C2);
  } else {
    uc2_x87_set_cc_bits(c, UC2_FSW_C2, UC2_FSW_C1 | UC2_FSW_C2);
  }
}
static inline void uc2_x87_fcos(GuestContext *c) {
  if (!uc2_x87_need_c2(c, 0, 0, 0)) return;
  double d = uc2_lv(UC2_ST(c, 0));
  if (fabs(d) < 9223372036854775808.0) {
    UC2_ST(c, 0) = uc2_mk(cos(d));
    uc2_x87_set_cc_bits(c, 0, UC2_FSW_C1 | UC2_FSW_C2);
  } else {
    uc2_x87_set_cc_bits(c, UC2_FSW_C2, UC2_FSW_C1 | UC2_FSW_C2);
  }
}
static inline void uc2_x87_fsincos(GuestContext *c) {
  if (!uc2_x87_two_results(c, 1)) return;
  double d = uc2_lv(UC2_ST(c, 0));
  if (fabs(d) < 9223372036854775808.0) {
    double sn = uc2_mk(sin(d)), cs = uc2_mk(cos(d));
    UC2_ST(c, 0) = sn;
    if (uc2_x87_push(c)) UC2_ST(c, 0) = cs;
    uc2_x87_set_cc_bits(c, 0, UC2_FSW_C1 | UC2_FSW_C2);
  } else {
    uc2_x87_set_cc_bits(c, UC2_FSW_C2, UC2_FSW_C1 | UC2_FSW_C2);
  }
}
static inline void uc2_x87_fptan(GuestContext *c) {
  if (!uc2_x87_two_results(c, 1)) return;
  double d = uc2_lv(UC2_ST(c, 0));
  if (fabs(d) < 9223372036854775808.0) {
    UC2_ST(c, 0) = uc2_mk(tan(d));
    if (uc2_x87_push(c)) UC2_ST(c, 0) = uc2_mk(1.0);
    uc2_x87_set_cc_bits(c, 0, UC2_FSW_C1 | UC2_FSW_C2);
  } else {
    uc2_x87_set_cc_bits(c, UC2_FSW_C2, UC2_FSW_C1 | UC2_FSW_C2);
  }
}
static inline uint32_t uc2_x87_is_nan(const double *v) {
  return (uint32_t)isnan(*v);
}
static inline void uc2_x87_fprem_cc(GuestContext *c, double r, uint16_t w) {
  UC2_ST(c, 0) = r;
  uint32_t mask = uc2_x87_is_nan(&r) ? (UC2_FSW_C1 | UC2_FSW_C2) : UC2_FSW_CC;
  uc2_x87_set_cc_bits(c, w, mask);
}
static inline void uc2_pfprem(GuestContext *c, int ieee) {
  if (!uc2_x87_need_c2(c, 0, 0, 1)) return;
  double a = uc2_lv(UC2_ST(c, 0)), b = uc2_lv(UC2_ST(c, 1));
  double q = (a == a && b == b && b != 0 && !isinf(a) && !isinf(b))
               ? (ieee ? nearbyint(a / b) : trunc(a / b)) : NAN;
  double r = uc2_mk(ieee ? remainder(a, b) : fmod(a, b));
  uint16_t w = 0;
  if (q == q) {
    double aq = fabs(q);
    uint64_t qi = aq < 4.0e18 ? (uint64_t)aq : 7u;
    if ((qi >> 2) & 1u) w |= UC2_FSW_C0;
    if ((qi >> 1) & 1u) w |= UC2_FSW_C3;
    if (qi & 1u) w |= UC2_FSW_C1;
  } else {
    w = UC2_FSW_C2;
  }
  uc2_x87_fprem_cc(c, r, w);
}
static inline void uc2_x87_fprem(GuestContext *c) { uc2_pfprem(c, 0); }
static inline void uc2_x87_fprem1(GuestContext *c) { uc2_pfprem(c, 1); }
static inline void uc2_x87_fxtract(GuestContext *c) {
  if (!uc2_x87_two_results(c, 0)) return;
  double d = uc2_lv(UC2_ST(c, 0));
  double ex = d, sig = d;
  if (d == d && !isinf(d) && d != 0) {
    int e;
    double m = frexp(fabs(d), &e);
    sig = m * 2.0;
    if (signbit(d)) sig = -sig;
    ex = (double)(e - 1);
  }
  UC2_ST(c, 0) = uc2_mk(ex);
  if (uc2_x87_push(c)) UC2_ST(c, 0) = uc2_mk(sig);
}

/* Environment (portable: x87 stack images live in ctx->st). */
static inline uint16_t uc2_x87_tag_word(const GuestContext *c) {
  uint32_t t = 0;
  for (uint32_t p = 0; p < 8; p++) {
    uint32_t tag;
    if (!((c->ftw >> p) & 1u)) {
      tag = 3;
    } else {
      const double v = c->st[p];
      if (isnan(v) || isinf(v)) tag = 2;
      else if (v == 0) tag = 1;
      else if (fabs(v) < ldexp(1.0, -16382)) tag = 2;
      else tag = 0;
    }
    t |= tag << (2 * p);
  }
  return (uint16_t)t;
}
static inline void uc2_x87_store_env(GuestContext *c, uint32_t a) {
  M32(a + 0) = 0xFFFF0000u | c->fcw;
  M32(a + 4) = 0xFFFF0000u | uc2_x87_fsw(c);
  M32(a + 8) = 0xFFFF0000u | uc2_x87_tag_word(c);
  M32(a + 12) = 0;
  M32(a + 16) = 0;
  M32(a + 20) = 0;
  M32(a + 24) = 0xFFFF0000u;
}
static inline void uc2_x87_load_env(GuestContext *c, uint32_t a) {
  uc2_x87_fldcw(c, M16(a + 0));
  uc2_fpu_fnclex();
  c->fsw = M16(a + 4);
  c->ftop = (c->fsw >> 11) & 7u;
  uint32_t t = M16(a + 8), ftw = 0;
  for (uint32_t p = 0; p < 8; p++)
    if (((t >> (2 * p)) & 3u) != 3u) ftw |= 1u << p;
  c->ftw = (uint16_t)ftw;
}
static inline void uc2_x87_fnstenv(GuestContext *c, uint32_t a) {
  uc2_x87_store_env(c, a);
  uc2_x87_fldcw(c, (uint16_t)(c->fcw | 0x3Fu));
}
static inline void uc2_x87_fldenv(GuestContext *c, uint32_t a) { uc2_x87_load_env(c, a); }
static inline void uc2_x87_fnsave(GuestContext *c, uint32_t a) {
  uc2_x87_store_env(c, a);
  for (uint32_t i = 0; i < 8; i++) {
    uint8_t b[10];
    uc2_ld_to_p80_img(UC2_ST(c, i), b);
    memcpy(uc2_mem + a + 28 + 10 * i, b, 10);
  }
  uc2_x87_fninit(c);
}
static inline void uc2_x87_frstor(GuestContext *c, uint32_t a) {
  uc2_x87_load_env(c, a);
  for (uint32_t i = 0; i < 8; i++) {
    uint8_t b[10];
    memcpy(b, uc2_mem + a + 28 + 10 * i, 10);
    UC2_ST(c, i) = uc2_p80_img_to_ld(b);
  }
}

/* ---- Runtime-provided functions ----------------------------------------- */

void uc2_call_indirect(GuestContext *c, uint32_t target);
void uc2_jump_indirect(GuestContext *c, uint32_t target);
void uc2_kernel_call(GuestContext *c, uint32_t ordinal);
void uc2_unimpl(GuestContext *c, uint32_t addr, const char *what);
void uc2_privileged(GuestContext *c, uint32_t addr, const char *what);
void uc2_port_in(GuestContext *c, uint32_t addr, uint16_t port, int size);
void uc2_port_out(GuestContext *c, uint32_t addr, uint16_t port, int size);
void uc2_store_table(GuestContext *c, uint32_t addr, uint32_t ea, int which);
void uc2_interrupt(GuestContext *c, uint32_t addr, uint8_t vector);
void uc2_cpuid(GuestContext *c);
uint64_t uc2_rdtsc(GuestContext *c);
void uc2_ret_mismatch(GuestContext *c, uint32_t expected, uint32_t got);
void uc2_hle(GuestContext *c, uint32_t addr, const char *name);
void uc2_set_if(GuestContext *c, uint32_t addr, uint32_t on);
void uc2_safepoint(GuestContext *c);
void uc2_mmio_write(uint32_t addr, uint32_t value, int size);

typedef struct UC2Landing {
  jmp_buf jb;
  uint32_t entry_esp;
  uint32_t target;
  void *saved;
} UC2Landing;
void uc2_land_push(GuestContext *ctx, UC2Landing *l);
void uc2_land_resume(GuestContext *ctx, UC2Landing *l);

typedef void (*uc2_fn)(GuestContext *);
typedef struct { uint32_t addr; uc2_fn fn; } UC2FuncEntry;

extern const UC2FuncEntry uc2_func_table[];
extern const uint32_t uc2_func_count;
extern const uint32_t uc2_eh_continuations[];
extern const uint32_t uc2_eh_continuation_count;

/* ---- SSE/MMX helpers ----------------------------------------------------- */

static inline __m128 uc2_xmm_ld(const GuestContext *c, uint32_t i) {
  return _mm_loadu_ps(c->xmm[i].f);
}
static inline void uc2_xmm_st(GuestContext *c, uint32_t i, __m128 v) {
  _mm_storeu_ps(c->xmm[i].f, v);
}
static inline __m128 uc2_ld128(uint32_t a) {
  __m128 v;
  memcpy(&v, uc2_mem + a, 16);
  return v;
}
static inline __m128 uc2_ld32ps(uint32_t a) {
  uint32_t v = M32(a);
  __m128 r = {0, 0, 0, 0};
  memcpy(&r, &v, 4);
  return r;
}
static inline __m128 uc2_ld64ps(uint32_t a) {
  uint64_t v = M64(a);
  __m128 r = {0, 0, 0, 0};
  memcpy(&r, &v, 8);
  return r;
}
static inline uc2_xmm uc2_ldx(uint32_t a) {
  uc2_xmm v;
  memcpy(&v, uc2_mem + a, 16);
  return v;
}
static inline void uc2_stx(uint32_t a, uc2_xmm v) { memcpy(uc2_mem + a, &v, 16); }
static inline void uc2_sse_align16(GuestContext *c, uint32_t addr, uint32_t a) {
  if (__builtin_expect(a & 15u, 0)) uc2_unimpl(c, addr, "#GP misaligned");
}
static inline void uc2_sse_ldmxcsr(GuestContext *c, uint32_t addr, uint32_t v) {
  if (__builtin_expect(v & 0xFFFF0000u, 0)) {
    uc2_unimpl(c, addr, "ldmxcsr #GP");
    return;
  }
  c->mxcsr = v;
  uc2_set_host_mxcsr(v);
}
static inline uint32_t uc2_sse_stmxcsr(void) { return uc2_portable_host_mxcsr; }

#if defined(__aarch64__)
#define UC2_PSS_PS(name, op)                                               \
  static inline __m128 uc2_sse_##name##ps(__m128 d, __m128 s) {            \
    return op(d, s);                                                       \
  }
#define UC2_PSS_SS(name, expr)                                             \
  static inline __m128 uc2_sse_##name##ss(__m128 d, __m128 s) {            \
    float x = vgetq_lane_f32(d, 0), y = vgetq_lane_f32(s, 0);              \
    return vsetq_lane_f32((expr), d, 0);                                   \
  }
UC2_PSS_PS(add, vaddq_f32)
UC2_PSS_PS(sub, vsubq_f32)
UC2_PSS_PS(mul, vmulq_f32)
UC2_PSS_PS(div, vdivq_f32)
static inline __m128 uc2_sse_maxps(__m128 d, __m128 s) {
  return vbslq_f32(vcgtq_f32(d, s), d, s);
}
static inline __m128 uc2_sse_minps(__m128 d, __m128 s) {
  return vbslq_f32(vcltq_f32(d, s), d, s);
}
static inline __m128 uc2_sse_maxss(__m128 d, __m128 s) {
  float x = vgetq_lane_f32(d, 0), y = vgetq_lane_f32(s, 0);
  return vsetq_lane_f32(x > y ? x : y, d, 0);
}
static inline __m128 uc2_sse_minss(__m128 d, __m128 s) {
  float x = vgetq_lane_f32(d, 0), y = vgetq_lane_f32(s, 0);
  return vsetq_lane_f32(x < y ? x : y, d, 0);
}
UC2_PSS_SS(add, x + y)
UC2_PSS_SS(sub, x - y)
UC2_PSS_SS(mul, x * y)
UC2_PSS_SS(div, x / y)
#undef UC2_PSS_PS
#undef UC2_PSS_SS
static inline __m128 uc2_sse_sqrtps(__m128 d, __m128 s) {
  (void)d; return vsqrtq_f32(s);
}
static inline __m128 uc2_sse_sqrtss(__m128 d, __m128 s) {
  return vsetq_lane_f32(vgetq_lane_f32(vsqrtq_f32(s), 0), d, 0);
}
static inline __m128 uc2_sse_rcpps(__m128 d, __m128 s) {
  (void)d; return vdivq_f32(vdupq_n_f32(1.0f), s);
}
static inline __m128 uc2_sse_rcpss(__m128 d, __m128 s) {
  return vsetq_lane_f32(1.0f / vgetq_lane_f32(s, 0), d, 0);
}
static inline __m128 uc2_sse_rsqrtps(__m128 d, __m128 s) {
  (void)d; return vdivq_f32(vdupq_n_f32(1.0f), vsqrtq_f32(s));
}
static inline __m128 uc2_sse_rsqrtss(__m128 d, __m128 s) {
  return vsetq_lane_f32(1.0f / vgetq_lane_f32(vsqrtq_f32(s), 0), d, 0);
}
static inline uint32_t uc2_pcmp1(float a, float b, uint32_t imm) {
  int r = 0;
  switch (imm & 7u) {
  case 0: r = a == b; break;
  case 1: r = a < b; break;
  case 2: r = a <= b; break;
  case 3: r = isnan(a) || isnan(b); break;
  case 4: r = !(a == b); break;
  case 5: r = !(a < b); break;
  case 6: r = !(a <= b); break;
  default: r = !(isnan(a) || isnan(b)); break;
  }
  return r ? 0xFFFFFFFFu : 0u;
}
static inline uint32x4_t uc2_cmp_mask(__m128 a, __m128 b, uint32_t imm) {
  uint32x4_t eq = vceqq_f32(a, b), lt = vcltq_f32(a, b);
  switch (imm & 7u) {
  case 0: return eq;
  case 1: return lt;
  case 2: return vcleq_f32(a, b);
  case 3: return vmvnq_u32(vorrq_u32(eq, vorrq_u32(lt, vcgtq_f32(a, b))));
  case 4: return vmvnq_u32(eq);
  case 5: return vmvnq_u32(lt);
  case 6: return vmvnq_u32(vcleq_f32(a, b));
  default: return vorrq_u32(eq, vorrq_u32(lt, vcgtq_f32(a, b)));
  }
}
static inline __m128 uc2_sse_cmpps(__m128 d, __m128 s, uint32_t imm) {
  return vreinterpretq_f32_u32(uc2_cmp_mask(d, s, imm));
}
static inline __m128 uc2_sse_cmpss(__m128 d, __m128 s, uint32_t imm) {
  uint32x4_t m = uc2_cmp_mask(d, s, imm);
  uint32x4_t r = vreinterpretq_u32_f32(d);
  return vreinterpretq_f32_u32(vsetq_lane_u32(vgetq_lane_u32(m, 0), r, 0));
}
static inline uint32_t uc2_pcomi(float a, float b) {
  int unord = isnan(a) || isnan(b);
  uint32_t cf = 0, zf = 0, pf = 0;
  if (unord) cf = zf = pf = 1;
  else if (a < b) cf = 1;
  else if (a == b) zf = 1;
  return (zf << 6) | (pf << 2) | cf;
}
static inline uint32_t uc2_sse_comiss(__m128 d, __m128 s) {
  return uc2_pcomi(vgetq_lane_f32(d, 0), vgetq_lane_f32(s, 0));
}
static inline uint32_t uc2_sse_ucomiss(__m128 d, __m128 s) {
  return uc2_pcomi(vgetq_lane_f32(d, 0), vgetq_lane_f32(s, 0));
}
static inline int32_t uc2_sse_cvtss2si(__m128 s) {
  float v = vgetq_lane_f32(s, 0);
  if (v != v || v >= 2147483648.0f || v < -2147483648.0f) return INT32_MIN;
  return (int32_t)lrintf(v);
}
static inline int64_t uc2_sse_cvtss2si64(__m128 s) {
  float v = vgetq_lane_f32(s, 0);
  if (v != v || v >= 9223372036854775808.0f || v < -9223372036854775808.0f) return INT64_MIN;
  return (int64_t)llrintf(v);
}
static inline int32_t uc2_sse_cvttss2si(__m128 s) {
  float v = vgetq_lane_f32(s, 0);
  if (v != v || v >= 2147483648.0f || v < -2147483648.0f) return INT32_MIN;
  return (int32_t)v;
}
static inline int64_t uc2_sse_cvttss2si64(__m128 s) {
  float v = vgetq_lane_f32(s, 0);
  if (v != v || v >= 9223372036854775808.0f || v < -9223372036854775808.0f) return INT64_MIN;
  return (int64_t)v;
}
static inline __m128 uc2_sse_cvtsi2ss(__m128 d, int32_t v) {
  return vsetq_lane_f32((float)v, d, 0);
}
static inline __m128 uc2_sse_cvtsi2ss64(__m128 d, int64_t v) {
  return vsetq_lane_f32((float)v, d, 0);
}
static inline uint64_t uc2_sse_cvtps2pi(__m128 s) {
  int32_t r[2];
  float b[2] = {vgetq_lane_f32(s, 0), vgetq_lane_f32(s, 1)};
  int32x4_t cv = vcvtnq_s32_f32(s);
  r[0] = vgetq_lane_s32(cv, 0);
  r[1] = vgetq_lane_s32(cv, 1);
  for (int i = 0; i < 2; i++)
    if (b[i] != b[i] || b[i] >= 2147483648.0f || b[i] < -2147483648.0f) r[i] = INT32_MIN;
  uint64_t q; memcpy(&q, r, 8); return q;
}
static inline uint64_t uc2_sse_cvttps2pi(__m128 s) {
  int32_t r[2];
  float b[2] = {vgetq_lane_f32(s, 0), vgetq_lane_f32(s, 1)};
  int32x4_t cv = vcvtq_s32_f32(s);
  r[0] = vgetq_lane_s32(cv, 0);
  r[1] = vgetq_lane_s32(cv, 1);
  for (int i = 0; i < 2; i++)
    if (b[i] != b[i] || b[i] >= 2147483648.0f || b[i] < -2147483648.0f) r[i] = INT32_MIN;
  uint64_t q; memcpy(&q, r, 8); return q;
}
static inline __m128 uc2_sse_cvtpi2ps(__m128 d, uint64_t v) {
  int32_t ii[2]; memcpy(ii, &v, 8);
  __m128 r = vsetq_lane_f32((float)ii[1], d, 1);
  return vsetq_lane_f32((float)ii[0], r, 0);
}
#else
#define UC2_PSS_OP(name, expr)                                              \
  static inline __m128 uc2_sse_##name##ps(__m128 d, __m128 s) {             \
    float a[4], b[4], r[4]; memcpy(a, &d, 16); memcpy(b, &s, 16);           \
    for (int i = 0; i < 4; i++) { float x = a[i], y = b[i]; r[i] = (expr); } \
    __m128 v; memcpy(&v, r, 16); return v;                                  \
  }                                                                         \
  static inline __m128 uc2_sse_##name##ss(__m128 d, __m128 s) {             \
    float a[4], b[4], r[4]; memcpy(a, &d, 16); memcpy(b, &s, 16);           \
    float x = a[0], y = b[0]; (void)x; (void)y; r[0] = (expr);              \
    for (int i = 1; i < 4; i++) r[i] = a[i];                                \
    __m128 v; memcpy(&v, r, 16); return v;                                  \
  }
UC2_PSS_OP(add, x + y)
UC2_PSS_OP(sub, x - y)
UC2_PSS_OP(mul, x * y)
UC2_PSS_OP(div, x / y)
UC2_PSS_OP(max, x > y ? x : y)
UC2_PSS_OP(min, x < y ? x : y)
#undef UC2_PSS_OP
/* sqrt/rcp/rsqrt only use the source lane (destination is copied for scalar). */
static inline __m128 uc2_sse_sqrtps(__m128 d, __m128 s) {
  float b[4], r[4]; (void)d; memcpy(b, &s, 16);
  for (int i = 0; i < 4; i++) r[i] = sqrtf(b[i]);
  __m128 v; memcpy(&v, r, 16); return v;
}
static inline __m128 uc2_sse_sqrtss(__m128 d, __m128 s) {
  float a[4], b[4]; memcpy(a, &d, 16); memcpy(b, &s, 16);
  a[0] = sqrtf(b[0]);
  __m128 v; memcpy(&v, a, 16); return v;
}
static inline __m128 uc2_sse_rcpps(__m128 d, __m128 s) {
  float b[4], r[4]; (void)d; memcpy(b, &s, 16);
  for (int i = 0; i < 4; i++) r[i] = 1.0f / b[i];
  __m128 v; memcpy(&v, r, 16); return v;
}
static inline __m128 uc2_sse_rcpss(__m128 d, __m128 s) {
  float a[4], b[4]; memcpy(a, &d, 16); memcpy(b, &s, 16);
  a[0] = 1.0f / b[0];
  __m128 v; memcpy(&v, a, 16); return v;
}
static inline __m128 uc2_sse_rsqrtps(__m128 d, __m128 s) {
  float b[4], r[4]; (void)d; memcpy(b, &s, 16);
  for (int i = 0; i < 4; i++) r[i] = 1.0f / sqrtf(b[i]);
  __m128 v; memcpy(&v, r, 16); return v;
}
static inline __m128 uc2_sse_rsqrtss(__m128 d, __m128 s) {
  float a[4], b[4]; memcpy(a, &d, 16); memcpy(b, &s, 16);
  a[0] = 1.0f / sqrtf(b[0]);
  __m128 v; memcpy(&v, a, 16); return v;
}

static inline uint32_t uc2_pcmp1(float a, float b, uint32_t imm) {
  int r = 0;
  switch (imm & 7u) {
  case 0: r = a == b; break;
  case 1: r = a < b; break;
  case 2: r = a <= b; break;
  case 3: r = isnan(a) || isnan(b); break;
  case 4: r = !(a == b); break;
  case 5: r = !(a < b); break;
  case 6: r = !(a <= b); break;
  default: r = !(isnan(a) || isnan(b)); break;
  }
  return r ? 0xFFFFFFFFu : 0u;
}
static inline __m128 uc2_sse_cmpps(__m128 d, __m128 s, uint32_t imm) {
  float a[4], b[4]; uint32_t r[4];
  memcpy(a, &d, 16); memcpy(b, &s, 16);
  for (int i = 0; i < 4; i++) r[i] = uc2_pcmp1(a[i], b[i], imm);
  __m128 v; memcpy(&v, r, 16); return v;
}
static inline __m128 uc2_sse_cmpss(__m128 d, __m128 s, uint32_t imm) {
  float a[4], b[4]; uint32_t r[4];
  memcpy(a, &d, 16); memcpy(b, &s, 16);
  memcpy(r, a, 16);
  r[0] = uc2_pcmp1(a[0], b[0], imm);
  __m128 v; memcpy(&v, r, 16); return v;
}
static inline uint32_t uc2_pcomi(float a, float b) {
  int unord = isnan(a) || isnan(b);
  uint32_t cf = 0, zf = 0, pf = 0;
  if (unord) cf = zf = pf = 1;
  else if (a < b) cf = 1;
  else if (a == b) zf = 1;
  return (zf << 6) | (pf << 2) | cf;
}
static inline uint32_t uc2_sse_comiss(__m128 d, __m128 s) {
  float a, b; memcpy(&a, &d, 4); memcpy(&b, &s, 4);
  return uc2_pcomi(a, b);
}
static inline uint32_t uc2_sse_ucomiss(__m128 d, __m128 s) {
  float a, b; memcpy(&a, &d, 4); memcpy(&b, &s, 4);
  return uc2_pcomi(a, b);
}
static inline int32_t uc2_sse_cvtss2si(__m128 s) {
  float v; memcpy(&v, &s, 4);
  if (v != v || v >= 2147483648.0f || v < -2147483648.0f) return INT32_MIN;
  return (int32_t)lrintf(v);
}
static inline int64_t uc2_sse_cvtss2si64(__m128 s) {
  float v; memcpy(&v, &s, 4);
  if (v != v || v >= 9223372036854775808.0f || v < -9223372036854775808.0f) return INT64_MIN;
  return (int64_t)llrintf(v);
}
static inline int32_t uc2_sse_cvttss2si(__m128 s) {
  float v; memcpy(&v, &s, 4);
  if (v != v || v >= 2147483648.0f || v < -2147483648.0f) return INT32_MIN;
  return (int32_t)v;
}
static inline int64_t uc2_sse_cvttss2si64(__m128 s) {
  float v; memcpy(&v, &s, 4);
  if (v != v || v >= 9223372036854775808.0f || v < -9223372036854775808.0f) return INT64_MIN;
  return (int64_t)v;
}
static inline __m128 uc2_sse_cvtsi2ss(__m128 d, int32_t v) {
  float a[4]; memcpy(a, &d, 16);
  a[0] = (float)v;
  __m128 r; memcpy(&r, a, 16); return r;
}
static inline __m128 uc2_sse_cvtsi2ss64(__m128 d, int64_t v) {
  float a[4]; memcpy(a, &d, 16);
  a[0] = (float)v;
  __m128 r; memcpy(&r, a, 16); return r;
}
static inline uint64_t uc2_sse_cvtps2pi(__m128 s) {
  float b[4]; int32_t r[2]; memcpy(b, &s, 16);
  for (int i = 0; i < 2; i++) {
    float v = b[i];
    r[i] = (v != v || v >= 2147483648.0f || v < -2147483648.0f) ? INT32_MIN : (int32_t)lrintf(v);
  }
  uint64_t q; memcpy(&q, r, 8); return q;
}
static inline uint64_t uc2_sse_cvttps2pi(__m128 s) {
  float b[4]; int32_t r[2]; memcpy(b, &s, 16);
  for (int i = 0; i < 2; i++) {
    float v = b[i];
    r[i] = (v != v || v >= 2147483648.0f || v < -2147483648.0f) ? INT32_MIN : (int32_t)v;
  }
  uint64_t q; memcpy(&q, r, 8); return q;
}
static inline __m128 uc2_sse_cvtpi2ps(__m128 d, uint64_t v) {
  int32_t i[2]; float a[4]; memcpy(i, &v, 8); memcpy(a, &d, 16);
  a[0] = (float)i[0]; a[1] = (float)i[1];
  __m128 r; memcpy(&r, a, 16); return r;
}
#endif

/* MMX registers. */
static inline uint64_t uc2_mm_get(const GuestContext *c, uint32_t i) { return c->mm[i]; }
static inline void uc2_mm_set(GuestContext *c, uint32_t i, uint64_t v) { c->mm[i] = v; }
static inline void uc2_mmx_enter(GuestContext *c) {
  c->ftop = 0;
  c->ftw = 0xFF;
}
static inline void uc2_mmx_emms(GuestContext *c) {
  c->ftop = 0;
  c->ftw = 0;
}
static inline __m128i uc2_mm_v(uint64_t v) { return _mm_cvtsi64_si128((long long)v); }
static inline uint64_t uc2_mm_q(__m128i v) { return (uint64_t)_mm_cvtsi128_si64(v); }
static inline __m128i uc2_mmx_packsswb(__m128i d, __m128i s) {
  __m128i x = _mm_unpacklo_epi64(d, s);
  return _mm_packs_epi16(x, x);
}
static inline __m128i uc2_mmx_packssdw(__m128i d, __m128i s) {
  __m128i x = _mm_unpacklo_epi64(d, s);
  return _mm_packs_epi32(x, x);
}
static inline __m128i uc2_mmx_packuswb(__m128i d, __m128i s) {
  __m128i x = _mm_unpacklo_epi64(d, s);
  return _mm_packus_epi16(x, x);
}
static inline __m128i uc2_mmx_punpckhbw(__m128i d, __m128i s) {
  return _mm_srli_si128(_mm_unpacklo_epi8(d, s), 8);
}
static inline __m128i uc2_mmx_punpckhwd(__m128i d, __m128i s) {
  return _mm_srli_si128(_mm_unpacklo_epi16(d, s), 8);
}
static inline __m128i uc2_mmx_punpckhdq(__m128i d, __m128i s) {
  return _mm_srli_si128(_mm_unpacklo_epi32(d, s), 8);
}
static inline void uc2_mmx_maskmovq(uint32_t a, uint64_t v, uint64_t m) {
  for (uint32_t k = 0; k < 8; k++)
    if ((m >> (8 * k + 7)) & 1u) M8(a + k) = (uint8_t)(v >> (8 * k));
}

#ifdef __cplusplus
}
#endif

#endif /* UC2RT_GUEST_PORTABLE_H */
