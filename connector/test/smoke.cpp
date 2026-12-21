// Loads the connector the way Kokkos Tools does and fires nested regions, one
// kernel and one deep copy, so CI can analyze the trace it writes. Usage: connector_smoke <libenergy_dashboard_connector.so>
// Set SMOKE_SIGTERM to stop on that signal inside a second region, like a job out of time.
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <thread>

template <typename F>
F symbol(void *lib, const char *name) {
  void *s = dlsym(lib, name);
  if (!s) {
    std::fprintf(stderr, "missing symbol %s\n", name);
    std::exit(1);
  }
  return reinterpret_cast<F>(s);
}

// Same layout as in Kokkos_Profiling_C_Interface.h.
struct SpaceHandle {
  char name[64];
};
struct ToolSettings {
  bool requires_global_fencing;
  bool padding[255];
};
struct ToolProgrammingInterface {
  void (*fence)(uint32_t);
  void (*padding[31])();
};
int g_fences = 0;
void count_fence(uint32_t) { ++g_fences; }

int main(int argc, char **argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: %s <libenergy_dashboard_connector.so>\n", argv[0]);
    return 2;
  }
  void *lib = dlopen(argv[1], RTLD_NOW);
  if (!lib) {
    std::fprintf(stderr, "%s\n", dlerror());
    return 1;
  }
  auto init = symbol<void (*)(int, uint64_t, uint32_t, void *)>(lib, "kokkosp_init_library");
  auto finalize = symbol<void (*)()>(lib, "kokkosp_finalize_library");
  auto request_settings =
      symbol<void (*)(uint32_t, ToolSettings *)>(lib, "kokkosp_request_tool_settings");
  auto provide_interface = symbol<void (*)(uint32_t, ToolProgrammingInterface)>(
      lib, "kokkosp_provide_tool_programming_interface");
  auto push = symbol<void (*)(const char *)>(lib, "kokkosp_push_profile_region");
  auto pop = symbol<void (*)()>(lib, "kokkosp_pop_profile_region");
  auto begin_for = symbol<void (*)(const char *, uint32_t, uint64_t *)>(lib, "kokkosp_begin_parallel_for");
  auto end_for = symbol<void (*)(uint64_t)>(lib, "kokkosp_end_parallel_for");
  auto begin_copy = symbol<void (*)(SpaceHandle, const char *, const void *, SpaceHandle,
                                    const char *, const void *, uint64_t)>(
      lib, "kokkosp_begin_deep_copy");
  auto end_copy = symbol<void (*)()>(lib, "kokkosp_end_deep_copy");

  using namespace std::chrono_literals;
  init(0, 0, 0, nullptr);
  ToolSettings settings{true, {}};
  request_settings(1, &settings);
  provide_interface(1, {count_fence, {}});
  push("Solve");
  push("Inner");
  push("Deep");
  // Each thread has its own nesting depth.
  std::thread([&] {
    push("Worker");
    push("WorkerInner");
    push("WorkerDeep");
    pop();
    pop();
    pop();
  }).join();
  uint64_t kernel = 0;
  begin_for("Kernel", 0, &kernel);
  std::this_thread::sleep_for(500ms);
  end_for(kernel);
  pop();
  begin_copy({"Cuda"}, "dst", nullptr, {"Host"}, "src", nullptr, 8);
  end_copy();
  pop();
  push("Second");
  std::this_thread::sleep_for(100ms);
  pop();
  pop();
  std::printf("Kokkos fences: %s, connector fences: %d\n",
              settings.requires_global_fencing ? "on" : "off", g_fences);
  if (std::getenv("SMOKE_SIGTERM")) {
    push("Unfinished");
    std::this_thread::sleep_for(1500ms);
    std::raise(SIGTERM);
  }
  finalize();
  dlclose(lib);
  return 0;
}
