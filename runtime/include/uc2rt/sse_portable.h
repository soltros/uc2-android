/* Portable SSE/MMX intrinsics for non-x86 hosts (arm64 Android).
 * The lifted code and guest_portable.h call the x86 intrinsic names; these
 * provide the same semantics with plain C loops (simplified: scalar FPU
 * rounding/exception flags are host defaults, as in other Android recomp
 * ports). */
#ifndef UC2RT_SSE_PORTABLE_H
#define UC2RT_SSE_PORTABLE_H

#include <math.h>
#include <stdint.h>
#include <string.h>

#if defined(__aarch64__)
/* aarch64: map the x86 intrinsics onto NEON. */
#include <arm_neon.h>

typedef float32x4_t uc2_v4f;
typedef int32x4_t uc2_v4i;
typedef uc2_v4f __m128;
typedef uc2_v4i __m128i;

static inline __m128i uc2_bits_to_i(__m128 v) { return vreinterpretq_s32_f32(v); }
static inline __m128 uc2_bits_to_f(__m128i v) { return vreinterpretq_f32_s32(v); }
static inline __m128 _mm_loadu_ps(const float *p) { return vld1q_f32(p); }
static inline void _mm_storeu_ps(float *p, __m128 v) { vst1q_f32(p, v); }
static inline __m128i _mm_castps_si128(__m128 v) { return vreinterpretq_s32_f32(v); }
static inline __m128 _mm_castsi128_ps(__m128i v) { return vreinterpretq_f32_s32(v); }
static inline __m128i _mm_cvtsi32_si128(int v) {
  int32x4_t z = vdupq_n_s32(0);
  return vsetq_lane_s32(v, z, 0);
}
static inline __m128i _mm_cvtsi64_si128(long long v) {
  int64x2_t z = vdupq_n_s64(0);
  return vreinterpretq_s32_s64(vsetq_lane_s64(v, z, 0));
}
static inline long long _mm_cvtsi128_si64(__m128i v) {
  return (long long)vgetq_lane_s64(vreinterpretq_s64_s32(v), 0);
}
static inline __m128i _mm_move_epi64(__m128i v) {
  int64x2_t x = vreinterpretq_s64_s32(v);
  return vreinterpretq_s32_s64(vsetq_lane_s64(0, x, 1));
}

#define UC2_NEON_BIN(name, vt, op)                                         \
  static inline __m128i name(__m128i a, __m128i b) {                       \
    return vreinterpretq_s32_##vt(op(vreinterpretq_##vt##_s32(a),          \
                                      vreinterpretq_##vt##_s32(b)));       \
  }
#define UC2_NEON_CMP(name, it, rt, op)                                     \
  static inline __m128i name(__m128i a, __m128i b) {                       \
    return vreinterpretq_s32_##rt(op(vreinterpretq_##it##_s32(a),          \
                                      vreinterpretq_##it##_s32(b)));       \
  }
