#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace ml {

// Configure and toggle from profile setup or settings. Only submit() runs
// during play. A successful submission is queued, and may be superseded by
// the next snapshot of that district. Check takeFailure() for writer errors.
class HistoryStore {
public:
    HistoryStore();
    ~HistoryStore();
    HistoryStore(const HistoryStore&)=delete;
    HistoryStore& operator=(const HistoryStore&)=delete;

    void configure(const std::filesystem::path& profile) noexcept;
    bool enabled() const noexcept;
    bool setEnabled(bool enable) noexcept;
    bool submit(std::string runId, std::uint32_t depth, std::string json) noexcept;
    void flush() noexcept;
    bool takeFailure() noexcept;

private:
    struct Impl;
    std::atomic_bool failed{};
    std::unique_ptr<Impl> impl;
};

} // namespace ml
