#include "common/platform.hpp"

#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <pthread.h>
#include <sched.h>
#endif

namespace ob {

namespace {
double g_ns_per_tick = 1.0;  // wrong until calibrate() runs
}

void TscClock::calibrate(int milliseconds) {
    using clock = std::chrono::steady_clock;
    const auto t0 = clock::now();
    const auto c0 = rdtsc();
    std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
    const auto t1 = clock::now();
    const auto c1 = rdtsc();
    const double ns = std::chrono::duration<double, std::nano>(t1 - t0).count();
    if (c1 > c0) g_ns_per_tick = ns / static_cast<double>(c1 - c0);
}

double TscClock::ns_per_tick() noexcept { return g_ns_per_tick; }

std::uint64_t TscClock::to_ns(std::uint64_t ticks) noexcept {
    return static_cast<std::uint64_t>(static_cast<double>(ticks) * g_ns_per_tick);
}

bool pin_current_thread(int cpu) noexcept {
#ifdef _WIN32
    if (cpu < 0 || cpu >= 64) return false;
    return SetThreadAffinityMask(GetCurrentThread(), DWORD_PTR{1} << cpu) != 0;
#elif defined(__linux__)
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    return pthread_setaffinity_np(pthread_self(), sizeof(set), &set) == 0;
#else
    (void)cpu;
    return false;
#endif
}

}  // namespace ob
