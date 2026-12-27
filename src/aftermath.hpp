#pragma once

#include "game.hpp"
#include "geo.hpp"
#include <memory>

namespace ml {

// Presentation-only remnants. Consume each tick's State::events the same way
// as Fx. Advance between packets with no events and dt in unpaused seconds.
class Aftermath final {
public:
    Aftermath();
    ~Aftermath();
    Aftermath(Aftermath&&) noexcept;
    Aftermath& operator=(Aftermath&&) noexcept;
    Aftermath(const Aftermath&)=delete;
    Aftermath& operator=(const Aftermath&)=delete;

    void reset();
    void update(const State&, const Map&, float dt);
    // Append before airborne smoke in the alpha pass. No extra lights required.
    void draw(Geo& opaque, Geo& additive, Geo& alpha, Vector3 cameraTarget, float seconds) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace ml