UC2_NEON_BIN(_mm_add_epi8, u8, vaddq_u8)
UC2_NEON_BIN(_mm_add_epi16, u16, vaddq_u16)
UC2_NEON_BIN(_mm_add_epi32, u32, vaddq_u32)
UC2_NEON_BIN(_mm_sub_epi8, u8, vsubq_u8)
UC2_NEON_BIN(_mm_sub_epi16, u16, vsubq_u16)
UC2_NEON_BIN(_mm_sub_epi32, u32, vsubq_u32)
UC2_NEON_BIN(_mm_and_si128, u32, vandq_u32)
UC2_NEON_BIN(_mm_or_si128, u32, vorrq_u32)
UC2_NEON_BIN(_mm_xor_si128, u32, veorq_u32)
static inline __m128i _mm_andnot_si128(__m128i a, __m128i b) {
  return vreinterpretq_s32_u32(vbicq_u32(vreinterpretq_u32_s32(b), vreinterpretq_u32_s32(a)));
}
UC2_NEON_CMP(_mm_cmpeq_epi8, s8, u8, vceqq_s8)
UC2_NEON_CMP(_mm_cmpeq_epi16, s16, u16, vceqq_s16)
UC2_NEON_CMP(_mm_cmpgt_epi8, s8, u8, vcgtq_s8)
UC2_NEON_CMP(_mm_cmpgt_epi16, s16, u16, vcgtq_s16)
UC2_NEON_BIN(_mm_min_epu8, u8, vminq_u8)
UC2_NEON_BIN(_mm_max_epu8, u8, vmaxq_u8)
UC2_NEON_BIN(_mm_min_epi16, s16, vminq_s16)
UC2_NEON_BIN(_mm_max_epi16, s16, vmaxq_s16)
UC2_NEON_BIN(_mm_avg_epu8, u8, vrhaddq_u8)
UC2_NEON_BIN(_mm_avg_epu16, u16, vrhaddq_u16)
UC2_NEON_BIN(_mm_mullo_epi16, s16, vmulq_s16)
static inline __m128i _mm_mulhi_epu16(__m128i a, __m128i b) {
  uint16x8_t x = vreinterpretq_u16_s32(a), y = vreinterpretq_u16_s32(b);
  uint32x4_t lo = vmull_u16(vget_low_u16(x), vget_low_u16(y));
  uint32x4_t hi = vmull_u16(vget_high_u16(x), vget_high_u16(y));
  return vreinterpretq_s32_u16(vcombine_u16(vshrn_n_u32(lo, 16), vshrn_n_u32(hi, 16)));
}
static inline __m128i _mm_mulhi_epi16(__m128i a, __m128i b) {
  int16x8_t x = vreinterpretq_s16_s32(a), y = vreinterpretq_s16_s32(b);
  int32x4_t lo = vmull_s16(vget_low_s16(x), vget_low_s16(y));
  int32x4_t hi = vmull_s16(vget_high_s16(x), vget_high_s16(y));
  return vreinterpretq_s32_s16(vcombine_s16(vshrn_n_s32(lo, 16), vshrn_n_s32(hi, 16)));
}
UC2_NEON_BIN(_mm_adds_epi8, s8, vqaddq_s8)
UC2_NEON_BIN(_mm_adds_epi16, s16, vqaddq_s16)
UC2_NEON_BIN(_mm_adds_epu8, u8, vqaddq_u8)
UC2_NEON_BIN(_mm_adds_epu16, u16, vqaddq_u16)
UC2_NEON_BIN(_mm_subs_epi8, s8, vqsubq_s8)
UC2_NEON_BIN(_mm_subs_epi16, s16, vqsubq_s16)
UC2_NEON_BIN(_mm_subs_epu8, u8, vqsubq_u8)
UC2_NEON_BIN(_mm_subs_epu16, u16, vqsubq_u16)
static inline __m128i _mm_madd_epi16(__m128i a, __m128i b) {
  int16x8_t x = vreinterpretq_s16_s32(a), y = vreinterpretq_s16_s32(b);
  int32x4_t lo = vmull_s16(vget_low_s16(x), vget_low_s16(y));
  int32x4_t hi = vmull_s16(vget_high_s16(x), vget_high_s16(y));
  return vpaddq_s32(lo, hi);
}
static inline __m128i _mm_sad_epu8(__m128i a, __m128i b) {
  uint8x16_t d = vabdq_u8(vreinterpretq_u8_s32(a), vreinterpretq_u8_s32(b));
  uint64x2_t s = vpaddlq_u32(vpaddlq_u16(vpaddlq_u8(d)));
  return vreinterpretq_s32_u64(s);
}
static inline __m128i _mm_cmpeq_epi32(__m128i a, __m128i b) { return vreinterpretq_s32_u32(vceqq_s32(a, b)); }
static inline __m128i _mm_cmpgt_epi32(__m128i a, __m128i b) { return vreinterpretq_s32_u32(vcgtq_s32(a, b)); }
#undef UC2_NEON_BIN
#undef UC2_NEON_CMP

