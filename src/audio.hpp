#pragma once
#include "game.hpp"
#include <filesystem>
#include <memory>
namespace ml {
class Mixer {
public:
    explicit Mixer(bool enable);
    ~Mixer();
    // With Mixer(false), record 48 kHz PCM16 WAV independently of mute.
    // Each frame call, including dt=0, starts a block of 800 stereo sample
    // frames. Call frame before events. Check endCapture for write errors.
    bool beginCapture(const std::filesystem::path& output);
    bool endCapture();
    void frame(float dt,bool playing,bool paused,bool boss,bool mute);
    void events(const State& s,int local);
    void confirm();
    void reset();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace ml
