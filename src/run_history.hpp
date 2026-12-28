#pragma once
#include "game.hpp"
#include "history_store.hpp"
#include <filesystem>
#include <memory>

namespace ml {
// Personal playtest notes. Only pass authoritative states, never interpolated
// video frames, predicted inputs, connection settings or other players' data.
enum class RunRole { Solo, Host, Guest };
enum class RunExit { Abandoned, Restarted, Disconnected };

class RunHistory final {
public:
    RunHistory();
    ~RunHistory();
    RunHistory(const RunHistory&)=delete;
    RunHistory& operator=(const RunHistory&)=delete;

    void configure(const std::filesystem::path& profile) noexcept;
    bool enabled() const noexcept;
    bool setEnabled(bool value) noexcept;
    void enter(const State&,int slot,RunRole,bool crossing=false,bool resumed=false) noexcept;
    void observe(const State&,int slot,int pingMs=0) noexcept;
    void finish(RunExit reason=RunExit::Abandoned) noexcept;
    bool takeFailure() noexcept;
    void flush() noexcept;

private:
    struct District;
    std::unique_ptr<District> current;
    HistoryStore store;
    bool configured{},failed{};
};
} // namespace ml