static inline __m128i _mm_slli_epi16(__m128i a, int s) {
  if (s >= 16) return vreinterpretq_s32_u16(vdupq_n_u16(0));
  return vreinterpretq_s32_u16(vshlq_u16(vreinterpretq_u16_s32(a), vdupq_n_s16((int16_t)s)));
}
static inline __m128i _mm_slli_epi32(__m128i a, int s) {
  if (s >= 32) return vreinterpretq_s32_u32(vdupq_n_u32(0));
  return vreinterpretq_s32_u32(vshlq_u32(vreinterpretq_u32_s32(a), vdupq_n_s32((int32_t)s)));
}
static inline __m128i _mm_slli_epi64(__m128i a, int s) {
  if (s >= 64) return vreinterpretq_s32_u64(vdupq_n_u64(0));
  return vreinterpretq_s32_u64(vshlq_u64(vreinterpretq_u64_s32(a), vdupq_n_s64((int64_t)s)));
}
static inline __m128i _mm_srli_epi16(__m128i a, int s) {
  if (s >= 16) return vreinterpretq_s32_u16(vdupq_n_u16(0));
  return vreinterpretq_s32_u16(vshlq_u16(vreinterpretq_u16_s32(a), vdupq_n_s16((int16_t)(-s))));
}
static inline __m128i _mm_srli_epi32(__m128i a, int s) {
  if (s >= 32) return vreinterpretq_s32_u32(vdupq_n_u32(0));
  return vreinterpretq_s32_u32(vshlq_u32(vreinterpretq_u32_s32(a), vdupq_n_s32((int32_t)(-s))));
}
static inline __m128i _mm_srli_epi64(__m128i a, int s) {
  if (s >= 64) return vreinterpretq_s32_u64(vdupq_n_u64(0));
  return vreinterpretq_s32_u64(vshlq_u64(vreinterpretq_u64_s32(a), vdupq_n_s64((int64_t)(-s))));
}
static inline __m128i _mm_srai_epi16(__m128i a, int s) {
  if (s >= 16) return vreinterpretq_s32_s16(vshrq_n_s16(vreinterpretq_s16_s32(a), 15));
  return vreinterpretq_s32_s16(vshlq_s16(vreinterpretq_s16_s32(a), vdupq_n_s16((int16_t)(-s))));
}
static inline __m128i _mm_srai_epi32(__m128i a, int s) {
  if (s >= 32) return vshrq_n_s32(a, 31);
  return vshlq_s32(a, vdupq_n_s32((int32_t)(-s)));
}
static inline int uc2_shift_count(__m128i b) {
  long long c = _mm_cvtsi128_si64(b);
  return c < 0 || c > 255 ? 255 : (int)c;
}
static inline __m128i _mm_sll_epi16(__m128i a, __m128i b) { return _mm_slli_epi16(a, uc2_shift_count(b)); }
static inline __m128i _mm_sll_epi32(__m128i a, __m128i b) { return _mm_slli_epi32(a, uc2_shift_count(b)); }
static inline __m128i _mm_sll_epi64(__m128i a, __m128i b) { return _mm_slli_epi64(a, uc2_shift_count(b)); }
static inline __m128i _mm_srl_epi16(__m128i a, __m128i b) { return _mm_srli_epi16(a, uc2_shift_count(b)); }
static inline __m128i _mm_srl_epi32(__m128i a, __m128i b) { return _mm_srli_epi32(a, uc2_shift_count(b)); }
static inline __m128i _mm_srl_epi64(__m128i a, __m128i b) { return _mm_srli_epi64(a, uc2_shift_count(b)); }
static inline __m128i _mm_sra_epi16(__m128i a, __m128i b) { return _mm_srai_epi16(a, uc2_shift_count(b)); }
static inline __m128i _mm_sra_epi32(__m128i a, __m128i b) { return _mm_srai_epi32(a, uc2_shift_count(b)); }

