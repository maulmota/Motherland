#pragma once
#include "game.hpp"
#include "difficulty.hpp"
#include <raylib.h>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace ml {

class Career;
class ExpeditionRecords;
enum class UiScreen { Title, Host, Join, Playing, Pause, Gallery };
enum class UiAction { None, Solo, Host, Join, Restart, Title, Quit, Choose, Fullscreen, Mute, Proceed, Rejoin, RetryInternet, RunHistory };

// Use the same world anchor for the health strip and floating impact amount.
constexpr float healthBarY(EnemyKind kind){
    switch(kind){
        case EnemyKind::Hound:return 1.28f;
        case EnemyKind::Spitter:return 2.05f;
        case EnemyKind::Raider:return 2.24f;
        case EnemyKind::Gunner:return 2.29f;
        case EnemyKind::Drone:return 2.08f;
        case EnemyKind::Warden:return 2.55f;
        case EnemyKind::Hexer:return 2.4f;
        case EnemyKind::Breaker:return 3.18f;
        case EnemyKind::Elite:return 3.2f;
        case EnemyKind::Boss:return 4.5f;
        default:return 2.91f;
    }
}
// Pixel bounds shared by hit text, elite badges and health bars. Reserve
// extra space above Mote for the tilting brim. Project each frame so zoom,
// motion settings and the dual-guardian camera use the same silhouette.
struct DiverBounds {
    Rectangle box{};
    static DiverBounds project(const Camera3D& camera,const Player& p) {
        if(!p.active || p.hp<=0 || camera.fovy<=0.f)return {};
        const float height=p.diver==Diver::Mote?2.54f:2.04f;
        const auto top=GetWorldToScreen({p.pos.x,height,p.pos.z},camera);
        const auto foot=GetWorldToScreen({p.pos.x,0,p.pos.z},camera);
        const float px=GetScreenHeight()/camera.fovy;
        const float r=px*(p.diver==Diver::Mote?.69f:.55f);
        return {{foot.x-r,top.y-px*.29f,2*r,foot.y-top.y+.42f*px}};
    }
    // Important plates follow their target up. Drop plain health strips
    // instead of displacing them onto an unrelated enemy.
    float strip(Vector2 at,float half,float scale,float above=0) const {
        const float x=at.x*scale,y=at.y*scale;
        if(box.width<=0 || x+half*scale<=box.x || x-half*scale>=box.x+box.width ||
           y+10*scale<=box.y || y-above*scale>=box.y+box.height)return at.y;
        return box.y/scale-12.f;
    }
};
struct UiFrame {
    const State& world;
    const Map& map;
    Camera3D camera{};             // Actual render camera for world markers.
    int localSlot{};               // -1 while connecting.
    bool multiplayer{}, host{};
    std::string_view status{};     // Net::status(), if online.
    std::string_view invite{};     // Host key. Only displayed in pause.
    bool muted{}, fullscreen{};
    int ping{};                    // Round trip in ms.
    uint16_t port{42963};
    std::string_view localAddress{}; // Preferred local IPv4, supplied by the host.
    float snapshotAge{};            // Seconds since the guest last heard from the host.
    bool dedicated{};               // Server has no player slot. Every connected diver is a guest.
    int startParty{1};               // Minimum party size at the dedicated lobby.
    const Career* career{};
    bool serverClosed{};
    bool justUnlocked{};
    std::uint8_t unlockedSwaps{};
    bool simulated{};
    bool motion{true};              // Follow the same F3 setting as the camera.
    bool canRejoin{}, rejoining{};   // Keep a dedicated clear visible during return.
    const ExpeditionRecords* records{}; // Local personal bests and completed Blackout pairs.
    bool internet{};
    std::string_view internetInvite{}; // Host only. For copying, never for display.
    std::string_view internetStatus{};
    bool internetFailed{};
    bool runHistory{};              // Personal run stats on this device.
    std::int8_t lootFocus{-1};       // Signal selected while solo time is paused.
};

struct UiCommand {
    UiAction action{UiAction::None};
    std::string address;
    uint16_t port{42963};
    std::string key;               // Host blank generates a key.
    std::optional<uint32_t> seed;   // Empty selects a fresh random run.
    int choice{-1};                // Zero-based index for Input::choice.
    Diver diver{Diver::Vesper};     // Selected for Solo/Host/Join and kept across restarts.
    bool alternate{};
    std::uint8_t tune{};
    int theme{-1};                 // Applies to a random opener only.
    Difficulty difficulty{Difficulty::Standard};
    int bots{};                    // Requested AI allies for Solo or Host. Guests take priority.
    std::uint8_t deal{};           // Draft selection or the optional assault on Proceed.
    int partnerIndex{};         // One AI only. Select any of the three complementary divers.
    bool internet{};
    std::string internetInvite;    // Canonical guest invite, retained only for retry.
    std::int8_t lootFocus{-1};
};

// Construct and destroy while the window/context is live. Load from assetRoot/fonts/.
// Call update once before simulation, draw last in screen space after postprocessing.
// Disable raylib's default ESC handling (SetExitKey(KEY_NULL)). UI owns ESC/Start,
// M/F11 and choices. Main applies commands, calls startPlay() on successful launch
// or toTitle() after ending a session, and notify() on connection failure.
// Pause freezes solo and a host without guests. Always poll the network, even
// when paused. Send neutral local input during a live online menu.
// Game bindings in main: WASD move / mouse aim / hold LMB attack / RMB power /
// Space dash / Q cycle / 1-3 elements / R ultimate / E interact. Pad: LS move, RS aim, RT or X
// attack, LT or Y power, A or RB dash, LB cycle, D-pad left/up/right elements.
class Ui final {
public:
    explicit Ui(std::string assetRoot = "assets");
    ~Ui();
    Ui(const Ui&) = delete;
    Ui& operator=(const Ui&) = delete;

    UiScreen screen{UiScreen::Title};
    UiCommand update(const UiFrame&);
    void events(const State&);
    void draw(const UiFrame&);
    bool capturesInput(const UiFrame&) const;
    bool inventoryOpen() const;
    void setDiver(Diver);
    Diver diver() const;
    void setDifficulty(Difficulty);
    Difficulty difficulty() const;
    void setPresets(unsigned);
    unsigned presets() const;
    void startPlay();
    void toTitle();
    void notify(std::string_view message);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace ml
