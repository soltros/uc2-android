#include "net/relay.h"
#include "profiler.h"
#include "boot.h"

#include <dlfcn.h>
#if defined(__ANDROID__) || defined(__aarch64__)
#include <unwind.h>
namespace {
struct BacktraceState { void **frames; int count; int max; };
_Unwind_Reason_Code backtrace_frame(_Unwind_Context *ctx, void *arg) {
  auto *s = static_cast<BacktraceState *>(arg);
  uintptr_t ip = _Unwind_GetIP(ctx);
  if (ip && s->count < s->max) s->frames[s->count++] = reinterpret_cast<void *>(ip);
  return _URC_NO_REASON;
}
}
static int uc2_backtrace(void **f, int n) {
  BacktraceState s{f, 0, n};
  _Unwind_Backtrace(backtrace_frame, &s);
  return s.count;
}
#else
#include <execinfo.h>
static int uc2_backtrace(void **f, int n) { return backtrace(f, n); }
#endif
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <thread>
#include <cstdio>
#include <cstring>

#include <uc2rt/guest.h>
#include <uc2rt/uc2fs.h>

#include "config.h"
#include "cpu/eh.h"
#include "cpu/indirect.h"
#include "cpu/thread.h"
#include "fs/ini_tweaks.h"
#include "fs/vfs.h"
#include "game.h"
#include "gpu/display.h"
#include "gpu/texpack.h"
#include "hw/mmio.h"
#include "kernel/dispatch.h"
#include "mem/guest_memory.h"
#include "mem/xbe_loader.h"

