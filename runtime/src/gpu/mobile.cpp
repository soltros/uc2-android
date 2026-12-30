#include "gpu/mobile.h"
#include "gpu/display.h"
#include <jni.h>
#include <mutex>
#include <string>

namespace uc2rt::gpu::mobile {
std::mutex mutex;
std::string info;
void describe(const std::string &s) {
  std::lock_guard<std::mutex> lock(mutex);
  info = s;
}
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_uc2android_GameActivity_stats(JNIEnv *env, jclass, jint heat) {
  using namespace uc2rt::gpu::mobile;
  thermal = heat;
  std::lock_guard<std::mutex> lock(mutex);
  const std::string s = std::to_string(presented.load()) + "|" + std::to_string(gpu_us.load()) +
      "|" + std::to_string(scale_pct.load()) + "|" + std::to_string(progress.load()) +
      "|" + std::to_string(uc2rt::display::dropped()) + "|" + info;
  return env->NewStringUTF(s.c_str());
}
#ifdef UC2_TRAIN
extern "C" int __llvm_profile_write_file();
extern "C" JNIEXPORT void JNICALL
Java_com_uc2android_GameActivity_saveProfile(JNIEnv *, jclass) { __llvm_profile_write_file(); }
#endif
