#include "app/Benchmark.h"
#include "world/Scene.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <print>

#include <windows.h>

#include <psapi.h> // needs <windows.h>

namespace {
double millis(Benchmark::Clock::duration d) { return std::chrono::duration<double, std::milli>(d).count(); }
std::size_t peakBytes() {
    PROCESS_MEMORY_COUNTERS counters{};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof counters))
        return counters.PeakWorkingSetSize;
    return 0;
}
} // namespace

void Benchmark::worldReady(const Scene &scene) {
    world_ = Clock::now();
    std::size_t triangles = 0;

    for (const SharedMesh &mesh : scene.meshes)
        triangles += mesh->triangles().size() / 3;

    std::println("Scene: {:.1f} ms | {} meshes | {} triangles | {} instances", millis(world_ - start_), scene.meshes.size(), triangles, scene.instances.size());
}

void Benchmark::rendererReady() const {
    std::println("Renderer: {:.1f} ms", millis(Clock::now() - world_));
}

void Benchmark::frame(Clock::time_point start) {
    frames_.push_back(millis(Clock::now() - start));
}

void Benchmark::report() const {
    if (frames_.empty())
        return;

    std::println("First frame: {:.2f} ms | peak RSS: {:.1f} MiB", frames_.front(), double(peakBytes()) / (1024 * 1024));

    if (frames_.size() < 2)
        return;

    std::vector times(frames_.begin() + 1, frames_.end());
    std::ranges::sort(times);
    const double mean = std::accumulate(times.begin(), times.end(), 0.) / static_cast<double>(times.size());
    const auto p95 = static_cast<std::size_t>(std::ceil(.95 * static_cast<double>(times.size()))) - 1;
    std::println("Frames: {} | mean {:.2f} ms | p95 {:.2f} ms | {:.1f} FPS", times.size(), mean, times[p95], mean > 0 ? 1000. / mean : 0.);
}
