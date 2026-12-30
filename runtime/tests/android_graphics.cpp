// Host test: c++ -std=c++20 -Iruntime/src runtime/tests/android_graphics.cpp -o /tmp/uc2-test
#include "gpu/mobile.h"
#include <cassert>

int main() {
  using namespace uc2rt::gpu::mobile;
  setenv("UC2_REFRESH", "1", 1);
  assert(limit(60, 59.94) == 60);
  assert(limit(60, 90) == 45);
  assert(limit(60, 120) == 60);
  assert(limit(60, 144) == 48);
  assert(limit(0, 120) == 0);
  assert(limit(60, 0) == 60);
  thermal = 3;
  assert(limit(60, 120) == 30 && limit(0, 120) == 30);
  thermal = 0;
  assert(aspect("auto", 2400, 1080) == 20. / 9.);
  assert(aspect("auto", 1080, 2400) == 4. / 3.);
  assert(aspect("auto", 0, 0) == 4. / 3.);
  assert(aspect("4:3", 2400, 1080) == 4. / 3.);
  assert(aspect("16:9", 2400, 1080) == 16. / 9.);
  assert(aspect("19.5:9", 1080, 2400) == 19.5 / 9.);
  assert(aspect("stretch", 1920, 1080) == 4. / 3.); // stretch is presentation-only
  assert(android_scale(2400, 1080) == 2);
  assert(android_scale(1080, 2400) == 2);
  assert(android_scale(3840, 2160) == 4);
  assert(android_scale(0, 0) == 1);

  Resolution r;
  r.ceiling = 1.5f;
  float scale = r.ceiling;
  auto frames = [&](int n, double ms) {
    while (n-- > 0) scale = r.update(scale, ms, 60, false);
  };
  frames(59, 22);
  assert(scale == 1.5f);
  frames(1, 22);
  assert(scale == 1.25f);
  frames(120, 22);
  assert(scale == 1);
  frames(179, 7);
  assert(scale == 1);
  frames(1, 7);
  assert(scale == 1.25f);
  frames(360, 7);
  assert(scale == 1.5f);
  frames(60, 0);
  frames(60, 9999);
  assert(scale == 1.5f);
  assert(r.update(scale, 8, 60, true) == 1);
}
