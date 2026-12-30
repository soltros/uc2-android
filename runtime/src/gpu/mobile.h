#pragma once
#include <string>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstdint>

namespace uc2rt::gpu::mobile {
#ifdef __ANDROID__
void describe(const std::string &);
#endif
inline int option(const char *key, int fallback, int low, int high) {
  const char *v = std::getenv(key);
  return v && *v ? std::clamp(std::atoi(v), low, high) : fallback;
}

inline std::atomic<int> thermal{0}, progress{-1}, gpu_us{0}, scale_pct{100};
inline std::atomic<uint64_t> presented{0};
inline int limit(int configured, double hz) {
  static const bool track = option("UC2_REFRESH", 0, 0, 1);
  if (thermal >= 3) return configured ? std::min(configured, 30) : 30;
  if (!track || hz < 24 || hz > 500 || !configured) return configured;
  // Use an integral refresh divisor, keeping the console clock on 59.94 Hz.
  return int(std::round(hz / std::ceil((hz - 0.5) / configured)));
}

inline float android_scale(uint32_t w, uint32_t h) {
  return std::clamp(std::round(float(std::min(w, h)) / 480), 1.f, 4.f);
}

inline float match_scale(uint32_t w, uint32_t h) {
#ifdef __ANDROID__
  return android_scale(w, h);
#else
  (void)w;
  return std::clamp(std::round(float(h) / 480), 1.f, 8.f);
#endif
}

inline double aspect(const std::string &choice, uint32_t w, uint32_t h) {
  constexpr double narrow = 4.0 / 3.0;
  if (choice == "auto" && w && h) return std::clamp(double(w) / h, narrow, 32.0 / 9.0);
  if (choice == "16:9") return 16.0 / 9;
  if (choice == "16:10") return 1.6;
  if (choice == "3:2") return 1.5;
  if (choice == "18:9") return 2;
  if (choice == "19.5:9") return 19.5 / 9;
  if (choice == "20:9") return 20.0 / 9;
  if (choice == "21:9") return 21.0 / 9;
  if (choice == "32:9") return 32.0 / 9;
  return narrow;
}

struct Resolution {
  float ceiling = 1;
  double sum = 0;
  int samples = 0, cool = 0;
  float update(float current, double ms, int fps, bool hot) {
    if (hot) { cool = samples = 0; sum = 0; return 1; }
    if (!(ms > 0 && ms < 250)) return current;
    sum += ms;
    if (++samples < 60) return current;
    const double load = sum * (fps > 0 ? fps : 60) / 60000.0;
    sum = 0;
    samples = 0;
    if (load < 0.68) {
      if (++cool >= 3) { cool = 0; return std::min(ceiling, current + 0.25f); }
    } else {
      cool = 0;
      if (load > 0.94) return std::max(1.0f, current - 0.25f);
    }
    return current;
  }
};
}  // namespace uc2rt::gpu::mobile
