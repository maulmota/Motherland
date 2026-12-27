#pragma once
#include "game.hpp"
#include "geo.hpp"
#include <memory>
#include <string>

namespace ml {
class Fx;
class Aftermath;
struct FrameLook {
    float seconds{}, impact{}, hurt{}, fringe{1.f}, exposure{1.f};
    int localSlot{};
    bool high{true};
    float resolution{1.f};
};
struct RenderMetrics {
    int staticTris{}, dynamicTris{}, fxTris{}, visibleChunks{};
    int lights{}, sceneWidth{}, sceneHeight{};
};
class Renderer {
public:
    explicit Renderer(const std::string& assetRoot="assets");
    ~Renderer();
    Renderer(const Renderer&)=delete;
    Renderer& operator=(const Renderer&)=delete;
    void rebuild(const Map& map);
    void render(const State& state, const Fx& fx, const Camera3D& view, const FrameLook& look, const Aftermath* aftermath=nullptr);
    RenderMetrics metrics() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
Camera3D isometricCamera(Vec2 floorTarget,float height,float rise=1.28f,float rotation=.78539816f);
} // namespace ml
