// Android entry: SDLActivity dlopens libmain.so and calls SDL_main.
#include <fcntl.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>

int uc2_main(int argc, char **argv);  // C++ linkage: main.cpp is compiled with -Dmain=uc2_main
extern "C" __attribute__((visibility("default"))) int SDL_main(int argc, char **argv) {
  // Before the runtime opens its own log, append early diagnostics (and any
  // crash report) to launch.log in the data dir chosen by the launcher.
  for (int i = 1; i + 1 < argc; i++) {
    if (std::strcmp(argv[i], "--data-dir") != 0) continue;
    char path[4096];
    std::snprintf(path, sizeof path, "%s/launch.log", argv[i + 1]);
    int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
      dup2(fd, STDERR_FILENO);
      close(fd);
    }
    std::fprintf(stderr, "SDL_main entered, argc=%d\n", argc);
    for (int j = 0; j < argc; j++) std::fprintf(stderr, "  argv[%d]=%s\n", j, argv[j]);
    std::fflush(stderr);
    break;
  }
  return uc2_main(argc, argv);
}
