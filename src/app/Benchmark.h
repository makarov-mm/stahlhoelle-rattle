#pragma once
#include <chrono>
#include <vector>

struct Scene;

// Capture-only wall-clock timings. The first frame includes pipeline warmup.
class Benchmark {
public:
    using Clock = std::chrono::steady_clock;
    void worldReady(const Scene &);
    void rendererReady() const;
    void frame(Clock::time_point start);
    void report() const;

private:
    Clock::time_point start_ = Clock::now(), world_{};
    std::vector<double> frames_;
};