static inline __m128i _mm_unpacklo_epi8(__m128i a, __m128i b) {
  return vreinterpretq_s32_u8(vzip1q_u8(vreinterpretq_u8_s32(a), vreinterpretq_u8_s32(b)));
}
static inline __m128i _mm_unpacklo_epi16(__m128i a, __m128i b) {
  return vreinterpretq_s32_u16(vzip1q_u16(vreinterpretq_u16_s32(a), vreinterpretq_u16_s32(b)));
}
static inline __m128i _mm_unpacklo_epi32(__m128i a, __m128i b) {
  return vreinterpretq_s32_u32(vzip1q_u32(vreinterpretq_u32_s32(a), vreinterpretq_u32_s32(b)));
}
static inline __m128i _mm_unpacklo_epi64(__m128i a, __m128i b) {
  return vreinterpretq_s32_u64(vzip1q_u64(vreinterpretq_u64_s32(a), vreinterpretq_u64_s32(b)));
}
static inline __m128i _mm_srli_si128(__m128i a, int n) {
  uint8_t va[16], vr[16] = {0};
  memcpy(va, &a, 16);
  for (int i = 0; i + n < 16; i++) vr[i] = va[i + n];
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline __m128i _mm_packs_epi16(__m128i a, __m128i b) {
  int16x8_t x = vreinterpretq_s16_s32(a), y = vreinterpretq_s16_s32(b);
  return vreinterpretq_s32_s8(vcombine_s8(vqmovn_s16(x), vqmovn_s16(y)));
}
static inline __m128i _mm_packs_epi32(__m128i a, __m128i b) {
  int32x4_t x = a, y = b;
  return vreinterpretq_s32_s16(vcombine_s16(vqmovn_s32(x), vqmovn_s32(y)));
}
static inline __m128i _mm_packus_epi16(__m128i a, __m128i b) {
  int16x8_t x = vreinterpretq_s16_s32(a), y = vreinterpretq_s16_s32(b);
  return vreinterpretq_s32_u8(vcombine_u8(vqmovun_s16(x), vqmovun_s16(y)));
}
static inline __m128i _mm_shufflelo_epi16(__m128i a, int imm) {
  uint16_t va[8], vr[8]; memcpy(va, &a, 16);
  for (int i = 0; i < 4; i++) vr[i] = va[(imm >> (2 * i)) & 3];
  for (int i = 4; i < 8; i++) vr[i] = va[i];
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline int _mm_movemask_epi8(__m128i a) {
  uint8_t va[16]; memcpy(va, &a, 16);
  int m = 0;
  for (int i = 0; i < 16; i++) if (va[i] & 128) m |= 1 << i;
  return m;
}

#else
/* Other hosts (x86_64 portable builds): plain C loops. */
typedef float uc2_v4f __attribute__((vector_size(16)));
typedef int32_t uc2_v4i __attribute__((vector_size(16)));
typedef uc2_v4f __m128;
typedef uc2_v4i __m128i;

static inline __m128i uc2_bits_to_i(__m128 v) {
  __m128i r;
  memcpy(&r, &v, 16);
  return r;
}
static inline __m128 uc2_bits_to_f(__m128i v) {
  __m128 r;
  memcpy(&r, &v, 16);
  return r;
}

static inline __m128 _mm_loadu_ps(const float *p) {
  __m128 r;
  memcpy(&r, p, 16);
  return r;
}
static inline void _mm_storeu_ps(float *p, __m128 v) { memcpy(p, &v, 16); }
static inline __m128i _mm_castps_si128(__m128 v) { return uc2_bits_to_i(v); }
static inline __m128 _mm_castsi128_ps(__m128i v) { return uc2_bits_to_f(v); }
static inline __m128i _mm_cvtsi32_si128(int v) {
  __m128i r = {0, 0, 0, 0};
  memcpy(&r, &v, 4);
  return r;
}
static inline __m128i _mm_cvtsi64_si128(long long v) {
  __m128i r = {0, 0, 0, 0};
  memcpy(&r, &v, 8);
  return r;
}
static inline long long _mm_cvtsi128_si64(__m128i v) {
  long long r;
  memcpy(&r, &v, 8);
  return r;
}
static inline __m128i _mm_move_epi64(__m128i v) {
  long long q = _mm_cvtsi128_si64(v);
  return _mm_cvtsi64_si128(q);
}

/* ---- 128-bit integer elementwise helpers ------------------------------- */
#define UC2_SSE_BIN(name, T, N, EXPR)                                      \
  static inline __m128i name(__m128i a, __m128i b) {                        \
    T va[N], vb[N], vr[N];                                                   \
    memcpy(va, &a, 16); memcpy(vb, &b, 16);                                  \
    for (int i = 0; i < N; i++) { T x = va[i], y = vb[i]; (void)x; (void)y; vr[i] = (T)(EXPR); } \
    __m128i r; memcpy(&r, vr, 16); return r;                                 \
  }
UC2_SSE_BIN(_mm_add_epi8, uint8_t, 16, x + y)
UC2_SSE_BIN(_mm_add_epi16, uint16_t, 8, x + y)
UC2_SSE_BIN(_mm_add_epi32, uint32_t, 4, x + y)
UC2_SSE_BIN(_mm_sub_epi8, uint8_t, 16, x - y)
UC2_SSE_BIN(_mm_sub_epi16, uint16_t, 8, x - y)
UC2_SSE_BIN(_mm_sub_epi32, uint32_t, 4, x - y)
UC2_SSE_BIN(_mm_and_si128, uint32_t, 4, x & y)
UC2_SSE_BIN(_mm_andnot_si128, uint32_t, 4, ~x & y)
UC2_SSE_BIN(_mm_or_si128, uint32_t, 4, x | y)
UC2_SSE_BIN(_mm_xor_si128, uint32_t, 4, x ^ y)
UC2_SSE_BIN(_mm_cmpeq_epi8, uint8_t, 16, x == y ? 0xFF : 0)
UC2_SSE_BIN(_mm_cmpeq_epi16, uint16_t, 8, x == y ? 0xFFFF : 0)
UC2_SSE_BIN(_mm_cmpeq_epi32, uint32_t, 4, x == y ? 0xFFFFFFFFu : 0)
UC2_SSE_BIN(_mm_cmpgt_epi8, int8_t, 16, x > y ? 0xFF : 0)
UC2_SSE_BIN(_mm_cmpgt_epi16, int16_t, 8, x > y ? 0xFFFF : 0)
UC2_SSE_BIN(_mm_cmpgt_epi32, int32_t, 4, x > y ? -1 : 0)
UC2_SSE_BIN(_mm_min_epu8, uint8_t, 16, x < y ? x : y)
UC2_SSE_BIN(_mm_max_epu8, uint8_t, 16, x > y ? x : y)
UC2_SSE_BIN(_mm_min_epi16, int16_t, 8, x < y ? x : y)
UC2_SSE_BIN(_mm_max_epi16, int16_t, 8, x > y ? x : y)
UC2_SSE_BIN(_mm_avg_epu8, uint8_t, 16, ((unsigned)x + y + 1) >> 1)
UC2_SSE_BIN(_mm_avg_epu16, uint16_t, 8, ((unsigned)x + y + 1) >> 1)
UC2_SSE_BIN(_mm_mullo_epi16, uint16_t, 8, (uint16_t)((unsigned)x * y))
UC2_SSE_BIN(_mm_mulhi_epu16, uint16_t, 8, (uint16_t)(((unsigned)x * y) >> 16))
static inline __m128i _mm_mulhi_epi16(__m128i a, __m128i b) {
  int16_t va[8], vb[8], vr[8];
  memcpy(va, &a, 16); memcpy(vb, &b, 16);
  for (int i = 0; i < 8; i++) vr[i] = (int16_t)(((int32_t)va[i] * (int32_t)vb[i]) >> 16);
  __m128i r; memcpy(&r, vr, 16); return r;
}
#define UC2_SAT_SUB(name, T, SAT)                                          \
  static inline __m128i name(__m128i a, __m128i b) {                        \
    T va[16], vb[16], vr[16];                                               \
    memcpy(va, &a, 16); memcpy(vb, &b, 16);                                 \
    for (int i = 0; i < 16; i++) {                                          \
      long long d = (long long)va[i] - (long long)vb[i];                    \
      if (d < SAT[0]) d = SAT[0]; if (d > SAT[1]) d = SAT[1];               \
      vr[i] = (T)d;                                                         \
    }                                                                       \
    __m128i r; memcpy(&r, vr, 16); return r;                                \
  }
static inline __m128i _mm_adds_epi8(__m128i a, __m128i b) {
  int8_t va[16], vb[16], vr[16]; memcpy(va, &a, 16); memcpy(vb, &b, 16);
  for (int i = 0; i < 16; i++) { int d = (int)va[i] + vb[i]; if (d < -128) d = -128; if (d > 127) d = 127; vr[i] = (int8_t)d; }
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline __m128i _mm_adds_epi16(__m128i a, __m128i b) {
  int16_t va[8], vb[8], vr[8]; memcpy(va, &a, 16); memcpy(vb, &b, 16);
  for (int i = 0; i < 8; i++) { int d = (int)va[i] + vb[i]; if (d < -32768) d = -32768; if (d > 32767) d = 32767; vr[i] = (int16_t)d; }
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline __m128i _mm_adds_epu8(__m128i a, __m128i b) {
  uint8_t va[16], vb[16], vr[16]; memcpy(va, &a, 16); memcpy(vb, &b, 16);
  for (int i = 0; i < 16; i++) { unsigned d = (unsigned)va[i] + vb[i]; vr[i] = (uint8_t)(d > 255 ? 255 : d); }
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline __m128i _mm_adds_epu16(__m128i a, __m128i b) {
  uint16_t va[8], vb[8], vr[8]; memcpy(va, &a, 16); memcpy(vb, &b, 16);
  for (int i = 0; i < 8; i++) { unsigned d = (unsigned)va[i] + vb[i]; vr[i] = (uint16_t)(d > 65535 ? 65535 : d); }
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline __m128i _mm_subs_epi8(__m128i a, __m128i b) {
  int8_t va[16], vb[16], vr[16]; memcpy(va, &a, 16); memcpy(vb, &b, 16);
  for (int i = 0; i < 16; i++) { int d = (int)va[i] - vb[i]; if (d < -128) d = -128; if (d > 127) d = 127; vr[i] = (int8_t)d; }
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline __m128i _mm_subs_epi16(__m128i a, __m128i b) {
  int16_t va[8], vb[8], vr[8]; memcpy(va, &a, 16); memcpy(vb, &b, 16);
  for (int i = 0; i < 8; i++) { int d = (int)va[i] - vb[i]; if (d < -32768) d = -32768; if (d > 32767) d = 32767; vr[i] = (int16_t)d; }
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline __m128i _mm_subs_epu8(__m128i a, __m128i b) {
  uint8_t va[16], vb[16], vr[16]; memcpy(va, &a, 16); memcpy(vb, &b, 16);
  for (int i = 0; i < 16; i++) vr[i] = va[i] > vb[i] ? (uint8_t)(va[i] - vb[i]) : 0;
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline __m128i _mm_subs_epu16(__m128i a, __m128i b) {
  uint16_t va[8], vb[8], vr[8]; memcpy(va, &a, 16); memcpy(vb, &b, 16);
  for (int i = 0; i < 8; i++) vr[i] = va[i] > vb[i] ? (uint16_t)(va[i] - vb[i]) : 0;
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline __m128i _mm_madd_epi16(__m128i a, __m128i b) {
  int16_t va[8], vb[8]; uint32_t vr[4]; memcpy(va, &a, 16); memcpy(vb, &b, 16);
  for (int i = 0; i < 4; i++) {
    uint32_t p0 = (uint32_t)((int32_t)va[2*i] * (int32_t)vb[2*i]);
    uint32_t p1 = (uint32_t)((int32_t)va[2*i+1] * (int32_t)vb[2*i+1]);
    vr[i] = p0 + p1;
  }
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline __m128i _mm_sad_epu8(__m128i a, __m128i b) {
  uint8_t va[16], vb[16]; uint64_t vr[2] = {0, 0}; memcpy(va, &a, 16); memcpy(vb, &b, 16);
  for (int i = 0; i < 8; i++) { vr[0] += va[i] > vb[i] ? va[i] - vb[i] : vb[i] - va[i]; }
  for (int i = 8; i < 16; i++) { vr[1] += va[i] > vb[i] ? va[i] - vb[i] : vb[i] - va[i]; }
  __m128i r; memcpy(&r, vr, 16); return r;
}

#define UC2_SSE_SHIFT_IMM(name, T, N, W, EXPR)                             \
  static inline __m128i name(__m128i a, int imm) {                          \
    T va[N], vr[N]; memcpy(va, &a, 16);                                     \
    for (int i = 0; i < N; i++) { T x = va[i]; int s = imm; (void)x; (void)s; vr[i] = (T)(EXPR); } \
    __m128i r; memcpy(&r, vr, 16); return r;                                \
  }
UC2_SSE_SHIFT_IMM(_mm_slli_epi16, uint16_t, 8, 16, s >= 16 ? 0 : (uint16_t)(x << s))
UC2_SSE_SHIFT_IMM(_mm_slli_epi32, uint32_t, 4, 32, s >= 32 ? 0 : (x << s))
UC2_SSE_SHIFT_IMM(_mm_slli_epi64, uint64_t, 2, 64, s >= 64 ? 0 : (x << s))
UC2_SSE_SHIFT_IMM(_mm_srli_epi16, uint16_t, 8, 16, s >= 16 ? 0 : (uint16_t)(x >> s))
UC2_SSE_SHIFT_IMM(_mm_srli_epi32, uint32_t, 4, 32, s >= 32 ? 0 : (x >> s))
UC2_SSE_SHIFT_IMM(_mm_srli_epi64, uint64_t, 2, 64, s >= 64 ? 0 : (x >> s))
UC2_SSE_SHIFT_IMM(_mm_srai_epi16, int16_t, 8, 16, s >= 16 ? (x < 0 ? -1 : 0) : (x >> s))
UC2_SSE_SHIFT_IMM(_mm_srai_epi32, int32_t, 4, 32, s >= 32 ? (x < 0 ? -1 : 0) : (x >> s))

static inline int uc2_shift_count(__m128i b) {
  long long c = _mm_cvtsi128_si64(b);
  return c < 0 || c > 255 ? 255 : (int)c;
}
static inline __m128i _mm_sll_epi16(__m128i a, __m128i b) { return _mm_slli_epi16(a, uc2_shift_count(b)); }
static inline __m128i _mm_sll_epi32(__m128i a, __m128i b) { return _mm_slli_epi32(a, uc2_shift_count(b)); }
static inline __m128i _mm_sll_epi64(__m128i a, __m128i b) { return _mm_slli_epi64(a, uc2_shift_count(b)); }
static inline __m128i _mm_srl_epi16(__m128i a, __m128i b) { return _mm_srli_epi16(a, uc2_shift_count(b)); }
static inline __m128i _mm_srl_epi32(__m128i a, __m128i b) { return _mm_srli_epi32(a, uc2_shift_count(b)); }
static inline __m128i _mm_srl_epi64(__m128i a, __m128i b) { return _mm_srli_epi64(a, uc2_shift_count(b)); }
static inline __m128i _mm_sra_epi16(__m128i a, __m128i b) { return _mm_srai_epi16(a, uc2_shift_count(b)); }
static inline __m128i _mm_sra_epi32(__m128i a, __m128i b) { return _mm_srai_epi32(a, uc2_shift_count(b)); }

#define UC2_SSE_UNPACK(name, T, HALF)                                      \
  static inline __m128i name(__m128i a, __m128i b) {                        \
    T va[16 / sizeof(T)], vb[16 / sizeof(T)], vr[16 / sizeof(T)];            \
    memcpy(va, &a, 16); memcpy(vb, &b, 16);                                 \
    for (int i = 0; i < HALF; i++) { vr[2*i] = va[i]; vr[2*i+1] = vb[i]; }   \
    __m128i r; memcpy(&r, vr, 16); return r;                                \
  }
UC2_SSE_UNPACK(_mm_unpacklo_epi8, uint8_t, 8)
UC2_SSE_UNPACK(_mm_unpacklo_epi16, uint16_t, 4)
UC2_SSE_UNPACK(_mm_unpacklo_epi32, uint32_t, 2)

static inline __m128i _mm_unpacklo_epi64(__m128i a, __m128i b) {
  uint64_t va[2], vb[2], vr[2];
  memcpy(va, &a, 16); memcpy(vb, &b, 16);
  vr[0] = va[0]; vr[1] = vb[0];
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline __m128i _mm_srli_si128(__m128i a, int n) {
  uint8_t va[16], vr[16] = {0};
  memcpy(va, &a, 16);
  for (int i = 0; i + n < 16; i++) vr[i] = va[i + n];
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline __m128i _mm_packs_epi16(__m128i a, __m128i b) {
  int16_t va[8], vb[8]; int8_t vr[16]; memcpy(va, &a, 16); memcpy(vb, &b, 16);
  for (int i = 0; i < 8; i++) {
    int x = va[i], y = vb[i];
    vr[i] = (int8_t)(x < -128 ? -128 : x > 127 ? 127 : x);
    vr[8 + i] = (int8_t)(y < -128 ? -128 : y > 127 ? 127 : y);
  }
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline __m128i _mm_packs_epi32(__m128i a, __m128i b) {
  int32_t va[4], vb[4]; int16_t vr[8]; memcpy(va, &a, 16); memcpy(vb, &b, 16);
  for (int i = 0; i < 4; i++) {
    int32_t x = va[i], y = vb[i];
    vr[i] = (int16_t)(x < -32768 ? -32768 : x > 32767 ? 32767 : x);
    vr[4 + i] = (int16_t)(y < -32768 ? -32768 : y > 32767 ? 32767 : y);
  }
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline __m128i _mm_packus_epi16(__m128i a, __m128i b) {
  int16_t va[8], vb[8]; uint8_t vr[16]; memcpy(va, &a, 16); memcpy(vb, &b, 16);
  for (int i = 0; i < 8; i++) {
    int x = va[i], y = vb[i];
    vr[i] = (uint8_t)(x < 0 ? 0 : x > 255 ? 255 : x);
    vr[8 + i] = (uint8_t)(y < 0 ? 0 : y > 255 ? 255 : y);
  }
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline __m128i _mm_shufflelo_epi16(__m128i a, int imm) {
  uint16_t va[8], vr[8]; memcpy(va, &a, 16);
  for (int i = 0; i < 4; i++) vr[i] = va[(imm >> (2 * i)) & 3];
  for (int i = 4; i < 8; i++) vr[i] = va[i];
  __m128i r; memcpy(&r, vr, 16); return r;
}
static inline int _mm_movemask_epi8(__m128i a) {
  uint8_t va[16]; memcpy(va, &a, 16);
  int m = 0;
  for (int i = 0; i < 16; i++) if (va[i] & 0x80) m |= 1 << i;
  return m;
}


#endif /* __aarch64__ */

#endif /* UC2RT_SSE_PORTABLE_H */