namespace uc2rt::boot {
namespace {

// ---- crash handler (async-signal-safe: snprintf into a stack buffer + write) --

volatile sig_atomic_t g_in_handler = 0;

void say(const char *s) { (void)!::write(2, s, std::strlen(s)); }

void on_fault(int sig, siginfo_t *si, void *uctx) {
  if (g_in_handler) {
    say("uc2-run: fault while reporting a fault\n");
    ::_exit(75);
  }
  g_in_handler = 1;
  auto *uc = static_cast<ucontext_t *>(uctx);
#if defined(__x86_64__)
  const uintptr_t pc = uintptr_t(uc->uc_mcontext.gregs[REG_RIP]);
#elif defined(__aarch64__)
  const uintptr_t pc = uintptr_t(uc->uc_mcontext.pc);
#else
  const uintptr_t pc = 0;
#endif
  const uintptr_t addr = uintptr_t(si->si_addr);
  char buf[512];
  const char *name = sig == SIGSEGV ? "SIGSEGV" : sig == SIGBUS ? "SIGBUS" : sig == SIGILL ? "SIGILL" : "SIGFPE";
  Dl_info di{};
  const char *fn = (dladdr(reinterpret_cast<void *>(pc), &di) && di.dli_sname) ? di.dli_sname : "?";
  const char *obj = di.dli_fname ? di.dli_fname : "?";
  const bool guest_addr = uc2_mem && addr >= uintptr_t(uc2_mem) && addr < uintptr_t(uc2_mem) + (uint64_t(1) << 32);
  if (guest_addr)
    std::snprintf(buf, sizeof buf, "uc2-run: %s: guest access fault at VA 0x%08x in %s (+0x%lx) [%s]\n", name,
                  unsigned(addr - uintptr_t(uc2_mem)), fn, (unsigned long)(pc - uintptr_t(di.dli_saddr)), obj);
  else
    std::snprintf(buf, sizeof buf, "uc2-run: %s: runtime fault at host address %p in %s (+0x%lx) [%s]\n", name,
                  reinterpret_cast<void *>(addr), fn, (unsigned long)(pc - uintptr_t(di.dli_saddr)), obj);
  say(buf);
  if (GuestThread *t = thread::current()) {
    const GuestContext &c = t->ctx;
    std::snprintf(buf, sizeof buf,
                  "  guest thread %u: eax=%08x ecx=%08x edx=%08x ebx=%08x esp=%08x ebp=%08x esi=%08x edi=%08x "
                  "eip=%08x\n",
                  t->id, c.r[EAX], c.r[ECX], c.r[EDX], c.r[EBX], c.r[ESP], c.r[EBP], c.r[ESI], c.r[EDI], c.eip);
    say(buf);
    // Dump the receiver object (ESI) and the object its +0x278 points at.
    auto dump_guest = [&](const char *label, uint32_t base, uint32_t len) {
      if (base == 0 || uint64_t(base) + len > (uint64_t(1) << 32)) return;
      say(label);
      for (uint32_t off = 0; off < len; off += 32) {
        int n = std::snprintf(buf, sizeof buf, "   %08x:", base + off);
        for (uint32_t i = 0; i < 32 && off + i < len; i += 4)
          n += std::snprintf(buf + n, sizeof buf - n, " %08x",
                             *reinterpret_cast<const uint32_t *>(uc2_mem + base + off + i));
        n += std::snprintf(buf + n, sizeof buf - n, "\n");
        say(buf);
      }
    };
    if (c.r[EDI]) dump_guest("  EDI object:\n", c.r[EDI] & ~3u, 0x40);
    if (c.r[EBX]) dump_guest("  EBX object:\n", c.r[EBX] & ~3u, 0x40);
    {
      const uint32_t dev = *reinterpret_cast<const uint32_t *>(uc2_mem + 0x00393888u);
      if (dev) {
        std::snprintf(buf, sizeof buf, "  device 0x%08x class tables (+0x7d4):\n", dev);
        say(buf);
        dump_guest("", dev + 0x7d4, 0x100);
      }
    }
    if (c.r[ESI]) {
      dump_guest("  ESI object:\n", c.r[ESI], 0x300);
      const uint32_t p278 = *reinterpret_cast<const uint32_t *>(uc2_mem + c.r[ESI] + 0x278);
      const uint32_t p268 = *reinterpret_cast<const uint32_t *>(uc2_mem + c.r[ESI] + 0x268);
      std::snprintf(buf, sizeof buf, "  esi+0x268=%08x esi+0x278=%08x\n", p268, p278);
      say(buf);
      if (p278 && p278 != c.r[ESI]) dump_guest("  [+278] object:\n", p278, 0x80);
      // The array searched by the +0x268 lookup (pointer at +0x240, count at +0x244).
      const uint32_t arr = *reinterpret_cast<const uint32_t *>(uc2_mem + c.r[ESI] + 0x240);
      const uint32_t cnt = *reinterpret_cast<const uint32_t *>(uc2_mem + c.r[ESI] + 0x244);
      uint32_t argbits = c.r[EBP];
      float argf;
      std::memcpy(&argf, &argbits, 4);
      std::snprintf(buf, sizeof buf, "  esi+0x240=%08x esi+0x244=%u ebp=%08x (%g)\n", arr, cnt, argbits, argf);
      say(buf);
      if (arr && cnt > 0 && cnt <= 32 && uint64_t(arr) + cnt * 4 <= (uint64_t(1) << 32)) {
        dump_guest("  [+240] array:\n", arr, cnt * 4);
        for (uint32_t j = 0; j < cnt && j < 4; j++) {
          const uint32_t ep = *reinterpret_cast<const uint32_t *>(uc2_mem + arr + j * 4);
          if (ep) {
            std::snprintf(buf, sizeof buf, "  array[%u] object:\n", j);
            say(buf);
            dump_guest("", ep, 0xc0);
          }
        }
      }
    }
    // Return addresses on the guest stack near ESP (lifted calls push them).
    say("  guest stack:");
    for (uint32_t i = 0; i < 16; i++) {
      const uint32_t sp = c.r[ESP] + 4 * i;
      if (sp + 4 < sp) break;
      std::snprintf(buf, sizeof buf, " %08x", *reinterpret_cast<const uint32_t *>(uc2_mem + sp));
      say(buf);
    }
    say("\n");
    // The lifted functions on the host stack: the guest call stack.
    void *frames[64];
    const int n = uc2_backtrace(frames, 64);
    say("  guest call stack:");
    for (int i = 0; i < n; i++) {
      Dl_info fi{};
      if (dladdr(frames[i], &fi) && fi.dli_sname && std::strncmp(fi.dli_sname, "f_", 2) == 0) {
        say(" ");
        say(fi.dli_sname);
      }
    }
    say("\n");
  }
  ::_exit(74);
}

// The Xbox kernel's image starts at physical 0x10000 (VA 0x80010000). XAPI
// reads its PE headers at start-up: it finds the last section, which must be
// INIT, to compute a code-segment limit. The runtime has no kernel image, so
// this page holds only a PE header describing an INIT section; it contains no
// code. Must run before the XBE takes physical pages.
void map_kernel_header(mem::PhysAlloc &phys) {
  constexpr uint32_t KERNEL_PA = 0x10000;
  if (phys.alloc(mem::PAGE_SIZE, KERNEL_PA, KERNEL_PA + mem::PAGE_SIZE, mem::PAGE_SIZE) != KERNEL_PA)
    fatal(74, "cannot reserve the kernel image page at physical 0x10000");
  uint8_t *h = uc2_mem + mem::KERNEL_WINDOW + KERNEL_PA;
  std::memset(h, 0, mem::PAGE_SIZE);
  auto put16 = [&](uint32_t off, uint16_t v) { std::memcpy(h + off, &v, 2); };
  auto put32 = [&](uint32_t off, uint32_t v) { std::memcpy(h + off, &v, 4); };
  h[0] = 'M';
  h[1] = 'Z';
  put32(0x3C, 0x80);                  // e_lfanew
  std::memcpy(h + 0x80, "PE\0\0", 4);  // signature
  put16(0x84, 0x014C);                // Machine: i386
  put16(0x86, 1);                     // NumberOfSections
  put16(0x94, 0xE0);                  // SizeOfOptionalHeader
  put16(0x98, 0x010B);                // OptionalHeader.Magic (PE32)
  put32(0x98 + 28, 0x80010000);       // ImageBase
  const uint32_t sec = 0x98 + 0xE0;   // the section table
  std::memcpy(h + sec, "INIT\0\0\0\0", 8);
  put32(sec + 8, 0x3000);             // VirtualSize
  put32(sec + 12, 0x30000);           // VirtualAddress (RVA)
  put32(sec + 36, 0x60000020);        // code, execute, read
  log("boot: kernel image header at 0x%08x (PE header only, last section INIT)", mem::KERNEL_WINDOW + KERNEL_PA);
}


// ---- thread dump (UC2_DUMP_AFTER=seconds): each guest thread reports where it is --

void on_dump(int, siginfo_t *, void *uctx) {
  auto *uc = static_cast<ucontext_t *>(uctx);
#if defined(__x86_64__)
  const uintptr_t pc = uintptr_t(uc->uc_mcontext.gregs[REG_RIP]);
#elif defined(__aarch64__)
  const uintptr_t pc = uintptr_t(uc->uc_mcontext.pc);
#else
  const uintptr_t pc = 0;
#endif
  Dl_info di{};
  const char *fn = (dladdr(reinterpret_cast<void *>(pc), &di) && di.dli_sname) ? di.dli_sname : "?";
  char buf[400];
  GuestThread *t = thread::current();
  if (t) {
    const GuestContext &c = t->ctx;
    {  // host call stack: library + offset per frame (resolve with addr2line)
      void *frames[48];
      const int n = uc2_backtrace(frames, 48);
      for (int i = 0; i < n; i++) {
        Dl_info fi{};
        if (dladdr(frames[i], &fi) && fi.dli_fbase) {
          std::snprintf(buf, sizeof buf, "dump:   #%d %s+0x%lx %s\n", i, fi.dli_fname ? fi.dli_fname : "?",
                        (unsigned long)(uintptr_t(frames[i]) - uintptr_t(fi.dli_fbase)),
                        fi.dli_sname ? fi.dli_sname : "");
          say(buf);
        }
      }
    }
    if (!di.dli_saddr && di.dli_fbase) {  // a hidden runtime function: report the library offset
      std::snprintf(buf, sizeof buf, "dump: guest thread %u in %s+0x%lx\n", t->id,
                    di.dli_fname ? di.dli_fname : "?", (unsigned long)(pc - uintptr_t(di.dli_fbase)));
      say(buf);
    }
    std::snprintf(buf, sizeof buf,
                  "dump: guest thread %u in %s (+0x%lx); last kernel return eip=%08x esp=%08x eax=%08x ecx=%08x "
                  "edx=%08x ebx=%08x ebp=%08x esi=%08x edi=%08x stack: %08x %08x %08x %08x\n",
                  t->id, fn, (unsigned long)(pc - uintptr_t(di.dli_saddr)), c.eip, c.r[ESP], c.r[EAX], c.r[ECX],
                  c.r[EDX], c.r[EBX], c.r[EBP], c.r[ESI], c.r[EDI], *reinterpret_cast<uint32_t *>(uc2_mem + c.r[ESP]),
                  *reinterpret_cast<uint32_t *>(uc2_mem + c.r[ESP] + 4),
                  *reinterpret_cast<uint32_t *>(uc2_mem + c.r[ESP] + 8),
                  *reinterpret_cast<uint32_t *>(uc2_mem + c.r[ESP] + 12));
  } else {
    std::snprintf(buf, sizeof buf, "dump: host thread in %s\n", fn);
  }
  say(buf);
}

void start_dump_timer() {
  const char *v = std::getenv("UC2_DUMP_AFTER");
  if (!v || !*v) return;
  const int secs = std::atoi(v);
  struct sigaction sa{};
  sa.sa_sigaction = on_dump;
  sa.sa_flags = SA_SIGINFO | SA_RESTART;
  sigemptyset(&sa.sa_mask);
  sigaction(SIGRTMIN + 2, &sa, nullptr);
  // UC2_DUMP_REPEAT=n: n dumps, a second apart (default 3).
  const int rounds = std::getenv("UC2_DUMP_REPEAT") ? std::max(1, std::atoi(std::getenv("UC2_DUMP_REPEAT"))) : 3;
  std::thread([secs, rounds] {
    for (int round = 0; round < rounds; round++) {
      std::this_thread::sleep_for(std::chrono::seconds(round ? 1 : secs));
      say("dump: ---\n");
      // UC2_DUMP_MEM=addr:count prints `count` guest dwords from `addr` (hex).
      if (const char *m = std::getenv("UC2_DUMP_MEM")) {
        unsigned long addr = std::strtoul(m, nullptr, 16), n = 8;
        if (const char *c = std::strchr(m, ':')) n = std::strtoul(c + 1, nullptr, 10);
        char line[64];
        for (unsigned long i = 0; i < n && i < 64; i++) {
          std::snprintf(line, sizeof line, "dump: mem %08lx = %08x\n", addr + 4 * i,
                        *reinterpret_cast<uint32_t *>(uc2_mem + uint32_t(addr + 4 * i)));
          say(line);
        }
      }
      for (auto &[t, h] : thread::all_threads()) pthread_kill(h, SIGRTMIN + 2);
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
  }).detach();
}

}  // namespace

void install_crash_handler() {
  static char altstack[64 * 1024];
  stack_t ss{};
  ss.ss_sp = altstack;
  ss.ss_size = sizeof altstack;
  sigaltstack(&ss, nullptr);
  struct sigaction sa{};
  sa.sa_sigaction = on_fault;
  sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
  sigemptyset(&sa.sa_mask);
  for (int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE}) sigaction(s, &sa, nullptr);
}

int run(const Options &o) {
  if (!mem::init()) return 74;
  static mem::PhysAlloc phys;
  static mem::VirtAlloc virt(phys);

  char err[512]{};
  Uc2Disc *disc = uc2fs_open(o.iso.c_str(), err, sizeof err);
  if (!disc) {
    std::fprintf(stderr, "uc2-run: cannot open the disc %s: %s\n", o.iso.c_str(), err);
#ifdef __ANDROID__
    return 4;
#else
    return 2;
#endif
  }
  Uc2Xbe *xbe = uc2xbe_load(disc, err, sizeof err);
  if (!xbe) {
    std::fprintf(stderr, "uc2-run: cannot read default.xbe: %s\n", err);
    uc2fs_close(disc);
#ifdef __ANDROID__
    return 3;
#else
    return 2;
#endif
  }
  Uc2XbeInfo info{};
  uc2xbe_info(xbe, &info);

  GameLib game;
  std::string gerr;
  if (!game_open(o.game, game, gerr)) {
    uc2xbe_free(xbe);
    uc2fs_close(disc);
    std::fprintf(stderr, "uc2-run: %s\n", gerr.c_str());
    return 2;
  }
  set_func_table(static_cast<const UC2FuncEntry *>(game.func_table), game.func_count);
  eh::set_continuations(game.eh_continuations, game.eh_continuation_count);

  map_kernel_header(phys);
  const uint32_t end = mem::load_xbe(xbe, phys);
  virt.adopt(info.base, end - info.base);  // keep VirtAlloc away from the image
  kernel::init(phys);
  thread::init(phys, virt);
  kernel::init_thunks(xbe);
  fs::init(disc, config().data_dir);
  fs::prepare_disc_overrides(disc, config().data_dir);
  if (config().dump_textures) {
    const size_t n = gpu::texpack::dump_disc(disc);
    std::printf("%zu textures written to %s/dump/textures\n", n, config().data_dir.c_str());
    std::exit(0);
  }
  net::start(net::settings_from_env());
  hw::init();
  profiler::start();
  {  // SIGUSR1 (kill -USR1 <pid>): log what every guest thread waits on.
    struct sigaction sa{};
    sa.sa_handler = [](int) { hw::request_wait_dump(); };
    sa.sa_flags = SA_RESTART;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR1, &sa, nullptr);
  }
  log("boot: xbe base=0x%x entry=0x%x image end=0x%x stack=0x%x, %u functions", info.base, info.entry, end,
      info.stack_commit, game.func_count);

  static Uc2XbeTls tls{};
  const bool has_tls = uc2xbe_tls(xbe, &tls) == 0;
  ThreadParams p;
  p.stack_size = info.stack_commit;
  p.tls_template = has_tls ? &tls : nullptr;
  p.start_routine = info.entry;
  p.start_context = 0;
  const bool visible = display::init("Unreal Championship 2", 1280, 960);
#ifdef __ANDROID__
  if (!visible) return 76;
#else
  (void)visible;  // Desktop also supports headless tests.
#endif
  start_dump_timer();
  GuestThread *main_thread = thread::create(p);
  if (!main_thread) {
    std::fprintf(stderr, "uc2-run: cannot create the main guest thread\n");
    return 74;
  }
  // The XBE's entry thread starts the game's main thread and ends; the game
  // runs until its last thread ends (or a kernel export ends the run).
  // The main thread runs the window until the game's last thread ends.
  display::run_events([] { return thread::live_guest_threads() == 0; });
  log("boot: every guest thread has ended: treated as a return to the dashboard");
  return 0;
}

}  // namespace uc2rt::boot
