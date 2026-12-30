#include "gpu/texture.h"

#include <algorithm>
#include <cstring>
#include <set>

#include <uc2rt/guest.h>

#include "mem/guest_memory.h"

namespace uc2rt::gpu::texture {
namespace {

enum Kind { K_BGRA8, K_XRGB8, K_R5G6B5, K_A1R5G5B5, K_X1R5G5B5, K_A4R4G4B4, K_Y8, K_AY8, K_A8, K_A8Y8,
            K_ABGR8, K_RGBA8, K_BGRA_REV, K_I8, K_DXT1, K_DXT3, K_DXT5, K_G8B8, K_R6G5B5, K_NONE };

struct Fmt {
  Kind kind;
  uint8_t bpp;  // bytes per texel (0 for DXT)
  bool swizzled;
};

Fmt fmt_of(uint32_t f) {
  switch (f) {
    case 0x00: return {K_Y8, 1, true};
    case 0x01: return {K_AY8, 1, true};
    case 0x02: return {K_A1R5G5B5, 2, true};
    case 0x03: return {K_X1R5G5B5, 2, true};
    case 0x04: return {K_A4R4G4B4, 2, true};
    case 0x05: return {K_R5G6B5, 2, true};
    case 0x06: return {K_BGRA8, 4, true};
    case 0x07: return {K_XRGB8, 4, true};
    case 0x0B: return {K_I8, 1, true};
    case 0x0C: return {K_DXT1, 0, false};
    case 0x0E: return {K_DXT3, 0, false};
    case 0x0F: return {K_DXT5, 0, false};
    case 0x10: return {K_A1R5G5B5, 2, false};
    case 0x11: return {K_R5G6B5, 2, false};
    case 0x12: return {K_BGRA8, 4, false};
    case 0x13: return {K_Y8, 1, false};
    case 0x17: return {K_G8B8, 2, false};  // D3DFMT_LIN_V8U8
    case 0x27: return {K_R6G5B5, 2, true};  // D3DFMT_L6V5U5
    case 0x28: return {K_G8B8, 2, true};    // D3DFMT_V8U8
    case 0x19: return {K_A8, 1, true};
    case 0x1A: return {K_A8Y8, 2, true};
    case 0x1B: return {K_AY8, 1, false};
    case 0x1C: return {K_X1R5G5B5, 2, false};
    case 0x1D: return {K_A4R4G4B4, 2, false};
    case 0x1E: return {K_XRGB8, 4, false};
    case 0x1F: return {K_A8, 1, false};
    case 0x20: return {K_A8Y8, 2, false};
    case 0x3A: return {K_ABGR8, 4, true};
    case 0x3B: return {K_BGRA_REV, 4, true};
    case 0x3C: return {K_RGBA8, 4, true};
    case 0x40: return {K_BGRA_REV, 4, false};
    case 0x3F: return {K_ABGR8, 4, false};
    case 0x41: return {K_RGBA8, 4, false};
    default: return {K_NONE, 0, false};
  }
}

uint8_t expand5(uint32_t v) { return uint8_t((v << 3) | (v >> 2)); }
uint8_t expand6(uint32_t v) { return uint8_t((v << 2) | (v >> 4)); }
uint8_t expand4(uint32_t v) { return uint8_t(v * 17); }

// One texel to B, G, R, A.
void to_bgra(Kind k, const uint8_t *p, const uint8_t *palette, uint8_t *o) {
  switch (k) {
    case K_BGRA8: std::memcpy(o, p, 4); break;
    case K_XRGB8: std::memcpy(o, p, 3); o[3] = 255; break;
    case K_ABGR8: o[0] = p[2]; o[1] = p[1]; o[2] = p[0]; o[3] = p[3]; break;  // bytes R, G, B, A
    case K_RGBA8: o[0] = p[1]; o[1] = p[2]; o[2] = p[3]; o[3] = p[0]; break;  // bytes A, B, G, R
    case K_BGRA_REV: o[0] = p[3]; o[1] = p[2]; o[2] = p[1]; o[3] = p[0]; break;  // bytes A, R, G, B
    case K_R5G6B5: {
      const uint32_t v = p[0] | (p[1] << 8);
      o[0] = expand5(v & 31); o[1] = expand6((v >> 5) & 63); o[2] = expand5(v >> 11); o[3] = 255;
      break;
    }
    case K_A1R5G5B5:
    case K_X1R5G5B5: {
      const uint32_t v = p[0] | (p[1] << 8);
      o[0] = expand5(v & 31); o[1] = expand5((v >> 5) & 31); o[2] = expand5((v >> 10) & 31);
      o[3] = k == K_X1R5G5B5 ? 255 : ((v >> 15) ? 255 : 0);
      break;
    }
    case K_A4R4G4B4: {
      const uint32_t v = p[0] | (p[1] << 8);
      o[0] = expand4(v & 15); o[1] = expand4((v >> 4) & 15); o[2] = expand4((v >> 8) & 15); o[3] = expand4(v >> 12);
      break;
    }
    case K_Y8: o[0] = o[1] = o[2] = p[0]; o[3] = 255; break;
    case K_AY8: o[0] = o[1] = o[2] = o[3] = p[0]; break;
    case K_A8: o[0] = o[1] = o[2] = 255; o[3] = p[0]; break;
    case K_A8Y8: o[0] = o[1] = o[2] = p[1]; o[3] = p[0]; break;
    case K_I8: std::memcpy(o, palette + 4 * p[0], 4); break;
    case K_G8B8: o[0] = p[0]; o[1] = p[1]; o[2] = 255; o[3] = 255; break;  // bump maps: U in blue, V in green
    case K_R6G5B5: {  // bump maps: U, V (5 bits) and luminance (6 bits)
      const uint32_t v = p[0] | (p[1] << 8);
      o[0] = expand5(v & 31); o[1] = expand5((v >> 5) & 31); o[2] = expand6(v >> 10); o[3] = 255;
      break;
    }
    default: std::memset(o, 0, 4); break;
  }
}

uint32_t log2u(uint32_t v) {
  uint32_t r = 0;
  while ((1u << r) < v) r++;
  return r;
}

const uint8_t *guest(uint32_t phys, uint32_t len) {
  phys &= 0x0FFFFFFFu;
  if (uint64_t(phys) + len > (128u << 20)) return nullptr;
  return uc2_mem + mem::KERNEL_WINDOW + phys;
}

void warn_format(uint32_t f) {
  static std::set<uint32_t> &seen = *new std::set<uint32_t>;
  if (seen.insert(f).second) log("gpu: texture format 0x%02x not supported yet", f);
}

}  // namespace

uint32_t swizzle_index3(uint32_t x, uint32_t y, uint32_t z, uint32_t w, uint32_t h, uint32_t d) {
  // Bits interleave x, y and z from bit 0 while each dimension has bits
  // left; the larger dimensions continue alone.
  uint32_t idx = 0, bit = 0;
  for (uint32_t m = 1; m < w || m < h || m < d; m <<= 1) {
    if (m < w) {
      if (x & m) idx |= 1u << bit;
      bit++;
    }
    if (m < h) {
      if (y & m) idx |= 1u << bit;
      bit++;
    }
    if (m < d) {
      if (z & m) idx |= 1u << bit;
      bit++;
    }
  }
  return idx;
}

uint32_t swizzle_index(uint32_t x, uint32_t y, uint32_t w, uint32_t h) { return swizzle_index3(x, y, 0, w, h, 1); }

bool describe(const KelvinState &s, unsigned stage, Desc *d) {
  const uint32_t control0 = s.tex(stage, 0x0c);
  if (!((control0 >> 30) & 1)) return false;  // disabled
  const uint32_t format = s.tex(stage, 0x04);
  *d = Desc{};
  d->offset = s.tex(stage, 0x00);
  d->format = (format >> 8) & 0xFF;
  const Fmt f = fmt_of(d->format);
  if (f.kind == K_NONE) {
    warn_format(d->format);
    return false;
  }
  d->cube = (format >> 2) & 1;
  const uint32_t dims = (format >> 4) & 0xF;
  d->levels = std::max(1u, (format >> 16) & 0xF);
  d->swizzled = f.swizzled;
  d->linear = !f.swizzled && f.kind != K_DXT1 && f.kind != K_DXT3 && f.kind != K_DXT5;
  if (d->linear) {
    const uint32_t rect = s.tex(stage, 0x1c);
    d->width = rect >> 16;
    d->height = rect & 0xFFFF;
    d->pitch = s.tex(stage, 0x10) >> 16;
    d->levels = 1;
  } else {
    d->width = 1u << ((format >> 20) & 0xF);
    d->height = 1u << ((format >> 24) & 0xF);
    d->depth = dims == 3 ? 1u << ((format >> 28) & 0xF) : 1;
    // A mip chain ends at 1x1.
    d->levels = std::min(d->levels, std::max({log2u(d->width), log2u(d->height), log2u(d->depth)}) + 1);
  }
  if (d->depth > 1 && (!f.bpp || d->cube)) {  // compressed volumes: not yet
    warn_format(0x100 | d->format);
    return false;
  }
  if (d->depth > 512) return false;
  if (!d->width || !d->height || d->width > 4096 || d->height > 4096) return false;
  d->out = f.kind == K_DXT1 ? Out::BC1 : f.kind == K_DXT3 ? Out::BC2 : f.kind == K_DXT5 ? Out::BC3 : Out::BGRA8;
  if (f.kind == K_I8) {
    const uint32_t pal = s.tex(stage, 0x20);
    d->palette = pal & ~63u;
    const uint32_t len = (pal >> 2) & 3;  // 256, 128, 64, 32 entries
    d->palette_len = 256u >> len;
  }
  if (d->out == Out::BGRA8) d->sign = s.tex(stage, 0x14) >> 28;
  return true;
}

void bias_signed(uint32_t sign, std::vector<uint8_t> *bgra) {
  uint8_t x[4] = {uint8_t(sign & 8 ? 0x80 : 0), uint8_t(sign & 4 ? 0x80 : 0), uint8_t(sign & 2 ? 0x80 : 0),
                  uint8_t(sign & 1 ? 0x80 : 0)};  // B, G, R, A
  if (!sign) return;
  for (size_t i = 0; i + 4 <= bgra->size(); i += 4)
    for (int c = 0; c < 4; c++) (*bgra)[i + c] ^= x[c];
}

namespace {
uint32_t level_bytes(const Desc &d, Fmt f, uint32_t w, uint32_t h, uint32_t z = 1) {
  if (f.bpp) return w * h * z * f.bpp;
  const uint32_t bw = std::max(1u, (w + 3) / 4), bh = std::max(1u, (h + 3) / 4);
  return bw * bh * (d.out == Out::BC1 ? 8 : 16);
}

void rgb565(uint16_t c, uint8_t o[3]) {
  o[0] = uint8_t(((c >> 11) & 31) * 255 / 31);
  o[1] = uint8_t(((c >> 5) & 63) * 255 / 63);
  o[2] = uint8_t((c & 31) * 255 / 31);
}

void colour_block(const uint8_t *b, bool bc1, uint8_t px[16][4]) {
  const uint16_t c0 = uint16_t(b[0] | b[1] << 8), c1 = uint16_t(b[2] | b[3] << 8);
  uint8_t pal[4][4];
  rgb565(c0, pal[0]);
  rgb565(c1, pal[1]);
  pal[0][3] = pal[1][3] = pal[2][3] = pal[3][3] = 255;
  if (c0 > c1 || !bc1) {
    for (int k = 0; k < 3; k++) {
      pal[2][k] = uint8_t((2 * pal[0][k] + pal[1][k]) / 3);
      pal[3][k] = uint8_t((pal[0][k] + 2 * pal[1][k]) / 3);
    }
  } else {
    for (int k = 0; k < 3; k++) pal[2][k] = uint8_t((pal[0][k] + pal[1][k]) / 2);
    pal[3][0] = pal[3][1] = pal[3][2] = pal[3][3] = 0;
  }
  const uint32_t idx = uint32_t(b[4] | b[5] << 8 | b[6] << 16 | uint32_t(b[7]) << 24);
  for (int i = 0; i < 16; i++) std::memcpy(px[i], pal[(idx >> (2 * i)) & 3], 4);
}

// Decodes a DXT1/3/5 level (w x h) to B8G8R8A8 for GPUs without BC support.
void decode_dxt_level(Out o, const uint8_t *src, uint32_t w, uint32_t h, uint8_t *bgra) {
  const uint32_t bw = std::max(1u, (w + 3) / 4), bh = std::max(1u, (h + 3) / 4);
  const uint32_t bytes = o == Out::BC1 ? 8 : 16;
  for (uint32_t by = 0; by < bh; by++)
    for (uint32_t bx = 0; bx < bw; bx++) {
      const uint8_t *b = src + (size_t(by) * bw + bx) * bytes;
      uint8_t px[16][4];
      if (o == Out::BC1) {
        colour_block(b, true, px);
      } else {
        colour_block(b + 8, false, px);
        if (o == Out::BC2) {
          for (int i = 0; i < 16; i++) px[i][3] = uint8_t(((b[i / 2] >> (4 * (i & 1))) & 15) * 17);
        } else {
          uint8_t a[8] = {b[0], b[1]};
          if (a[0] > a[1]) {
            for (int k = 1; k < 7; k++) a[k + 1] = uint8_t(((7 - k) * a[0] + k * a[1]) / 7);
          } else {
            for (int k = 1; k < 5; k++) a[k + 1] = uint8_t(((5 - k) * a[0] + k * a[1]) / 5);
            a[6] = 0;
            a[7] = 255;
          }
          uint64_t bits = 0;
          for (int k = 0; k < 6; k++) bits |= uint64_t(b[2 + k]) << (8 * k);
          for (int i = 0; i < 16; i++) px[i][3] = a[(bits >> (3 * i)) & 7];
        }
      }
      for (int i = 0; i < 16; i++) {
        const uint32_t x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
        if (x >= w || y >= h) continue;
        uint8_t *p = bgra + (size_t(y) * w + x) * 4;
        p[0] = px[i][2];
        p[1] = px[i][1];
        p[2] = px[i][0];
        p[3] = px[i][3];
      }
    }
}
}  // namespace

uint32_t source_size(const Desc &d) {
  const Fmt f = fmt_of(d.format);
  if (d.linear) return d.pitch * d.height;
  uint32_t total = 0;
  for (uint32_t l = 0, w = d.width, h = d.height, z = d.depth; l < d.levels;
       l++, w = std::max(1u, w / 2), h = std::max(1u, h / 2), z = std::max(1u, z / 2))
    total += level_bytes(d, f, w, h, z);
  if (d.cube) total = ((total + 127) & ~127u) * 6;
  return total;
}

bool decode(const Desc &d, std::vector<uint8_t> *out, std::vector<size_t> *level_off, bool expand_dxt) {
  const uint8_t *src = guest(d.offset, source_size(d));
  if (!src) return false;
  const uint8_t *pal = nullptr;
  if (fmt_of(d.format).kind == K_I8 && !(pal = guest(d.palette, d.palette_len * 4))) return false;
  return decode_bytes(d, src, pal, out, level_off, expand_dxt);
}

bool describe_format(uint32_t format, Desc *d) {
  *d = Desc{};
  d->format = (format >> 8) & 0xFF;
  const Fmt f = fmt_of(d->format);
  if (f.kind == K_NONE || (!f.swizzled && f.kind != K_DXT1 && f.kind != K_DXT3 && f.kind != K_DXT5)) return false;
  d->cube = (format >> 2) & 1;
  if (((format >> 4) & 0xF) != 2) return false;  // 2D (and cube) only
  d->swizzled = f.swizzled;
  d->width = 1u << ((format >> 20) & 0xF);
  d->height = 1u << ((format >> 24) & 0xF);
  d->levels = std::max(1u, (format >> 16) & 0xF);
  d->levels = std::min(d->levels, std::max(log2u(d->width), log2u(d->height)) + 1);
  if (d->width > 4096 || d->height > 4096) return false;
  d->out = f.kind == K_DXT1 ? Out::BC1 : f.kind == K_DXT3 ? Out::BC2 : f.kind == K_DXT5 ? Out::BC3 : Out::BGRA8;
  if (f.kind == K_I8) d->palette_len = 256;
  return true;
}

bool decode_bytes(const Desc &d, const uint8_t *src, const uint8_t *pal, std::vector<uint8_t> *out,
                  std::vector<size_t> *level_off, bool expand_dxt) {
  const Fmt f = fmt_of(d.format);
  uint8_t palette[256 * 4] = {};
  if (f.kind == K_I8) {
    if (!pal) return false;
    std::memcpy(palette, pal, d.palette_len * 4);
  }
  out->clear();
  level_off->clear();
  if (d.linear) {
    level_off->push_back(0);
    out->resize(size_t(d.width) * d.height * 4);
    for (uint32_t y = 0; y < d.height; y++)
      for (uint32_t x = 0; x < d.width; x++)
        to_bgra(f.kind, src + y * d.pitch + x * f.bpp, palette, out->data() + (size_t(y) * d.width + x) * 4);
    bias_signed(d.sign, out);
    return true;
  }
  const uint32_t faces = d.cube ? 6 : 1;
  uint32_t face_size = 0;
  for (uint32_t l = 0, w = d.width, h = d.height, z = d.depth; l < d.levels;
       l++, w = std::max(1u, w / 2), h = std::max(1u, h / 2), z = std::max(1u, z / 2))
    face_size += level_bytes(d, f, w, h, z);
  const uint32_t face_stride = d.cube ? (face_size + 127) & ~127u : face_size;
  for (uint32_t face = 0; face < faces; face++) {
    const uint8_t *p = src + face * face_stride;
    for (uint32_t l = 0, w = d.width, h = d.height, zd = d.depth; l < d.levels;
         l++, w = std::max(1u, w / 2), h = std::max(1u, h / 2), zd = std::max(1u, zd / 2)) {
      level_off->push_back(out->size());
      const uint32_t n = level_bytes(d, f, w, h, zd);
      if (!f.bpp) {
        if (expand_dxt) {  // DXT: decode blocks to B8G8R8A8 (no BC on the GPU)
          const size_t base = out->size();
          out->resize(base + size_t(w) * h * zd * 4);
          uint8_t *o = out->data() + base;
          for (uint32_t z = 0; z < zd; z++)
            decode_dxt_level(d.out, p + size_t(z) * n / zd, w, h, o + size_t(z) * w * h * 4);
        } else {
          out->insert(out->end(), p, p + n);
        }
      } else {
        const size_t base = out->size();
        out->resize(base + size_t(w) * h * zd * 4);
        uint8_t *o = out->data() + base;
        for (uint32_t z = 0; z < zd; z++)
          for (uint32_t y = 0; y < h; y++)
            for (uint32_t x = 0; x < w; x++)
              to_bgra(f.kind, p + size_t(swizzle_index3(x, y, z, w, h, zd)) * f.bpp, palette,
                      o + ((size_t(z) * h + y) * w + x) * 4);
      }
      p += n;
    }
  }
  if (f.bpp) bias_signed(d.sign, out);
  return true;
}

}  // namespace uc2rt::gpu::texture
