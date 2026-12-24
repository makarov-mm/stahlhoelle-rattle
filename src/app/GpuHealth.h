#pragma once
// Remembers, per GPU and driver, whether hardware ray tracing has been seen to work. A crash or a lost device while
// it runs makes later launches start on the compute BVH tracer, until the driver (or the GPU) changes.

#include <filesystem>
#include <map>
#include <string>
#include <string_view>

class GpuHealth {
  public:
    enum class Verdict { Unknown, Good, Failed };

    // An empty directory keeps everything in memory (captures and checks).
    // Only the first live instance reads crash markers and writes: a second copy of the game cannot mistake
    // the probe of the first one for a crash.
    explicit GpuHealth(std::filesystem::path directory = {});
    ~GpuHealth();
    GpuHealth(const GpuHealth &) = delete;
    GpuHealth &operator=(const GpuHealth &) = delete;

    // A previous launch died while probing hardware ray tracing: that device and driver are marked as failed.
    // Returns true if such a crash was found.
    bool recover_from_crash();

    [[nodiscard]] Verdict verdict(std::string_view key) const;
    [[nodiscard]] bool hardwareBlocked(std::string_view key) const { return verdict(key) == Verdict::Failed; }

    // Before the first hardware frames of an unverified device: leaves a marker that only a crash leaves behind.
    void begin_probe(std::string_view key);
    [[nodiscard]] bool probing() const { return !probeKey_.empty(); }
    // Enough frames went through: the device and driver are known to work.
    void confirm();
    void mark_failed(std::string_view key);
    // The player wants another attempt: the next launch probes the device again. False if that could not be stored.
    bool allow_retry(std::string_view key);
    // Normal exit or an error unrelated to ray tracing: an unfinished probe proves nothing either way.
    void end_session();

  private:
    [[nodiscard]] bool persistent() const;
    bool save() const;
    [[nodiscard]] std::filesystem::path state_file() const;
    [[nodiscard]] std::filesystem::path probe_file() const;

    std::filesystem::path directory_;
    std::map<std::string, Verdict, std::less<>> verdicts_;
    std::string probeKey_;
    void *lock_{};
};
