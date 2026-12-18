// Alternates a hot and a cold phase of the same length D, for several D, to measure how
// well the report tells them apart. benchmark/sweep_report.py reads the result.
//
// Order of a run, each workload also running alone before and after the sweep:
//   soak (hot), hot_solo_before, cold_solo_before,
//   for each D: hot_<D>ms, cold_<D>ms, hot_<D>ms, ...
//   hot_solo_after, cold_solo_after
// The next workload runs outside any region for --settle-s before each solo and each D.
#include <Kokkos_Core.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using Clock = std::chrono::steady_clock;

struct Options {
    std::vector<int> durations_ms = {1, 3, 10, 30, 100, 300, 1000, 3000, 10000};
    double phase_total_s = 30;
    int    min_cycles    = 6;
    double solo_s        = 30;
    double settle_s      = 5;
    double soak_s        = 120;
    int    hot_size      = 32 * 1024 * 1024;
    int    cold_size     = 4096;
};

static double to_number(const std::string& text, double min) {
    size_t end = 0;
    const double value = std::stod(text, &end);
    if (end != text.size() || !std::isfinite(value) || value < min)
        throw std::invalid_argument(text);
    return value;
}

static int to_positive_int(const std::string& text) {
    size_t end = 0;
    const int value = std::stoi(text, &end);
    if (end != text.size() || value < 1) throw std::invalid_argument(text);
    return value;
}

static Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; i += 2) {
        const std::string name = argv[i];
        if (i + 1 == argc) throw std::invalid_argument(name + " needs a value");
        const std::string value = argv[i + 1];
        if (name == "--durations-ms") {
            o.durations_ms.clear();
            for (size_t start = 0, comma = 0; comma != std::string::npos; start = comma + 1) {
                comma = value.find(',', start);
                o.durations_ms.push_back(to_positive_int(value.substr(start, comma - start)));
            }
        }
        else if (name == "--phase-total-s") o.phase_total_s = to_number(value, 0);
        else if (name == "--min-cycles")    o.min_cycles = to_positive_int(value);
        else if (name == "--solo-s")        o.solo_s = to_number(value, 0);
        else if (name == "--settle-s")      o.settle_s = to_number(value, 0);
        else if (name == "--soak-s")        o.soak_s = to_number(value, 0);
        else if (name == "--hot-size")      o.hot_size = to_positive_int(value);
        else if (name == "--cold-size")     o.cold_size = to_positive_int(value);
        else throw std::invalid_argument("unknown option " + name);
    }
    return o;
}

// Run `launch` at least once, until `seconds` have passed.
template <class Launch>
static void run_for(double seconds, const Launch& launch) {
    const auto t0 = Clock::now();
    do launch();
    while (std::chrono::duration<double>(Clock::now() - t0).count() < seconds);
}

template <class Launch>
static void phase(const std::string& region, double seconds, const Launch& launch) {
    Kokkos::Profiling::pushRegion(region);
    run_for(seconds, launch);
    Kokkos::Profiling::popRegion();
}

static void sweep(const Options& o) {
    Kokkos::View<double*> v("v", o.hot_size);
    Kokkos::View<double*> x("x", o.cold_size);
    Kokkos::View<double*> y("y", o.cold_size);
    Kokkos::deep_copy(v, 0.5);
    Kokkos::deep_copy(x, 1.0);

    // Limited by the memory bandwidth of the GPU.
    const auto hot = [&] {
        double sum = 0;
        Kokkos::parallel_reduce("reduce", o.hot_size,
            KOKKOS_LAMBDA(int i, double& acc) { acc += v(i); }, sum);
        Kokkos::fence();
    };
    // Nearly idle. The sleep also limits the number of events in the trace.
    const auto cold = [&] {
        Kokkos::parallel_for("daxpy", o.cold_size,
            KOKKOS_LAMBDA(int i) { y(i) += 0.001 * x(i); });
        Kokkos::fence();
        std::this_thread::sleep_for(std::chrono::microseconds(500));
    };
    const auto settle = [&](const auto& launch) {
        if (o.settle_s > 0) run_for(o.settle_s, launch);
    };
    const auto solo = [&](const std::string& when) {
        settle(hot);
        phase("hot_solo_" + when, o.solo_s, hot);
        settle(cold);
        phase("cold_solo_" + when, o.solo_s, cold);
    };

    std::printf("[sweep] soak\n");
    if (o.soak_s > 0) run_for(o.soak_s, hot);
    std::printf("[sweep] solo before\n");
    solo("before");
    for (const int ms : o.durations_ms) {
        const double seconds = ms / 1000.0;
        const int cycles =
            std::max(o.min_cycles, static_cast<int>(std::ceil(o.phase_total_s / (2 * seconds))));
        const std::string suffix = std::to_string(ms) + "ms";
        std::printf("[sweep] %s, %d cycles\n", suffix.c_str(), cycles);
        settle(hot);
        for (int i = 0; i < cycles; ++i) {
            phase("hot_" + suffix, seconds, hot);
            phase("cold_" + suffix, seconds, cold);
        }
    }
    std::printf("[sweep] solo after\n");
    solo("after");
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    Kokkos::ScopeGuard guard(argc, argv);  // removes its own options from argv
    Options options;
    try {
        options = parse(argc, argv);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "duration_sweep: bad option or value: %s\n", e.what());
        return 2;
    }
    sweep(options);
    return 0;
}
