#include "net.hpp"
#include "run_clock.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <enet/enet.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <deque>
#include <limits>
#include <numbers>
#include <random>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifndef ML_GAME_BUILD
#define ML_GAME_BUILD 0u
#endif

namespace ml {
namespace {
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
using Time = Clock::time_point;
using Byte = std::uint8_t;
using U32 = std::uint32_t;

constexpr U32 Protocol = NetProtocol; // Gameplay source compatibility is checked separately.
constexpr U32 GameplayBuild = static_cast<U32>(ML_GAME_BUILD);
constexpr std::size_t PacketLimit = 16 * 1024;
constexpr std::size_t HeaderBytes = 5;
constexpr std::size_t SinglePacket = ENET_HOST_DEFAULT_MTU - sizeof(ENetProtocolHeader) -
                                     sizeof(ENetProtocolSendFragment) - sizeof(enet_uint32);
constexpr int TransportSlots = 8; // Spare handshakes never count toward the four-player team.
constexpr int EdgeCopies = 6;
// A guest can miss seven 20 Hz sends while loss, jitter and reordering overlap.
// Age cues in both domains so paused worlds also stop replaying them.
constexpr auto CueLifetime = 450ms;
constexpr U32 CueTicks = static_cast<U32>(CueLifetime.count() * 60 / 1000);
constexpr int AllSlots = (1 << MaxPlayers) - 1;
static_assert(MaxPlayers == 4 && boonCount < 32);
enum Channel : Byte { Control, Realtime, Impulse, ChannelCount };
enum class Message : Byte { Hello, Welcome, Command, Snapshot, PackedSnapshot, Slice };
enum Reason : U32 { Lost, Closed, Incompatible, BadKey, Full, Invalid, TimedOut, Overloaded, BadState, StillConnected, SeatExpired };

const char* describe(U32 reason) {
    switch (reason) {
    case Closed: return "The host closed the run";
    case Incompatible: return "Builds differ. Use the same release";
    case BadKey: return "Invite key did not match";
    case Full: return "Run full. All four slots are taken";
    case Invalid: return "Invalid co-op data";
    case TimedOut: return "No reply. Check the UDP port or try a different host.";
    case Overloaded: return "Too many commands. Try reconnecting";
    case BadState: return "The host could not encode game state";
    case SeatExpired: return "Seat expired. Join again to start fresh";
    case StillConnected: return "Previous connection still active. Try again shortly";
    default: return "Connection lost. Rejoin the host";
    }
}

std::string trim(std::string_view input) {
    const auto start = input.find_first_not_of(" \r\n\t");
    if (start == std::string_view::npos) return {};
    return std::string(input.substr(start, input.find_last_not_of(" \r\n\t") - start + 1));
}

std::string invite(std::string_view text) {
    auto result = trim(text);
    if (result.size() < 4 || result.size() > 24) return {};
    for (char& c : result) {
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (!(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') && c != '-') return {};
    }
    return result;
}

std::string newInvite() {
    constexpr std::string_view alphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    std::string result(8, ' ');
    std::random_device device;
    std::uniform_int_distribution<std::size_t> pick(0, alphabet.size() - 1);
    for (auto& c : result) c = alphabet[pick(device)];
    return result;
}

using GuestToken = std::array<U32, 4>;

GuestToken newToken() {
    GuestToken token{};
    std::random_device device;
    std::uniform_int_distribution<U32> draw;
    for (auto& word : token) word = draw(device);
    return token;
}

bool validHost(std::string_view name) {
    if (name.empty() || name.size() > 253 || name.front() == '.' || name.back() == '.') return false;
    std::size_t label = 0;
    char prev = 0;
    for (const char c : name) {
        if (c == '.') {
            if (label == 0 || prev == '-') return false;
            label = 0;
        } else {
            if ((c == '-' && label == 0) || ++label > 63) return false;
            if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') && c != '-') return false;
        }
        prev = c;
    }
    return prev != '-';
}

bool newer(U32 a, U32 b) {
    return a != b && a - b < 0x80000000u;
}

// A deal belongs to exactly one card or to the Ark confirmation.
bool validDeal(const Input& input) {
    static_assert(maxDeal < 8);
    if (input.proceed) return input.choice < 0 && input.deal <= 1;
    return !input.deal || (input.choice >= 0 && input.choice < redrawChoice && input.deal <= maxDeal);
}

struct Runtime {
    const bool ready = enet_initialize() == 0;
    ~Runtime() { if (ready) enet_deinitialize(); }
};

std::shared_ptr<Runtime> runtime() {
    // A resolver finishing after cancellation still needs the socket runtime.
    static const auto shared = std::make_shared<Runtime>();
    return shared;
}

struct Resolution {
    ENetAddress address{};
    std::atomic<bool> ready{};
};

// Only enemies depend on a baseline. The rest of the world, including all
// players, timers, hazards and input acknowledgements, is always sent in full.
struct EnemyFrame {
    U32 epoch{}, serial{}, tick{}, eventEnd{};
    int count{};
    std::array<Enemy, MaxEnemies> rows{};
};

struct FrameHistory {
    // At 20 Hz the sender accepts ACKs up to a second old. A longer receive
    // window covers in-flight snapshots and brief bursts of urgent updates.
    static constexpr U32 Capacity = 32, MaxAge = 20;
    std::array<EnemyFrame, Capacity> frames{};

    const EnemyFrame* find(U32 epoch, U32 serial) const {
        const auto& f = frames[serial % Capacity];
        return serial && f.epoch == epoch && f.serial == serial ? &f : nullptr;
    }
    void save(U32 epoch, U32 serial, const State& s, U32 eventEnd) {
        auto& f = frames[serial % Capacity];
        f.epoch = epoch;
        f.serial = serial;
        f.tick = s.tick;
        f.eventEnd = eventEnd;
        f.count = s.enemyCount;
        std::copy_n(s.enemies.begin(), s.enemyCount, f.rows.begin());
    }
};

// A symmetric, little-endian codec. Never copy C++ layouts, padding, vtables or
// platform-sized values to the wire. Decode to a fresh State, commit on exact fit.
struct Wire {
    std::vector<Byte> bytes;
    std::span<const Byte> source;
    std::size_t offset{};
    bool reading{}, ok{true};

    explicit Wire(Message kind) {
        bytes.reserve(kind == Message::Snapshot ? 2048 : 48);
        raw(Protocol, 4);
        raw(static_cast<Byte>(kind), 1);
    }
    explicit Wire(std::span<const Byte> span) : source(span), reading(true) {}
    explicit Wire(const ENetPacket& packet) : source(packet.data, packet.dataLength), reading(true) {}

    bool done() const { return ok && (reading ? offset == source.size() : bytes.size() <= PacketLimit); }

    // Compress a snapshot once before ENet decides how many datagrams it needs.
    // The channel itself stays uncompressed. Small inputs avoid the extra work.
    void packSnapshot(void* coder) {
        if (bytes.size() <= 96) return;
        std::vector<Byte> packed(bytes.size());
        std::copy_n(bytes.begin(), HeaderBytes, packed.begin());
        packed[4] = static_cast<Byte>(Message::PackedSnapshot);
        ENetBuffer payload{};
        payload.data = bytes.data() + HeaderBytes;
        payload.dataLength = bytes.size() - HeaderBytes;
        packed[5] = static_cast<Byte>(payload.dataLength);
        packed[6] = static_cast<Byte>(payload.dataLength >> 8);
        const auto n = enet_range_coder_compress(coder, &payload, 1, payload.dataLength, packed.data() + 7,
                                                 packed.size() - 8);
        if (n) {
            packed.resize(n + 7);
            bytes.swap(packed);
        }
    }

    bool unpackSnapshot(void* coder) {
        const auto n = raw(0, 2);
        if (!ok || n == 0 || n > PacketLimit - HeaderBytes || offset == source.size()) return false;
        bytes.resize(n);
        if (n != enet_range_coder_decompress(coder, source.data() + offset, source.size() - offset, bytes.data(), n))
            return false;
        source = bytes;
        offset = 0;
        return true;
    }

    U32 raw(U32 value, unsigned count) {
        if (!ok) return 0;
        if (reading) {
            if (count > source.size() - offset) { ok = false; return 0; }
            value = 0;
            for (unsigned i = 0; i < count; ++i) value |= U32(source[offset++]) << (8 * i);
        } else {
            for (unsigned i = 0; i < count; ++i) bytes.push_back(static_cast<Byte>(value >> (8 * i)));
        }
        return value;
    }
    void word(U32& n) { n = raw(n, 4); }
    // Run-local entity identifiers are typically one or two bytes. Large IDs
    // still round-trip, and malformed encodings cannot read past the frame.
    void id(U32& n) {
        if (!reading) {
            U32 value = n;
            do {
                const U32 next = value >> 7;
                raw((value & 127u) | (next ? 128u : 0u), 1);
                value = next;
            } while (value);
        } else {
            n = 0;
            for (unsigned shift = 0; shift <= 28; shift += 7) {
                const U32 b = raw(0, 1);
                if (shift == 28 && b > 15) { ok = false; return; }
                if (shift && b == 0) { ok = false; return; } // Reject overlong encodings.
                n |= (b & 127u) << shift;
                if (!(b & 128u)) return;
            }
        }
    }
    // Expedition totals can outgrow a 16-bit first-district counter.
    void counter(int& value) {
        U32 n = static_cast<U32>(value);
        id(n);
        if (n > static_cast<U32>(std::numeric_limits<int>::max())) { ok = false; return; }
        value = static_cast<int>(n);
    }
    template<class T>
    void range(T& value, int lo, int hi) {
        const U32 span = static_cast<U32>(hi - lo);
        const U32 input = static_cast<U32>(value) - static_cast<U32>(lo);
        if (!reading && input > span) ok = false;
        const U32 result = raw(input, span <= 255 ? 1 : span <= 65535 ? 2 : 4);
        if (result > span) ok = false;
        value = static_cast<T>(ok ? lo + static_cast<int>(result) : lo);
    }
    void flag(bool& b) {
        int n = b ? 1 : 0;
        range(n, 0, 1);
        b = n != 0;
    }
    template<class T>
    void kind(T& k, T last) { range(k, 0, static_cast<int>(last)); }
    void number(float& f) {
        f = std::bit_cast<float>(raw(std::bit_cast<U32>(f), 4));
        if (!std::isfinite(f) || std::abs(f) > 1.0e6f) ok = false;
    }
    void fixed(float& f, float scale = 256.0f) {
        if (!std::isfinite(f)) { ok = false; return; }
        int q = static_cast<int>(std::round(std::clamp(f * scale, -32768.0f, 32767.0f)));
        range(q, -32768, 32767);
        f = static_cast<float>(q) / scale;
    }
    void angle(float& f) {
        if (!reading) f = std::remainder(f, 2.0f * std::numbers::pi_v<float>);
        fixed(f, 8192.0f);
        if (std::abs(f) > 3.142f) ok = false;
    }
    void position(Vec2& v) { fixed(v.x, 128.0f); fixed(v.z, 128.0f); }

    // Bit three requests an existing seat only. Normal joins can start fresh.
    void loadout(bool& alternate, Byte& tune, bool& resumeOnly) {
        int bits = int(alternate) | (int(tune) << 1) | (int(resumeOnly) << 3);
        range(bits, 0, 15);
        alternate = (bits & 1) != 0;
        tune = static_cast<Byte>((bits >> 1) & 3);
        resumeOnly = (bits & 8) != 0;
    }
    // A guest can miss the prior payout packet, the actual fight or both.
    // Keep that distinction in the original one-byte Welcome indication.
    void admission(bool& resumed, MissedClears& missed) {
        int bits = int(resumed) | (int(missed.current) << 1) | (int(missed.previous) << 2);
        range(bits, 0, 7);
        resumed = (bits & 1) != 0;
        if (!resumed && bits) ok = false;
        missed = {bool(bits & 2), bool(bits & 4)};
    }
    void upgrades(Player& p, U32 flags) {
        const auto mod = flags & 3u;
        p.fused = (flags & 4u) != 0;
        if (mod == 3 || (!mod && p.fused)) { ok = false; return; }
        p.mutation = mod ? diverMod(p.diver, mod == 2) : Mutation::None;
        p.reactor = static_cast<Byte>((flags >> 3) & 3u);
        p.pact = (flags & 32u) != 0;
        if (flags & 64u) {
            const auto supply = raw(U32(p.scrap) | (p.linkTicks ? 128u : 0u), 1);
            p.scrap = static_cast<Byte>(supply & 127u);
            if (!supply || p.scrap > 99) { ok = false; return; }
            if (supply & 128u) range(p.linkTicks, 1, linkWindowTicks);
        }
        if (flags & 128u) {
            if (!installed(p, Mutation::Scissor) && !installed(p, Mutation::Foundry) &&
                !installed(p, Mutation::Recall)) { ok = false; return; }
            range(p.pinTicks, 1, 65535);
            position(p.pin);
        }
    }
    // The presence mask supplies the order. Each owned boon contributes
    // one digit in its own radix (the cap). Start another byte only when
    // the next digit would exceed 256 combinations. No length prefix.
    void boons(Player& p, bool stacked) {
        static_assert([] {
            for (int i = 0; i < boonCount; ++i)
                if (boonCap(static_cast<Boon>(i)) < 1 || boonCap(static_cast<Boon>(i)) > 5) return false;
            return true;
        }());
        word(p.boons);
        if (p.boons >> boonCount) { ok = false; return; }
        if (reading) p.bonusRanks = {};
        if (!stacked) return;
        U32 remaining = p.boons;
        bool any = false;
        while (remaining) {
            U32 code = reading ? raw(0, 1) : 0;
            U32 place = 1;
            while (remaining) {
                const int i = std::countr_zero(remaining);
                const U32 cap = boonCap(static_cast<Boon>(i));
                if (place * cap > 256) break;
                remaining &= remaining - 1;
                auto& extra = p.bonusRanks[i];
                if (reading) {
                    extra = static_cast<Byte>(code % cap);
                    code /= cap;
                } else {
                    if (extra >= cap) { ok = false; return; }
                    code += extra * place;
                }
                place *= cap;
                any |= extra != 0;
            }
            if (!reading) raw(code, 1);
            else if (code) { ok = false; return; } // Nonzero unused digits.
        }
        if (!any) ok = false; // Empty stacks must omit the extension.
    }
    void player(Player& p) {
        // Codes 0, 1 and 2 mean stock, first and second for this diver.
        // Bit two adds the other mod. Code 7 alone is the empty seat.
        U32 build = 7u;
        if (!reading && p.active) {
            const auto mod = p.mutation == Mutation::None ? 0u :
                             p.mutation == diverMod(p.diver, false) ? 1u :
                             p.mutation == diverMod(p.diver, true) ? 2u : 3u;
            if (mod == 3 || p.reactor > 3 || p.scrap > 99 ||
                (!p.pinTicks && p.pin != Vec2{})) { ok = false; return; }
            build = mod | (U32(p.fused) << 2) | (U32(p.reactor) << 3) | (U32(p.pact) << 5) |
                    (p.scrap || p.linkTicks ? 64u : 0u) | (p.pinTicks ? 128u : 0u);
        }
        const auto upgradesByte = raw(build, 1);
        p.active = upgradesByte != 7u;
        if (!p.active) return;
        // Keep the weapon, meter, variant and card state in one byte.
        // Validate before masking so an invalid host value never aliases a real kit.
        bool stacked = false;
        if (reading) {
            const auto kit = raw(0, 1);
            p.diver = static_cast<Diver>(kit & 3u);
            p.charge = static_cast<Byte>((kit >> 2) & 3u);
            p.alternate = (kit & 16u) != 0;
            p.redrawn = (kit & 32u) != 0;
            stacked = (kit & 64u) != 0;
            p.choosing = (kit & 128u) != 0;
            if (!validDiver(p.diver)) ok = false;
        } else {
            if (!validDiver(p.diver) || p.charge > 3 || p.risk < -1 || p.risk > 5) { ok = false; return; }
            for (int i = 0; i < boonCount; ++i) {
                if (!p.bonusRanks[i]) continue;
                if (!(p.boons & (1u << i))) { ok = false; return; }
                stacked = true;
            }
            raw(static_cast<U32>(p.diver) | (U32(p.charge) << 2) | (U32(p.alternate) << 4) |
                (U32(p.redrawn) << 5) | (U32(stacked) << 6) | (U32(p.choosing) << 7), 1);
        }
        number(p.ultimate); // Rounding to 100 early would light the ready prompt before release.
        if (p.ultimate < 0 || p.ultimate > 100) ok = false;
        id(p.renown);
        position(p.pos); position(p.vel);
        angle(p.yaw); number(p.stride);
        number(p.hp); number(p.maxHp); number(p.energy); number(p.maxEnergy);
        kind(p.element, Element::Corruption); kind(p.action, Action::Down);
        // Preserve the old combo byte's footprint. Reject overflow before
        // packing so an invalid combo cannot silently change a player's skill.
        if (!reading && (p.combo < 0 || p.combo > 3 || p.tune > 3)) { ok = false; return; }
        int motion = p.combo | (int(p.tune) << 2) | (int(p.castingUltimate) << 4) | ((p.risk + 1) << 5);
        range(motion, 0, 255);
        p.combo = motion & 3;
        p.tune = static_cast<Byte>((motion >> 2) & 3);
        p.castingUltimate = (motion & 16) != 0;
        if (p.castingUltimate && p.action != Action::Cast) ok = false;
        p.risk = ((motion >> 5) & 7) - 1;
        if (p.risk > 5) ok = false;
        // HUD meters and readiness thresholds must agree with the authority.
        // Sparse status timers carry millisecond precision while in effect.
        U32 effects = 0;
        for (unsigned i = 0; i < p.afflictions.size(); ++i)
            if (p.afflictions[i] != 0) effects |= 1u << i;
        if (p.trait != 0) effects |= 16u;
        if (p.shield != 0) effects |= 32u;
        if (p.tempo != 0) effects |= 64u;
        if (p.focus) effects |= 128u;
        effects = raw(effects, 1);
        for (unsigned i = 0; i < p.afflictions.size(); ++i) {
            auto& timer = p.afflictions[i];
            if (effects & (1u << i)) fixed(timer, 1024.f);
            if (timer < 0 || timer > 10) ok = false;
        }
        if (effects & 16) number(p.trait);
        if (effects & 32) number(p.shield);
        if (effects & 64) fixed(p.tempo, 1024.f);
        if (effects & 128) id(p.focus);
        range(p.procMask, 0, 255);
        upgrades(p, upgradesByte);
        if (p.trait < 0 || p.trait > 100 || p.shield < 0 || p.shield > 100 ||
            p.tempo < 0 || p.tempo > 10) ok = false;
        fixed(p.phase, 16384.0f); fixed(p.duration, 1024.0f); fixed(p.chain, 1024.0f);
        fixed(p.dashCd); fixed(p.castCd); fixed(p.invuln); fixed(p.hurt); fixed(p.revive);
        for (auto& choice : p.choices) range(choice, 0, boonCount - 1);
        counter(p.level); counter(p.kills); fixed(p.reach);
        boons(p, stacked);
        if (p.maxHp <= 0 || p.maxEnergy <= 0 || p.reach < 0 || p.reach > 32) ok = false;
    }
    void enemy(Enemy& e) {
        id(e.id); kind(e.kind, EnemyKind(enemyKindCount-1)); kind(e.action, EnemyAction::Dead);
        kind(e.affix, Affix::Rupture); kind(e.bossForm, BossForm(bossFormCount-1));
        // Sparse fields are self-contained in this single frame. A missed packet
        // can never remove a target, an attack tell or a status from a later one.
        const U32 fields = raw((e.vel != Vec2{} ? 1u : 0u) | (e.hp != e.maxHp ? 2u : 0u) |
                               (e.phase != 0 ? 4u : 0u) | (e.duration != 0 ? 8u : 0u) |
                               (e.hurt != 0 ? 16u : 0u) | (e.burning != 0 ? 32u : 0u) |
                               (e.corrupted != 0 ? 64u : 0u) | (e.pattern || e.stage ? 128u : 0u), 1);
        position(e.pos);
        if (fields & 1) position(e.vel);
        position(e.target); angle(e.yaw); number(e.maxHp);
        if (fields & 2) number(e.hp);
        else e.hp = e.maxHp;
        fixed(e.radius); fixed(e.stride);
        if (fields & 4) fixed(e.phase, 16384.0f);
        if (fields & 8) fixed(e.duration, 1024.0f);
        if (fields & 16) fixed(e.hurt);
        if (fields & 32) fixed(e.burning);
        if (fields & 64) fixed(e.corrupted);
        if (fields & 128) { range(e.pattern, -1, 254); range(e.stage, -1, 254); }
    }
    // Encode a displacement in units of the existing fixed-point grid.
    // Quantize the endpoints first, so deltas never accumulate rounding drift.
    static int grid(float n, float scale) {
        return static_cast<int>(std::round(std::clamp(n * scale, -32768.f, 32767.f)));
    }
    void displacement(float& value, float base, float scale, int advance = 0) {
        if (!std::isfinite(value)) { ok = false; return; }
        const int origin = grid(base, scale) + advance;
        const int d = grid(value, scale) - origin;
        const auto code = raw(std::abs(d) <= 127 ? U32(d + 127) : 255u, 1);
        if (code == 255) return fixed(value, scale);
        const int q = origin + static_cast<int>(code) - 127;
        if (q < -32768 || q > 32767) ok = false;
        value = static_cast<float>(q) / scale;
    }
    void displacement(Vec2& v, Vec2 base, Vec2 velocity = {}, int ticks = 0) {
        // Predict only the coding origin. Integer math on the transmitted grid
        // gives both machines exactly the same origin, even at 350 ms RTT.
        displacement(v.x, base.x, 128.f, grid(velocity.x, 128.f) * ticks / 60);
        displacement(v.z, base.z, 128.f, grid(velocity.z, 128.f) * ticks / 60);
    }
    void turn(float& yaw, float previous) {
        // Delta on the same signed 16-bit circular representation as angle().
        if (!reading) {
            if (!std::isfinite(yaw)) { ok = false; return; }
            previous = std::remainder(previous, 2.f * std::numbers::pi_v<float>);
            yaw = std::remainder(yaw, 2.f * std::numbers::pi_v<float>);
        }
        const U32 origin = U32(grid(previous, 8192.f));
        const U32 code = raw(U32(grid(yaw, 8192.f)) - origin, 2);
        const int q = static_cast<int>((code + origin + 32768u) & 65535u) - 32768;
        yaw = static_cast<float>(q) / 8192.f;
        if (std::abs(yaw) > 3.142f) ok = false;
    }
    void enemyDelta(Enemy& e, int row, const EnemyFrame& base, int ticks) {
        // Local row order can change when a dead enemy leaves the array.
        // Select the old row by identity on the host, never by position alone.
        int index = MaxEnemies;
        if (!reading) {
            if (row < base.count && base.rows[row].id == e.id) index = row;
            else for (int i = 0; i < base.count; ++i) {
                if (base.rows[i].id == e.id) { index = i; break; }
            }
            if (index != MaxEnemies) {
                const auto& b = base.rows[index];
                if (b.kind != e.kind || b.affix != e.affix || b.bossForm != e.bossForm ||
                    b.maxHp != e.maxHp || b.radius != e.radius) index = MaxEnemies;
            }
        }
        // An unchanged row is the common case. Give it a repeated zero symbol.
        int reference = index == row ? 0 : index + 1;
        range(reference, 0, MaxEnemies + 1);
        index = reference ? reference - 1 : row;
        if (index == MaxEnemies) return enemy(e); // New spawn or changed archetype.
        if (index >= base.count) { ok = false; return; }
        const auto& b = base.rows[index];
        if (reading) e = b;
        U32 extra = (e.action != b.action ? 1u : 0u) | (e.duration != b.duration ? 2u : 0u) |
                    (e.hurt != b.hurt ? 4u : 0u) | (e.burning != b.burning ? 8u : 0u) |
                    (e.corrupted != b.corrupted ? 16u : 0u) |
                    (e.pattern != b.pattern || e.stage != b.stage ? 32u : 0u);
        const U32 fields = raw((e.pos != b.pos ? 1u : 0u) | (e.vel != b.vel ? 2u : 0u) |
                               (e.target != b.target ? 4u : 0u) | (e.yaw != b.yaw ? 8u : 0u) |
                               (e.stride != b.stride ? 16u : 0u) | (e.phase != b.phase ? 32u : 0u) |
                               (e.hp != b.hp ? 64u : 0u) | (extra ? 128u : 0u), 1);
        if (fields & 1) displacement(e.pos, b.pos, b.vel, ticks);
        if (fields & 2) displacement(e.vel, b.vel);
        if (fields & 4) displacement(e.target, b.target);
        if (fields & 8) turn(e.yaw, b.yaw);
        if (fields & 16) displacement(e.stride, b.stride, 256.f);
        if (fields & 32) fixed(e.phase, 16384.f);
        if (fields & 64) number(e.hp);
        if (fields & 128) {
            range(extra, 1, 63);
            if (extra & 1) kind(e.action, EnemyAction::Dead);
            if (extra & 2) fixed(e.duration, 1024.f);
            if (extra & 4) fixed(e.hurt);
            if (extra & 8) fixed(e.burning);
            if (extra & 16) fixed(e.corrupted);
            if (extra & 32) { range(e.pattern, -1, 254); range(e.stage, -1, 254); }
        }
    }
    void hazard(Hazard& h) {
        id(h.id); kind(h.kind, HazardKind::Shockwave); kind(h.element, Element::Corruption);
        // Two different beams can round to exactly the same width and
        // lifetime. Preserve authority over the highlighted lane explicitly.
        if (!reading && h.relayShot && !isRelayBeam(h)) ok = false;
        int flags = (h.hostile ? 1 : 0) | (h.pos != h.to ? 2 : 0) | (h.vel != Vec2{} ? 4 : 0) |
                    (h.relayShot ? 8 : 0);
        range(flags, 0, 15);
        h.hostile = (flags & 1) != 0;
        h.relayShot = (flags & 8) != 0;
        position(h.pos);
        if (flags & 2) position(h.to);
        else h.to = h.pos;
        if (flags & 4) position(h.vel);
        fixed(h.radius); fixed(h.phase, 16384.0f); fixed(h.duration, 1024.0f);
    }
    // Spawn effects often accompany an entire wave. Reference the enemy
    // *in this frame* only when every non-positional cue field matches.
    // A replay can outlive the actor or arrive after it has started moving.
    // Keep the original fixed-point location in either case.
    void event(Event& e, const State& s) {
        constexpr U32 SpawnAtOffset = 64, SpawnAtRow = 128;
        static_assert(unsigned(eventKindCount) <= SpawnAtOffset && MaxEnemies <= 128);
        if (!reading && e.kind == EventKind::Spawn && e.element == Element::Corruption &&
            e.slot == -1 && e.id && e.from == e.to && std::isfinite(e.from.x) && std::isfinite(e.from.z)) {
            for (int i = 0; i < s.enemyCount; ++i) {
                const auto& body = s.enemies[i];
                if (body.id != e.id || e.value != float(body.kind) || std::signbit(e.value)) continue;
                if (grid(e.from.x, 128.f) == grid(body.pos.x, 128.f) &&
                    grid(e.from.z, 128.f) == grid(body.pos.z, 128.f)) {
                    raw(SpawnAtRow + i, 1);
                } else {
                    raw(SpawnAtOffset, 1);
                    raw(i, 1);
                    displacement(e.from, body.pos);
                }
                return;
            }
        }
        const auto code = raw(U32(e.kind), 1);
        if (reading && (code >= SpawnAtRow || code == SpawnAtOffset)) {
            const auto row = code == SpawnAtOffset ? raw(0, 1) : code - SpawnAtRow;
            if (!ok || row >= U32(s.enemyCount)) { ok = false; return; }
            const auto& body = s.enemies[row];
            if (!body.id) { ok = false; return; }
            e = {EventKind::Spawn, Element::Corruption, body.pos, body.pos, float(body.kind), -1, body.id};
            if (code == SpawnAtOffset) { displacement(e.from, body.pos); e.to = e.from; }
            return;
        }
        if (code >= U32(eventKindCount)) { ok = false; return; }
        e.kind = static_cast<EventKind>(code);
        kind(e.element, Element::Corruption);
        bool different = e.from != e.to;
        flag(different);
        position(e.from);
        if (different) position(e.to);
        else e.to = e.from;
        number(e.value); range(e.slot, -1, MaxPlayers-1); id(e.id);
        // A basic rail shot has zero extra cells. A quake always has a radius.
        if (e.kind == EventKind::Rail && (e.slot < 0 || e.value < 0)) ok = false;
        if (e.kind == EventKind::Quake && (e.slot < 0 || e.value <= 0)) ok = false;
        if (e.kind == EventKind::Ultimate && (e.slot < 0 || e.value <= 0 || e.id >= unsigned(2*diverCount))) ok = false;
        if (e.kind == EventKind::Spell && (e.slot < 0 || e.value < 0 || e.value > 6 ||
                                           std::trunc(e.value)!=e.value)) ok=false;
        if (e.kind == EventKind::Salvage && (e.slot < 0 || e.value < 0 || e.value >= itemCount ||
                                             std::trunc(e.value)!=e.value)) ok=false;
        if (e.kind == EventKind::Trigger && (e.slot < 0 || e.value < 0 || e.value >= float(Reaction::Count) ||
                                              std::trunc(e.value) != e.value)) ok = false;
    }
    // Thirteen fixed bytes, plus the route call or active raid objective.
    // Trace and installed drives follow from these values, difficulty and seed.
    void district(GridState& g) {
        static_assert(RoomCount == 5 && driveCount < 8);
        word(g.ticks);
        if (reading) {
            const auto sites = raw(0, 1);
            g.taken = static_cast<Byte>(sites & 15u);
            g.legacy = static_cast<Drive>((sites >> 4) & 7u);
            g.raid = (sites & 128u) != 0;
        }
        // Validate before packing too. A high bit must never change another field.
        if (g.taken > 15 || g.legacy > Drive::None) { ok = false; return; }
        if (!reading) raw(U32(g.taken) | (U32(g.legacy) << 4) | (U32(g.raid) << 7), 1);
        range(g.hold, 0, crewHoldTicks);
        static_assert(MaxPlayers == 4);
        bool hasCalls = g.calls != 0;
        bool timed=g.raidTicks!=0, marked=g.raidTarget!=0;
        if (reading) {
            const auto channel = raw(0, 1);
            timed=(channel & 64u)!=0;
            marked=(channel & 128u)!=0;
            g.operatorSlot = static_cast<Byte>(channel & 7u);
            g.relays = static_cast<Byte>((channel >> 3) & 3u);
            hasCalls = (channel & 32u) != 0;
        }
        if (g.operatorSlot > MaxPlayers || g.relays > 3) { ok = false; return; }
        if ((timed && marked) || ((timed || marked) && !g.raid)) { ok=false; return; }
        if (!reading) raw(U32(g.operatorSlot) | (U32(g.relays) << 3) | (U32(hasCalls) << 5)
                         | (U32(timed)<<6) | (U32(marked)<<7), 1);
        if(timed)range(g.raidTicks,1,raidDuration);else g.raidTicks=0;
        if(marked) {
            id(g.raidTarget);
            if(!g.raidTarget)ok=false;
        } else g.raidTarget=0;
        if ((g.hold == 0) != (g.operatorSlot == 0)) ok = false;
        range(g.choiceTicks, 0, 1800);
        range(g.rallyTicks, 0, rallyDuration);
        range(g.traceTicks, 0, maxTraceTicks);
        g.calls = hasCalls ? static_cast<Byte>(raw(g.calls, 1)) : 0;
        if (hasCalls && !g.calls) ok = false;
    }
    void overdrive(State& s, Byte roster) {
        auto& street = s.street;
        if (!reading && (s.bots > AllSlots || s.tyrant > Tyrant::Mimic ||
                         s.grudge > 3 || s.vaultRoad > 4 || s.trophies > 63 ||
                         street.kind > StreetKind::Hunter || street.phase > StreetPhase::Lost)) {
            ok = false; return;
        }
        const auto seats = raw(U32(s.bots) | (U32(s.tyrant) << 4) | (U32(s.siege) << 7), 1);
        s.bots = static_cast<Byte>(seats & AllSlots);
        s.tyrant = static_cast<Tyrant>((seats >> 4) & 7u);
        s.siege = (seats & 128u) != 0;
        if (s.tyrant > Tyrant::Mimic || (s.bots & roster)) { ok = false; return; }
        if (s.siege && (s.depth < 5 || s.depth % 4 != 1 || s.bossForm != BossForm::Guardian ||
                        s.tyrant != expeditionTyrant(s.runSeed, s.depth, true))) { ok = false; return; }
        for (int i = 0; i < MaxPlayers; ++i)
            if ((s.bots & (1 << i)) && !s.players[i].active) { ok = false; return; }

        // The two high bits introduce optional combat and run state.
        // Trophies alone fit in one byte, even with a single hunter escape.
        auto& order = s.focusOrder;
        U32 progress = U32(s.trophies) | (U32(s.grudge) << 6) | (U32(s.vaultRoad) << 8);
        int scene = int(street.kind) | (int(street.phase) << 3) |
                    (order.target || order.owner || order.ticks ? 64 : 0) | (progress ? 128 : 0);
        range(scene, 0, 255);
        street.kind = static_cast<StreetKind>(scene & 7);
        street.phase = static_cast<StreetPhase>((scene >> 3) & 7);
        if (street.kind > StreetKind::Hunter || street.phase > StreetPhase::Lost) { ok = false; return; }
        if (scene & 128) {
            id(progress);
            if (!progress || (progress >> 8) > 4) { ok = false; return; }
            s.trophies = static_cast<Byte>(progress & 63u);
            s.grudge = static_cast<Byte>((progress >> 6) & 3u);
            s.vaultRoad = static_cast<Byte>(progress >> 8);
        }
        if (scene & 64) {
            id(order.target);
            range(order.owner, 1, MaxPlayers);
            range(order.ticks, 1, focusTicks);
            if (!ok || !order.target || !combatActive(s) ||
                !(roster & (1 << (order.owner - 1))) || !s.players[order.owner - 1].active) {
                ok = false; return;
            }
        }
        if (street.kind == StreetKind::None) {
            if (street.phase != StreetPhase::Quiet || street.ticks || street.goal || street.progress ||
                street.target || street.pos != Vec2{} || street.to != Vec2{}) ok = false;
            return;
        }
        if (street.phase == StreetPhase::Quiet) { ok = false; return; }
        range(street.ticks, 1, 65535);
        range(street.goal, 1, 65535);
        range(street.progress, 0, 65535);
        if (street.progress > street.goal ||
            (street.phase == StreetPhase::Won && street.progress != street.goal)) ok = false;
        id(street.target);
        const bool marked = street.kind == StreetKind::Convoy || street.kind == StreetKind::Invasion ||
                            street.kind == StreetKind::Hunter;
        // Killing the convoy leaves ground cargo. Its collection window,
        // delivery and timeout have no live actor. Results can also outlive
        // the marked body, so only the pursuit itself needs an identity.
        const bool pursuing = street.phase == StreetPhase::Warning ||
                              (street.phase == StreetPhase::Active && street.kind != StreetKind::Convoy);
        if (street.target ? !marked : marked && pursuing) ok = false;
        position(street.pos); position(street.to);
    }
    void runProgress(State& s) {
        id(s.runTicks);
        range(s.arsenal,0,255);
        // A boss call ends road travel. Until it completes the skip count
        // is zero, so both live timers fit in the same two progress bytes.
        if(s.phase==RunPhase::Travel) {
            constexpr int combinations=(patrolGrace+1)*summonDuration;
            static_assert(combinations>256 && combinations<=65536);
            if(!reading && (s.skipped || s.summonTicks>=summonDuration ||
                            s.patrolTicks<0 || s.patrolTicks>patrolGrace)){ok=false;return;}
            int timers=reading?0:s.patrolTicks*summonDuration+s.summonTicks;
            range(timers,0,combinations-1);
            if(reading) {
                s.patrolTicks=timers/summonDuration;
                s.summonTicks=std::uint16_t(timers%summonDuration);
                s.skipped=0;
            }
        } else {
            range(s.summonTicks,0,summonDuration-1);
            range(s.skipped,0,RoomCount-1);
            if(reading)s.patrolTicks=patrolGrace;
        }
        if(s.skipped && (s.room!=RoomCount-1 || s.grid.raid))ok=false;
        // Skip empty bags. A bit per owned item avoids transmitting
        // 24 zero counts per seat, including in the opening snapshot.
        static_assert(itemCount==24);
        for(auto& p:s.players) {
            if(!p.active)continue;
            auto& bag=p.items;
            if(!reading && bag.focus>LootFocus::Brawl){ok=false;return;}
            const auto code=raw(unsigned(bag.last)|(unsigned(bag.spent)<<5)|(unsigned(bag.focus)<<6),1);
            const auto last=code&31u;
            bag.focus=LootFocus(code>>6);
            if(last>itemCount || (!reading && unsigned(bag.last)>itemCount)){ok=false;return;}
            bag.last=ItemId(last);
            bag.spent=(code&32u)!=0;
            if(last==itemCount) {
                if(bag.spent || bag.received || inventoryCount(bag))ok=false;
                continue;
            }
            id(bag.received);
            if(bag.received>s.runTicks){ok=false;return;}
            U32 mask=0;
            if(!reading)for(int i=0;i<itemCount;++i)if(bag.copies[i])mask|=1u<<i;
            mask=raw(mask,3);
            for(int i=0;i<itemCount;++i)if(mask&(1u<<i)) {
                U32 n=bag.copies[i];id(n);
                if(!n || n>65535u){ok=false;return;}
                bag.copies[i]=std::uint16_t(n);
            }
            if(!bag.copies[last] || (bag.spent && !itemStacks(p,ItemId::Husk)))ok=false;
        }
    }
    void state(State& s, const EnemyFrame* base, Byte roster) {
        word(s.seed); word(s.runSeed); id(s.depth); word(s.tick); kind(s.phase, RunPhase::Defeat);
        if (!s.depth) ok = false;
        kind(s.difficulty, lastDifficulty); kind(s.bossForm, BossForm(bossFormCount-1));
        range(s.waveTotal, 0, 255); range(s.reinforcements, 0, 65535);
        kind(s.call.phase, CallPhase::Answered);
        if (s.call.phase != CallPhase::Quiet) {
            id(s.call.target); range(s.call.ticks, 1, BanditCall::duration);
            range(s.call.strength, 1, 36 * waveMultiplier(s.difficulty));
            if (!s.call.target) ok = false;
        } else s.call = {};
        range(s.room, 0, RoomCount - 1); range(s.wave, 0, 255);
        district(s.grid);
        if (s.grid.relays && (!blackoutContract(s) || (s.phase != RunPhase::Combat &&
            s.phase != RunPhase::Victory && s.phase != RunPhase::Defeat))) ok = false;
        if (!s.room && (s.grid.raid || s.grid.hold)) ok = false; // No site before room zero.
        range(s.remaining, 0, 65535); counter(s.kills); position(s.objective);
        for (auto& p : s.players) player(p);
        overdrive(s, roster);
        if ((s.grid.raidTicks && raidKind(s,s.room-1)!=RaidKind::Survival) ||
            (s.grid.raidTarget && raidKind(s,s.room-1)!=RaidKind::Bounty)) ok=false;
        if (s.grid.calls) {
            if (!siteOpen(s)) ok = false;
            for (int i = 0; i < MaxPlayers; ++i) {
                const auto call = roadCall(s.grid, i);
                if (call > RoadCall::Direct || (call != RoadCall::Quiet &&
                    (!s.players[i].active || (s.bots & (1 << i))))) ok = false;
            }
        }
        // Only the complete player list distinguishes solo from crew progress.
        if (ok && s.grid.hold && (s.grid.hold > terminalHoldTicks(s) ||
                                  !s.players[s.grid.operatorSlot - 1].active ||
                                  (s.bots & (1 << (s.grid.operatorSlot - 1))))) ok = false;
        range(s.enemyCount, 0, MaxEnemies);
        const int ticks = base ? static_cast<int>(std::min(s.tick - base->tick, 60u)) : 0;
        for (int i = 0; i < s.enemyCount; ++i) {
            if (base) enemyDelta(s.enemies[i], i, *base, ticks);
            else enemy(s.enemies[i]);
        }
        // Validate after applying every delta, including row removal or reuse.
        if (ok && s.focusOrder.target && std::none_of(s.enemies.begin(), s.enemies.begin() + s.enemyCount,
            [&](const Enemy& e) { return e.id == s.focusOrder.target && e.hp > 0 && e.action != EnemyAction::Dead; }))
            ok = false;
        range(s.hazardCount, 0, MaxHazards);
        bool relaySeen = false;
        for (int i = 0; i < s.hazardCount; ++i) {
            auto& h = s.hazards[i];
            hazard(h);
            if (!h.relayShot) continue;
            if (relaySeen || !isRelayBeam(h) || !beamCircuit(s) || !blackoutContract(s)) ok = false;
            relaySeen = true;
        }
        range(s.pickupCount, 0, MaxPickups);
        for (int i = 0; i < s.pickupCount; ++i) {
            auto& p = s.pickups[i];
            id(p.id); kind(p.kind, PickupKind::Cache); position(p.pos);
        }
        range(s.eventCount, 0, MaxEvents);
        for (int i = 0; i < s.eventCount; ++i) event(s.events[i], s);
        if(ok)runProgress(s);
    }
    void command(Input& input, bool& pulse) {
        fixed(input.move.x, 16384.0f); fixed(input.move.z, 16384.0f);
        angle(input.aim);
        int flags = int(input.attack) | (int(input.cast) << 1) | (int(input.dash) << 2) |
                    (int(input.interact) << 3) | (int(input.cycle) << 4) | (int(pulse) << 5) |
                    (int(input.ultimate) << 6) | (int(input.proceed) << 7);
        range(flags, 0, 255);
        input.attack = (flags & 1) != 0; input.cast = (flags & 2) != 0;
        input.dash = (flags & 4) != 0; input.interact = (flags & 8) != 0;
        input.cycle = (flags & 16) != 0; pulse = (flags & 32) != 0;
        input.ultimate = (flags & 64) != 0; input.proceed = (flags & 128) != 0;
        // Element, route edge and the deal share a byte, leaving room for
        // all six recovery copies even with a five-byte offer serial.
        int selection = (int(input.element) + 1) | (int(input.callRoute) << 2) | (int(input.deal) << 3) | (int(input.summon)<<6);
        range(selection, 0, 127);
        input.element = static_cast<std::int8_t>((selection & 3) - 1);
        input.callRoute = (selection & 4) != 0;
        input.deal = static_cast<Byte>((selection >> 3) & 7);
        input.summon = (selection & 64) != 0;
        // Preserve the original command byte count and low three bits.
        static_assert(redrawChoice==6);
        if(!reading && (input.choice< -1 || input.choice>redrawChoice ||
                       input.lootFocus< -1 || input.lootFocus>int(LootFocus::Brawl))){ok=false;return;}
        int pick=int(input.choice)+1+8*(int(input.lootFocus)+1);
        range(pick,0,39);
        input.choice=std::int8_t((pick&7)-1);
        input.lootFocus=std::int8_t((pick>>3)-1);
        if ((input.callRoute || input.proceed) && !pulse) ok = false;
        if (!validDeal(input)) ok = false;
        if (lengthSq(input.move) > 1.0f) input.move = normalized(input.move);
    }
};

bool sendPacket(ENetPeer* peer, Channel channel, const Wire& data) {
    if (!data.done() || !peer || peer->state != ENET_PEER_STATE_CONNECTED) return false;
    const auto flags = channel == Realtime ? ENET_PACKET_FLAG_UNSEQUENCED : ENET_PACKET_FLAG_RELIABLE;
    auto* packet = enet_packet_create(data.bytes.data(), data.bytes.size(), flags);
    if (!packet) return false;
    if (enet_peer_send(peer, channel, packet) == 0) return true;
    enet_packet_destroy(packet);
    return false;
}

#include "net_frames.inl"

struct CommandQueue {
    Input held{};
    U32 lastMove{}, receivedEdges{}, consumed{};
    Time lastArrival{};
    struct Edge { Input input; Time arrived; U32 sequence; };
    std::deque<Edge> pending;

    bool put(U32 seq, const Input& command, bool pulse, Time now) {
        if (newer(seq, lastMove)) {
            const U32 distance = seq - lastMove;
            receivedEdges = distance >= 32 ? 0u : receivedEdges << distance;
            lastMove = seq;
            lastArrival = now;
            held.move = command.move;
            held.aim = command.aim;
            held.attack = command.attack;
            held.interact = command.interact;
            held.summon = command.summon;
            held.lootFocus = command.lootFocus;
        }
        // Process an edge on whichever channel arrives first. A delayed recovery
        // copy must never replay a dash or execute one long after the player moved on.
        const U32 age = lastMove - seq;
        if (pulse && age <= 18 && !(receivedEdges & (1u << age))) {
            receivedEdges |= 1u << age;
            if (pending.size() == 8) pending.pop_front();
            auto position = std::find_if(pending.begin(), pending.end(),
                [seq](const Edge& other) { return newer(other.sequence, seq); });
            pending.insert(position, {command, now, seq});
            return true;
        }
        return false;
    }

    Input consume(Time now) {
        if (now - lastArrival > 300ms) {
            held = {};
            pending.clear();
        }
        while (!pending.empty() && (now - pending.front().arrived > 300ms ||
                                   lastMove - pending.front().sequence > 18)) pending.pop_front();
        if (pending.empty()) { consumed = lastMove; return held; }
        if (newer(pending.front().sequence, consumed)) consumed = pending.front().sequence;
        auto command = pending.front().input;
        command.summon=held.summon;
        command.lootFocus=held.lootFocus;
        pending.pop_front();
        return command;
    }
};

// A card click is a commitment to one particular offer. Its lifetime is the
// offer, not the much shorter freshness window for combat moves and aim.
bool choosing(const State& s, int seat) {
    return s.phase == RunPhase::Choice && s.players[seat].active && s.players[seat].choosing;
}

bool selectable(std::int8_t choice, bool redrawn) {
    return choice >= 0 && (choice < redrawChoice || (choice == redrawChoice && !redrawn));
}

struct Pick {
    std::int8_t choice{-1};
    Byte deal{};
};

struct Offer {
    U32 serial{};
    int room{}, wave{};
    std::array<Boon, 3> cards{};
    bool redrawn{};
    Pick pending{};
    bool committed{};

    bool update(const State& s, int seat, U32 nextSerial) {
        if (!choosing(s, seat)) {
            if (!serial) return false;
            *this = {};
            return true;
        }
        // A redraw opens a new offer even if the roll reproduces the old hand.
        const auto& p = s.players[seat];
        if (serial && s.room == room && s.wave == wave && p.choices == cards && p.redrawn == redrawn) return false;
        *this = {nextSerial, s.room, s.wave, p.choices, p.redrawn};
        return true;
    }
    void select(U32 offered, Pick pick) {
        if (!serial || offered != serial || committed || !selectable(pick.choice, redrawn)) return;
        pending = pick;
        committed = true;
    }
};

struct Connection {
    ENetPeer* peer{};
    int slot{-1};
    Time opened{}, budgetSince{};
    int budget{};
    CommandQueue commands{};
    Offer offer{};
    U32 seen{};
};

} // namespace

struct Net::Impl {
    enum class Mode { Offline, Host, Resolving, Connecting, Guest };
    Mode mode{Mode::Offline};
    ENetHost* endpoint{};
    ENetPeer* server{};
    std::unique_ptr<void, decltype(&enet_range_coder_destroy)> coder{nullptr, enet_range_coder_destroy};
    std::array<Connection, TransportSlots> peers{};
    std::uint16_t port{};
    int slot{-1};
    bool dedicated{};
    int startParty{1};
    Byte mask{}, vacated{}, droppedSeats{}, resumed{}, botSeats{};
    std::string key, status{"Offline"};
    Stats stats{};
    Time started{};
    std::shared_ptr<Resolution> resolver;

    // A claim never blocks an unrelated new guest. An empty token opts out.
    struct Claim {
        GuestToken token{};
        Time expires{};
        Diver diver{};
        bool alternate{};
        Byte tune{};
        bool dropped{}, crossed{};
        U32 leftTick{};
        MissedClears missed{};
    };
    std::array<Claim, MaxPlayers> claims{};
    // Retain the last accepted invitation through failed attempts at other
    // addresses. Only transport loss enables one-click recovery.
    struct Ticket {
        ENetAddress address{};
        std::string key;
        GuestToken token{};
        Time expires{};
        Diver diver{};
        bool alternate{};
        Byte tune{};
        bool dropped{};
    };
    Ticket ticket{};
    GuestToken joiningToken{};
    Diver requested{Diver::Vesper};
    bool requestAlternate{}, returned{}, resumeOnly{};
    MissedClears missed{};
    Byte requestTune{};

    // The same accepted snapshot serial confirms both enemy rows and effects.
    // Keep a short suffix of unconfirmed cues, bounded by time and MaxEvents.
    U32 epoch{1}, snapshotSeq{}, eventSerial{};
    U32 seed{}, runSeed{}, depth{}, tick{}, lastSentTick{};
    RunPhase phase{};
    StreetPhase streetPhase{};
    U32 streetTarget{};
    FocusOrder focusOrder{};
    Byte operatorSlot{}, relayMask{};
    bool relayWarning{};
    bool published{}, urgent{};
    Time lastSent{};
    struct Cue { Event event; U32 tick; Time created; };
    std::deque<Cue> history;
    int added{};

    // Client state. Multiple arrivals in one frame coalesce but their FX survive.
    FrameHistory frames{};
    SliceQueue slices{};
    State latest{};
    bool unread{};
    U32 commandSeq{}, ack{}, offered{};
    bool offerVisible{};
    Pick pendingPick{};
    Input lastInput{};
    struct Backup { Input input{}; Time sent{}; bool pulse{}; };
    std::array<Backup, EdgeCopies> recent{};

    ~Impl() { shutdown(); }

    bool opening() const { return mode == Mode::Resolving || mode == Mode::Connecting; }
    int firstGuest() const { return dedicated ? 0 : 1; }
    bool validRoster(Byte roster) const {
        return slot >= firstGuest() && slot < MaxPlayers && (roster & (1 << slot)) &&
               (dedicated || (roster & 1));
    }

    void collect() {
        if (!endpoint) return;
        stats.bytesSent += endpoint->totalSentData;
        stats.bytesReceived += endpoint->totalReceivedData;
        endpoint->totalSentData = endpoint->totalReceivedData = 0;
    }

    void record(const State& s, std::size_t raw, std::size_t packet) {
        stats.lastSnapshotBytes = static_cast<U32>(raw);
        stats.lastPacketBytes = static_cast<U32>(packet);
        stats.maxSnapshotBytes = std::max(stats.maxSnapshotBytes, stats.lastSnapshotBytes);
        stats.maxPacketBytes = std::max(stats.maxPacketBytes, stats.lastPacketBytes);
        stats.maxEnemies = std::max(stats.maxEnemies, static_cast<U32>(s.enemyCount));
        stats.maxEvents = std::max(stats.maxEvents, static_cast<U32>(s.eventCount));
        stats.maxHazards = std::max(stats.maxHazards, static_cast<U32>(s.hazardCount));
        if (packet > SinglePacket) ++stats.oversizedSnapshots;
    }

    void shutdown(Reason reason = Closed) {
        if (mode == Mode::Guest) {
            ticket.expires = Clock::now() + 60s;
            ticket.dropped = reason == Lost;
        }
        resolver.reset();
        if (endpoint) {
            for (std::size_t i = 0; i < endpoint->peerCount; ++i)
                enet_peer_disconnect_now(&endpoint->peers[i], reason);
            collect();
            enet_host_destroy(endpoint);
        }
        endpoint = nullptr;
        server = nullptr;
        coder.reset();
        mode = Mode::Offline;
        dedicated = false;
        startParty = 1;
        slot = -1;
        mask = vacated = droppedSeats = resumed = botSeats = 0;
        claims = {};
        joiningToken = {};
        port = 0;
        key.clear();
        unread = false;
    }

    bool fail(const char* message, Reason reason = Closed) {
        shutdown(reason);
        status = message;
        return false;
    }

    bool open(const ENetAddress* bind) {
        if (!runtime()->ready) return fail("Cannot start networking");
        // Bound outbound traffic across all peers. This leaves ample room for a
        // full party during high-density fights and for retransmitted inputs.
        endpoint = enet_host_create(bind, bind ? TransportSlots : 1, ChannelCount, 0, bind ? 512u * 1024u : 32u * 1024u);
        if (!endpoint) return fail(bind ? "Cannot bind UDP port. Try another" : "Cannot open a UDP socket");
        endpoint->maximumPacketSize = PacketLimit;
        endpoint->maximumWaitingData = PacketLimit * 8;
        endpoint->checksum = enet_crc32;
        coder.reset(enet_range_coder_create());
        if (!coder) return fail("Cannot start co-op codec");
        started = Clock::now();
        return true;
    }

    bool connect(ENetAddress address) {
        if (address.host == ENET_HOST_ANY || address.host == ENET_HOST_BROADCAST)
            return fail("Could not resolve an IPv4 address");
        address.port = port;
        // Keep the last accepted ticket through cancelled or failed attempts.
        if (ticket.expires > Clock::now() && ticket.address.host == address.host &&
            ticket.address.port == address.port && ticket.key == key) joiningToken = ticket.token;
        else {
            if (resumeOnly) return fail(describe(SeatExpired));
            try { joiningToken = newToken(); }
            catch (...) { joiningToken = {}; } // Joining remains possible without resume.
        }
        server = enet_host_connect(endpoint, &address, ChannelCount, Protocol);
        if (!server) return fail("Cannot start connection");
        enet_peer_timeout(server, 16, 3000, 8000);
        mode = Mode::Connecting;
        status = "Connecting to host";
        enet_host_flush(endpoint);
        return true;
    }

    bool resolve(const std::string& name) {
        ENetAddress address{};
        if (enet_address_set_host_ip(&address, name.c_str()) == 0) return connect(address);
        mode = Mode::Resolving;
        status = "Resolving host";
        resolver = std::make_shared<Resolution>();
        try {
            // DNS may block for seconds. The worker only owns its result, never
            // a pointer into Net. Leaving the menu safely discards the lookup.
            std::thread([target = resolver, name, sockets = runtime()] {
                if (sockets->ready && enet_address_set_host(&target->address, name.c_str()) != 0)
                    target->address = {};
                target->ready.store(true, std::memory_order_release);
            }).detach();
        } catch (...) { return fail("Cannot start hostname lookup"); }
        return true;
    }

    enum class Departure { Clean, Dropped, Rejected };
    void remove(Connection& c, Departure reason) {
        if (c.slot >= 0) {
            const auto bit = static_cast<Byte>(1 << c.slot);
            // A replacement who left again before the simulation observed the
            // swap cannot reclaim the original occupant's progress.
            auto& claim = claims[c.slot];
            // An arrival that vanished before replacing a companion never
            // owned the companion's build and cannot reserve that seat.
            if (reason == Departure::Rejected || (botSeats & bit) || ((vacated & bit) && !(resumed & bit))) claim = {};
            else {
                claim.expires = Clock::now() + 60s;
                claim.dropped = reason == Departure::Dropped;
                claim.leftTick = tick;
                claim.crossed = false;
            }
            if (claim.dropped && claim.token != GuestToken{}) droppedSeats |= bit;
            else droppedSeats &= static_cast<Byte>(~bit);
            vacated |= bit;
            resumed &= static_cast<Byte>(~bit);
            mask &= static_cast<Byte>(~bit);
            urgent = true;
        }
        c = {};
    }

    void reject(Connection& c, Reason reason) {
        ++stats.rejected;
        if (c.peer) enet_peer_disconnect(c.peer, reason);
        remove(c, Departure::Rejected);
    }

    void transportLost(Connection& c) {
        // An outbound queue failure says nothing about the guest's eligibility.
        if (c.peer) enet_peer_disconnect(c.peer, Lost);
        remove(c, Departure::Dropped);
    }

    void welcome(Connection& c, Wire& data) {
        if (data.raw(0, 4) != GameplayBuild || !data.ok) return reject(c, Incompatible);
        GuestToken token{};
        for (auto& word : token) data.word(word);
        Diver selection{};
        bool alternate{};
        Byte tune{};
        data.kind(selection, Diver(diverCount-1));
        bool requireSeat{};
        data.loadout(alternate, tune, requireSeat);
        if (!data.ok) return reject(c, Invalid);
        const auto& bytes = data.source;
        const std::size_t length = bytes.size() - data.offset;
        if (length != key.size() || !std::equal(key.begin(), key.end(), bytes.data() + data.offset)) {
            reject(c, BadKey);
            return;
        }
        const auto now = Clock::now();
        int chosen = -1;
        bool returning = false;
        for (int i = firstGuest(); i < MaxPlayers; ++i) {
            auto& claim = claims[i];
            if (mask & (1 << i)) {
                if (token != GuestToken{} && token == claim.token) return reject(c, StillConnected);
                continue;
            }
            if (now >= claim.expires) claim = {};
            if (token != GuestToken{} && token == claim.token) {
                chosen = i;
                returning = true;
                break;
            }
            // Preserve human return claims first. Among equally available
            // seats, spare a companion's accumulated kit if a seat is empty.
            if (chosen < 0 || claim.expires < claims[chosen].expires ||
                (claim.expires == claims[chosen].expires && (botSeats & (1 << chosen)) &&
                 !(botSeats & (1 << i)))) chosen = i;
        }
        if (requireSeat && !returning) return reject(c, SeatExpired);
        if (chosen < 0) return reject(c, Full);
        // Until the welcome can be queued, leave the previous occupant's
        // claim and its original expiry untouched, even on a replacement join.
        auto roster = static_cast<Byte>(mask | (1 << chosen));
        Wire reply(Message::Welcome);
        reply.raw(GameplayBuild, 4);
        reply.flag(dedicated);
        if (dedicated) reply.range(startParty, 1, MaxPlayers);
        reply.range(chosen, firstGuest(), MaxPlayers - 1);
        reply.range(roster, 1, AllSlots);
        auto unpaid = returning ? claims[chosen].missed : MissedClears{};
        reply.admission(returning, unpaid);
        reply.word(epoch);
        reply.word(eventSerial); // Join from now, without replaying old kills.
        if (!sendPacket(c.peer, Control, reply)) return transportLost(c);
        c.slot = chosen;
        // A new invitation can pick any kit, including a duplicate. A returning
        // token owns the same kit even if the visitor changed the menu selection.
        if (returning) {
            selection = claims[chosen].diver;
            alternate = claims[chosen].alternate;
            tune = claims[chosen].tune;
        }
        claims[chosen] = {token, {}, selection, alternate, tune};
        claims[chosen].missed = unpaid; // Survives a second outage before first delivery.
        if (returning) resumed |= static_cast<Byte>(1 << chosen);
        mask = roster;
        enet_peer_timeout(c.peer, 16, 10000, 30000);
        urgent = true;
    }

    void guestData(Connection& c, Byte channel, Message message, Wire& data, Time now) {
        if (!c.peer) return;
        if (data.source.size() > 96) return reject(c, Invalid);
        if (c.slot < 0) {
            if (message != Message::Hello || channel != Control) return reject(c, Invalid);
            welcome(c, data);
            return;
        }
        if (message != Message::Command || (channel != Realtime && channel != Impulse)) return reject(c, Invalid);
        if (now - c.budgetSince >= 1s) {
            c.budget = 0;
            c.budgetSince = now;
        }
        // Short catch-up bursts are harmless. Bound work before considering a kick.
        if (++c.budget > 300) {
            ++stats.throttled;
            if (c.budget > 1200) reject(c, Overloaded);
            return;
        }
        Input command{};
        U32 run{}, seq{}, seenTick{}, seen{};
        bool pulse{};
        data.word(run); data.word(seq); data.word(seenTick); data.word(seen);
        data.command(command, pulse);
        U32 offer{};
        if (command.choice >= 0) data.id(offer);
        std::array<Input, EdgeCopies> copies{};
        std::array<bool, EdgeCopies> present{};
        while (channel == Realtime && data.ok && data.offset < data.source.size()) {
            const U32 age = data.raw(0, 1);
            if (age == 0 || age > EdgeCopies || present[age - 1]) return reject(c, Invalid);
            data.command(copies[age - 1], present[age - 1]);
            if (!present[age - 1] || copies[age - 1].choice >= 0) return reject(c, Invalid);
        }
        if (!data.done() || (command.choice >= 0 && !offer) || (channel == Impulse && !pulse && !offer))
            return reject(c, Invalid);
        if (run != epoch || (published && newer(seenTick, tick))) return;
        // Selection is idempotent, scoped to the epoch and offer. Never leave
        // a click inside the queue of aim-sensitive combat impulses.
        if (offer) {
            c.offer.select(offer, {command.choice, command.deal});
            command.choice = -1;
            command.deal = 0;
        }
        // Never apply a late reliable retransmission using a stale aim direction.
        if (channel == Impulse && published && tick - seenTick > 36) return;
        if (newer(seq, c.commands.lastMove)) {
            ++stats.commandsReceived;
            if (frames.find(epoch, seen) && newer(seen, c.seen)) c.seen = seen;
        }
        c.commands.put(seq, command, pulse, now);
        if (published && tick - seenTick > 36) return;
        for (U32 i = 0; i < EdgeCopies; ++i)
            if (present[i] && c.commands.put(seq - i - 1, copies[i], true, now)) ++stats.recoveredEdges;
    }

    void snapshot(Wire& data, bool packed, bool reliable, U32 outerSerial = 0) {
        const auto packetSize = data.source.size();
        if (packed && !data.unpackSnapshot(coder.get())) { fail(describe(Invalid)); return; }
        U32 run{}, serial{}, end{}, baseline{};
        Byte roster{};
        data.word(run); data.word(serial); data.word(end); data.id(baseline);
        if (!data.ok || !serial || (outerSerial && serial != outerSerial) || (reliable && baseline)) {
            fail(describe(Invalid)); return;
        }
        data.range(roster, 1, AllSlots);
        // A reliable result can arrive after the first packet for the next
        // district. Never rewind gameplay or credit a completed district twice.
        if (!newer(serial, snapshotSeq) || (run != epoch && !newer(run, epoch))) return;
        std::array<U32, MaxPlayers> consumed{};
        for (int i = firstGuest(); i < MaxPlayers; ++i) if (roster & (1 << i)) data.id(consumed[i]);
        const auto* base = frames.find(run, baseline);
        if (baseline && !base) return; // No partial state. The next stale ACK produces a keyframe.
        State s{};
        data.state(s, base, roster);
        U32 mine{};
        for (int i = firstGuest(); i < MaxPlayers; ++i) {
            if (!(roster & (1 << i)) || !choosing(s, i)) continue;
            U32 offer{};
            data.id(offer);
            if (!offer || newer(offer, serial)) data.ok = false;
            if (i == slot) mine = offer;
        }
        if (!data.done() || !validRoster(roster) || !run ||
            (reliable && s.phase != RunPhase::Victory && s.phase != RunPhase::Defeat)) {
            fail(describe(Invalid));
            return;
        }
        frames.save(run, serial, s, end);
        if (base) ++stats.deltaSnapshots;
        record(s, packed ? data.source.size() + HeaderBytes : packetSize, packetSize);
        if (run != epoch || offered != mine) {
            pendingPick = {};
            offerVisible = false; // Clicks before receive() still belong to the previous hand.
        }
        offered = mine;
        if (run != epoch) {
            epoch = run;
            // A crossing can beat the first restored result to this guest.
            missed = {false, missed.current};
            returned = false;
            eventSerial = 0;
            commandSeq = 0;
            unread = false;
            lastInput = {};
            recent = {};
        }
        ack = consumed[slot];
        if (newer(end - s.eventCount, eventSerial))
            stats.droppedEvents += end - s.eventCount - eventSerial;
        int skip = 0;
        while (skip < s.eventCount && !newer(end - s.eventCount + skip + 1, eventSerial)) ++skip;
        if (newer(end, eventSerial)) eventSerial = end;
        const int incoming = s.eventCount - skip;
        const int saved = unread ? latest.eventCount : 0;
        const int keep = std::min(saved, MaxEvents - incoming);
        stats.droppedEvents += saved - keep;
        // Copy out the overlap first. No bytes beyond active prefixes are used.
        const auto events = s.events;
        if (keep) std::copy_n(latest.events.begin() + saved - keep, keep, s.events.begin());
        std::copy_n(events.begin() + skip, incoming, s.events.begin() + keep);
        s.eventCount = keep + incoming;
        latest = s;
        unread = true;
        mask = roster;
        snapshotSeq = serial;
        ++stats.snapshotsReceived;
    }

    void serverData(Byte channel, Message message, Wire& data) {
        if (mode == Mode::Connecting && channel == Control && message == Message::Welcome) {
            if (data.raw(0, 4) != GameplayBuild || !data.ok) { fail(describe(Incompatible)); return; }
            data.flag(dedicated);
            if (dedicated) data.range(startParty, 1, MaxPlayers);
            data.range(slot, firstGuest(), MaxPlayers - 1);
            data.range(mask, 1, AllSlots);
            data.admission(returned, missed);
            data.word(epoch); data.word(eventSerial);
            if (!data.done() || !validRoster(mask) || !epoch) { fail(describe(Invalid)); return; }
            mode = Mode::Guest;
            enet_peer_timeout(server, 16, 10000, 30000);
            ticket = {server->address, key, joiningToken, Time::max(), requested, requestAlternate, requestTune};
            status = "Connected";
            return;
        }
        if (channel == Realtime && message == Message::Slice) {
            if (mode != Mode::Guest) return;
            U32 serial{};
            bool repaired = false;
            const auto frame = slices.accept(data, snapshotSeq, serial, repaired);
            if (!data.ok) { fail(describe(Invalid)); return; }
            if (frame.empty()) return;
            Wire assembled(frame);
            const auto version = assembled.raw(0, 4);
            const auto type = static_cast<Message>(assembled.raw(0, 1));
            if (version != Protocol || (type != Message::Snapshot && type != Message::PackedSnapshot)) {
                fail(describe(Invalid)); return;
            }
            snapshot(assembled, type == Message::PackedSnapshot, false, serial);
            if (snapshotSeq == serial) {
                ++stats.protectedSnapshots;
                if (repaired) ++stats.repairedSnapshots;
            }
            return;
        }
        if ((channel == Realtime || channel == Control) &&
            (message == Message::Snapshot || message == Message::PackedSnapshot)) {
            // Snapshot traffic has its own channel and may beat the welcome.
            if (mode == Mode::Guest) snapshot(data, message == Message::PackedSnapshot, channel == Control);
            return;
        }
        fail(describe(Invalid));
    }

    void handle(const ENetEvent& event, Time now) {
        auto& c = peers[static_cast<std::size_t>(event.peer - endpoint->peers)];
        switch (event.type) {
        case ENET_EVENT_TYPE_CONNECT:
            enet_peer_timeout(event.peer, 16, 3000, 8000);
            enet_peer_ping_interval(event.peer, 500);
            // Handshake RTT often samples below 1 ms, then a frame-paced game
            // pumps the socket every 16 ms. ENet's default RTT deceleration can
            // mistake this transition for congestion and suppress whole frames.
            // Keep bandwidth-based throttling and our fixed per-tick limits.
            enet_peer_throttle_configure(event.peer, 1000, 2, 0);
            if (mode == Mode::Host) {
                c = {};
                c.peer = event.peer;
                c.opened = c.budgetSince = now;
                if (event.data != Protocol || event.peer->channelCount != ChannelCount) reject(c, Incompatible);
            } else {
                Wire hello(Message::Hello);
                hello.raw(GameplayBuild, 4);
                for (auto& word : joiningToken) hello.word(word);
                hello.kind(requested, Diver(diverCount-1));
                hello.loadout(requestAlternate, requestTune, resumeOnly);
                hello.bytes.insert(hello.bytes.end(), key.begin(), key.end());
                if (!sendPacket(server, Control, hello)) fail("Could not send invite");
                else status = "Checking invite";
            }
            break;
        case ENET_EVENT_TYPE_DISCONNECT:
            // ENet reports timeouts as zero. Net::close uses Closed.
            if (mode == Mode::Host) remove(c, event.data == Lost ? Departure::Dropped : Departure::Clean);
            else if (event.data == Lost) fail(describe(opening() ? TimedOut : Lost), Lost);
            else {
                if (opening() && resumeOnly && event.data != StillConnected && event.data != TimedOut)
                    ticket.dropped = false;
                fail(describe(event.data));
            }
            break;
        case ENET_EVENT_TYPE_RECEIVE: {
            Wire data(*event.packet);
            const auto version = data.raw(0, 4);
            const auto message = static_cast<Message>(data.raw(0, 1));
            if (!data.ok || version != Protocol) {
                if (mode == Mode::Host) reject(c, Incompatible);
                else fail(describe(Incompatible));
            } else if (mode == Mode::Host) guestData(c, event.channelID, message, data, now);
            else serverData(event.channelID, message, data);
            enet_packet_destroy(event.packet);
            break;
        }
        default: break;
        }
    }

    void poll() {
        if (!endpoint) return;
        const auto now = Clock::now();
        if (opening() && now - started > 9s) { fail(describe(TimedOut)); return; }
        if (mode == Mode::Resolving) {
            if (!resolver->ready.load(std::memory_order_acquire)) return;
            const auto address = resolver->address;
            resolver.reset();
            if (!connect(address)) return;
        }
        ENetEvent event{};
        for (int i = 0; i < 256 && endpoint; ++i) {
            const int result = enet_host_service(endpoint, &event, 0);
            if (result < 0) { fail(opening() ? describe(TimedOut) : "UDP socket error", Lost); return; }
            if (!result) break;
            handle(event, now);
        }
        if (mode == Mode::Host)
            for (auto& c : peers)
                if (c.peer && c.slot < 0 && now - c.opened > 5s) reject(c, TimedOut);
        if (endpoint) enet_host_flush(endpoint);
        collect();
    }

    void encodeFailure() {
        ++stats.rejected;
        ++stats.encodeFailures;
        fail(describe(BadState), BadState);
    }

    void publish(const State& s) {
        if (mode != Mode::Host) return;
        // Welcome can precede the simulation's handoff. Wait for its first
        // fresh frame before assigning any bot offer or snapshot to a guest.
        if (s.bots & botSeats & mask) { urgent = true; return; }
        // Ignore any blind button presses issued before the first human frame.
        if (botSeats & mask)
            for (auto& c : peers) if (c.slot >= 0 && (botSeats & (1 << c.slot))) c.commands = {};
        urgent |= botSeats != s.bots;
        botSeats = s.bots;
        const auto now = Clock::now();
        const bool reset = published && (s.seed != seed || s.runSeed != runSeed ||
                                         s.depth != depth || s.tick < tick);
        const bool changed = !published || reset || tick != s.tick || phase != s.phase;
        // Carry a transport loss through exactly one genuine crossing. A
        // restart, a skipped district or a clean departure ends the claim.
        const bool crossing = reset && phase == RunPhase::Victory && s.phase == RunPhase::Combat &&
                              !s.tick && !s.room && s.runSeed == runSeed && s.depth && s.depth-1 == depth &&
                              s.seed == districtSeed(runSeed, s.depth);
        for (int i = firstGuest(); i < MaxPlayers; ++i) {
            auto& claim = claims[i];
            if (s.bots & (1 << i)) { claim = {}; continue; }
            if (reset) claim.missed = {false, crossing && claim.missed.current};
            if ((mask & (1 << i)) || claim.expires == Time{}) continue;
            if (phase != RunPhase::Victory && s.phase == RunPhase::Victory) claim.missed.current = true;
            const U32 age = (reset ? tick : s.tick) - claim.leftTick;
            if (now >= claim.expires || age >= guestReservationTicks ||
                (reset && (!crossing || !claim.dropped || claim.crossed))) claim = {};
            else if (reset) {
                claim.crossed = true;
                claim.leftTick = 0u - age; // Rebase the tick count, never the wall deadline.
            }
        }
        if (reset) {
            if (++epoch == 0) ++epoch; // zero denotes an offline endpoint
            resumed = 0;
            eventSerial = 0;
            history.clear();
            added = 0;
            for (auto& c : peers) { c.commands = {}; c.seen = 0; c.offer = {}; }
        }
        // Send only the first result on the reliable control channel. A paused
        // results screen keeps its cheap 250 ms real-time heartbeat thereafter.
        const bool terminal = s.phase == RunPhase::Victory || s.phase == RunPhase::Defeat;
        const bool reliableResult = terminal && (!published || reset || s.phase != phase);
        // Publish the dropped crate, retargeted gunner and resolution on
        // the tick they occur, independently of the regular movement rate.
        urgent |= !published || reset || s.phase != phase || s.street.phase != streetPhase ||
                  s.street.target != streetTarget || focusOrder.target != s.focusOrder.target ||
                  focusOrder.owner != s.focusOrder.owner || s.focusOrder.ticks > focusOrder.ticks;
        streetPhase = s.street.phase;
        streetTarget = s.street.target;
        focusOrder = s.focusOrder;
        seed = s.seed;
        runSeed = s.runSeed;
        depth = s.depth;
        tick = s.tick;
        phase = s.phase;
        operatorSlot = s.grid.operatorSlot;
        published = true;
        if (mask == (dedicated ? 0 : 1)) {
            history.clear();
            added = 0;
            return;
        }
        if (s.eventCount < 0 || s.eventCount > MaxEvents) return encodeFailure();
        if (changed) {
            for (int i = 0; i < s.eventCount; ++i) {
                if (history.size() == MaxEvents) {
                    history.pop_front();
                    if (added == MaxEvents) { --added; ++stats.droppedEvents; }
                }
                history.push_back({s.events[i], tick, now});
                ++eventSerial;
                ++added;
            }
        }
        // The serial of the opening snapshot identifies the offer for its
        // entire lifetime, even after many newer command ACKs. Send changes
        // immediately so guests can stop retrying as soon as a click lands.
        const U32 nextSerial = snapshotSeq == std::numeric_limits<U32>::max() ? 1u : snapshotSeq + 1;
        std::array<U32, MaxPlayers> offers{};
        for (auto& c : peers) if (c.slot >= 0) {
            urgent |= c.offer.update(s, c.slot, nextSerial);
            offers[c.slot] = c.offer.serial;
        }
        // A one-second counter should never wait behind the three-tick
        // movement cadence. Prioritize both edges, including a missed shot.
        bool warning = false;
        if (beamCircuit(s) && blackoutLive(s)) {
            if (s.hazardCount < 0 || s.hazardCount > MaxHazards) return encodeFailure();
            warning = std::any_of(s.hazards.begin(), s.hazards.begin() + s.hazardCount, isRelayBeam);
        }
        urgent |= relayWarning != warning || relayMask != s.grid.relays;
        relayWarning = warning;
        relayMask = s.grid.relays;
        // A heartbeat only refreshes a paused world. A slow simulation frame
        // must not move the boundary of a three-tick combat snapshot.
        if (!urgent && tick - lastSentTick < 3 && (changed || now - lastSent < 250ms)) return;
        snapshotSeq = nextSerial; // Zero requests a keyframe.
        // Always keep cues waiting for their first send.
        while (static_cast<int>(history.size()) > added &&
               (tick - history.front().tick >= CueTicks || now - history.front().created >= CueLifetime))
            history.pop_front();
        std::array<U32, MaxPlayers> consumed{};
        for (const auto& c : peers) if (c.slot >= 0) consumed[c.slot] = c.commands.consumed;
        // Keep all encodings of this serial consistent if a send loses a peer.
        Byte roster = mask;
        struct Encoded {
            Wire data{Message::Snapshot};
            std::size_t rawSize{};
        };
        auto encode = [&](const EnemyFrame* base, int count) {
            State copy = s;
            copy.eventCount = count;
            std::transform(history.end() - count, history.end(), copy.events.begin(),
                           [](const Cue& cue) { return cue.event; });
            Encoded out;
            auto& data = out.data;
            data.word(epoch); data.word(snapshotSeq); data.word(eventSerial);
            U32 serial = base ? base->serial : 0;
            data.id(serial);
            data.range(roster, 1, AllSlots);
            for (int i = firstGuest(); i < MaxPlayers; ++i) if (roster & (1 << i)) data.id(consumed[i]);
            data.state(copy, base, roster);
            for (auto& offer : offers) if (offer) data.id(offer);
            out.rawSize = data.bytes.size();
            if (data.done()) data.packSnapshot(coder.get());
            return out;
        };

        // Equal ACKs share one encoding. A lagging or newly joined guest never
        // forces the others to reset their baselines or wait for retransmission.
        std::array<const EnemyFrame*, MaxPlayers> confirmed{};
        std::array<Encoded, MaxPlayers> cache{};
        std::size_t used = 0;
        const U32 sentBefore = endpoint->totalSentData;
        urgent = false;
        for (auto& c : peers) {
            // ENet may have queued a disconnect beyond this poll's event
            // budget. Let its dispatch release the seat and start the timer.
            if (c.slot < 0 || c.peer->state != ENET_PEER_STATE_CONNECTED) continue;
            const auto* seen = snapshotSeq - c.seen <= FrameHistory::MaxAge ? frames.find(epoch, c.seen) : nullptr;
            const auto* base = !reliableResult && s.enemyCount ? seen : nullptr;
            std::size_t k = 0;
            while (k < used && confirmed[k] != seen) ++k;
            if (k == used) {
                const auto available = static_cast<U32>(history.size());
                const auto pending = seen ? std::min(available, eventSerial - seen->eventEnd) : available;
                int count = std::max(added, static_cast<int>(pending));
                auto out = encode(base, count);
                if (!out.data.done()) return encodeFailure();
                // Allow one extra data slice for unconfirmed effects. A burst of
                // hits near the MTU can otherwise evict the entire lost interval.
                // The live sender adds its usual repair slice on split frames.
                if (out.data.bytes.size() > SinglePacket && count > added) {
                    auto lean = encode(base, added);
                    if (!lean.data.done()) return encodeFailure();
                    const auto fresh = lean.data.bytes.size();
                    const auto freshSlices = fresh <= SinglePacket ? 1u : sliceCount(fresh);
                    const auto budget = (freshSlices + 1) * SlicePayload;
                    if (out.data.bytes.size() > budget) {
                        ++stats.trimmedReplays;
                        // Bound the extra packing work for each distinct ACK. Compression
                        // depends on which cues repeat, so measure actual bytes and refine
                        // between a fitting suffix and the shortest one that was too big.
                        int low = 0, high = count - added;
                        auto upper = out.data.bytes.size();
                        out = std::move(lean);
                        for (int attempt = 0; attempt < 3 && high - low > 1; ++attempt) {
                            const auto lower = out.data.bytes.size();
                            const auto room = budget - lower;
                            // Stop near the limit. One extra packet is never worth it.
                            if (low && room < 96) break;
                            const auto span = static_cast<std::size_t>(high - low);
                            int keep = low + std::max(1, static_cast<int>((room * span * 7) /
                                                                           ((upper - lower) * 8)));
                            // A cheap, repetitive prefix can hide a run of expensive new hits.
                            // A full event with both endpoints and a five-byte ID takes 21 raw
                            // bytes. Use that as a cautious probe after an overshoot.
                            if (!low && attempt == 1) keep = std::min(keep, static_cast<int>(room / 21));
                            if (!low && attempt == 2) keep = std::min(keep, high / 2);
                            auto subset = encode(base, added + keep);
                            if (!subset.data.done()) return encodeFailure();
                            if (subset.data.bytes.size() <= budget) {
                                low = keep;
                                out = std::move(subset);
                            } else {
                                high = keep;
                                upper = subset.data.bytes.size();
                            }
                        }
                        count = added + low;
                    }
                }
                confirmed[used] = seen;
                cache[used++] = std::move(out);
                record(s, cache[k].rawSize, cache[k].data.bytes.size());
                stats.maxEvents = std::max(stats.maxEvents, static_cast<U32>(count));
            }
            const auto& packet = cache[k].data;
            const bool sent = reliableResult ? sendPacket(c.peer, Control, packet) :
                                              sendLive(c.peer, packet, snapshotSeq, stats);
            if (sent) {
                ++stats.snapshotsSent;
                if (base) ++stats.deltaSnapshots;
            } else transportLost(c);
        }
        if (used) frames.save(epoch, snapshotSeq, s, eventSerial);
        enet_host_flush(endpoint);
        stats.lastFlushBytes = endpoint->totalSentData - sentBefore;
        stats.maxFlushBytes = std::max(stats.maxFlushBytes, stats.lastFlushBytes);
        added = 0;
        lastSentTick = tick;
        lastSent = now;
    }

    void submit(Input command) {
        if (mode != Mode::Guest) return;
        if (!std::isfinite(command.move.x) || !std::isfinite(command.move.z) || !std::isfinite(command.aim)
            || command.choice < -1 || command.choice > redrawChoice || command.element < -1 || command.element > 2
            || command.lootFocus < -1 || command.lootFocus > int(LootFocus::Brawl)
            || !validDeal(command)) {
            ++stats.rejected;
            return;
        }
        if (lengthSq(command.move) > 1.0f) command.move = normalized(command.move);
        // Pin the first human click (or pilot decision) to the visible offer.
        // Even neutral inputs repeat it until the authority closes that offer.
        const bool clicked = offerVisible && pendingPick.choice < 0 && selectable(command.choice, latest.players[slot].redrawn);
        if (clicked) pendingPick = {command.choice, command.deal};
        command.choice = pendingPick.choice;
        if (command.choice >= 0) {
            command.deal = pendingPick.deal;
            command.proceed = false;
        } else if (!command.proceed) command.deal = 0; // No visible offer, no purchase.
        // A held signal must not cycle again when another action pulses.
        const bool routeDown = command.callRoute;
        command.callRoute = routeDown && !lastInput.callRoute;
        bool pulse = command.cast || command.dash || command.cycle || command.ultimate || command.proceed ||
                     command.callRoute ||
                     (command.element >= 0 && command.element != lastInput.element) ||
                     (command.attack && !lastInput.attack) ||
                     (command.interact && !lastInput.interact);
        Wire data(Message::Command);
        ++commandSeq;
        data.word(epoch); data.word(commandSeq); data.word(latest.tick); data.word(snapshotSeq);
        data.command(command, pulse);
        if (command.choice >= 0) {
            data.id(offered);
            // Retried purchases never ride an unrelated combat impulse.
            command.choice = -1;
            command.deal = 0;
        }
        // The reliable channel only carries the original. Repeating an edge on
        // six subsequent real-time frames often beats a full retransmit RTT.
        const bool queued = (!pulse && !clicked) || sendPacket(server, Impulse, data);
        const auto now = Clock::now();
        for (U32 i = 0; i < EdgeCopies; ++i) {
            auto& prior = recent[i];
            if (!prior.pulse || now - prior.sent > 150ms) continue;
            data.raw(i + 1, 1);
            data.command(prior.input, prior.pulse);
        }
        if (!queued || !sendPacket(server, Realtime, data)) {
            fail("Cannot send player input", Lost);
            return;
        }
        std::move_backward(recent.begin(), recent.end() - 1, recent.end());
        recent[0] = {command, now, pulse};
        lastInput = command;
        lastInput.callRoute = routeDown;
        enet_host_flush(endpoint);
    }
};

Net::Net() : impl(std::make_unique<Impl>()) {}
Net::~Net() = default;

bool Net::host(std::uint16_t port, std::string_view key, bool loopbackOnly, bool dedicated, int startParty) {
    const bool generate = trim(key).empty();
    auto normalizedKey = invite(key);
    impl = std::make_unique<Impl>();
    if (startParty < 1 || startParty > MaxPlayers || (!dedicated && startParty != 1))
        return impl->fail("Invalid starting party size");
    impl->startParty = startParty;
    if (generate) {
        try { normalizedKey = newInvite(); }
        catch (...) { return impl->fail("Enter a custom invite key"); }
    }
    if (normalizedKey.empty()) return impl->fail("Use 4-24 letters, digits or hyphens");
    ENetAddress bind{ENET_HOST_ANY, port};
    if (loopbackOnly) bind.host = ENET_HOST_TO_NET_32(0x7F000001u);
    if (!impl->open(&bind)) return false;
    impl->mode = Impl::Mode::Host;
    impl->key = std::move(normalizedKey);
    impl->port = impl->endpoint->address.port;
    impl->dedicated = dedicated;
    impl->mask = dedicated ? 0 : 1;
    impl->slot = dedicated ? -1 : 0;
    impl->status = dedicated ? "Dedicated server" : "Hosting";
    return true;
}

bool Net::join(std::string_view address, std::uint16_t port, std::string_view key,
               Diver diver, bool alternate, Byte tune) {
    const auto name = trim(address);
    auto normalizedKey = invite(key);
    impl->shutdown();
    auto next = std::make_unique<Impl>();
    next->ticket = std::move(impl->ticket);
    impl = std::move(next);
    if (!validHost(name)) return impl->fail("Use an IPv4 address or hostname");
    if (!port) return impl->fail("Enter a UDP port from 1 to 65535");
    if (!validDiver(diver)) return impl->fail("Choose a valid diver");
    if (tune > 3) return impl->fail("Choose a valid loadout");
    if (normalizedKey.empty()) return impl->fail("Use 4-24 letters, digits or hyphens");
    if (!impl->open(nullptr)) return false;
    impl->requested = diver;
    impl->requestAlternate = alternate;
    impl->requestTune = tune;
    impl->key = std::move(normalizedKey);
    impl->port = port;
    return impl->resolve(name);
}

bool Net::canResume() const {
    const auto& ticket = impl->ticket;
    return impl->mode == Impl::Mode::Offline && ticket.dropped &&
           ticket.expires > Clock::now() && ticket.token != GuestToken{};
}

bool Net::retry() {
    if (!canResume()) return false;
    auto next = std::make_unique<Impl>();
    next->ticket = std::move(impl->ticket);
    impl = std::move(next);
    if (!impl->open(nullptr)) return false;
    const auto& ticket = impl->ticket;
    impl->requested = ticket.diver;
    impl->requestAlternate = ticket.alternate;
    impl->requestTune = ticket.tune;
    impl->key = ticket.key;
    impl->port = ticket.address.port;
    impl->resumeOnly = true;
    return impl->connect(ticket.address);
}

void Net::poll() { impl->poll(); }
void Net::close() { impl->shutdown(); impl->status = "Offline"; }
bool Net::hosting() const { return impl->mode == Impl::Mode::Host; }
bool Net::dedicated() const { return impl->dedicated; }
int Net::startParty() const {
    // The configured head count gates the first departure only. Match the
    // server after a crossing, including for a late arrival or a smaller team.
    const U32 currentDepth = hosting() ? impl->depth : impl->latest.depth;
    return dedicated() && currentDepth > 1 ? 1 : impl->startParty;
}
bool Net::joining() const { return impl->opening(); }
bool Net::connected() const { return hosting() || impl->mode == Impl::Mode::Guest; }
int Net::slot() const { return impl->slot; }
Byte Net::roster() const { return impl->mask; }
Party Net::party() const {
    Party result{};
    if (hosting())
        for (int i = impl->firstGuest(); i < MaxPlayers; ++i)
            if (impl->mask & (1 << i)) result[i] = impl->claims[i].diver;
    return result;
}
PartyKits Net::alternates() const {
    PartyKits result{};
    if (hosting()) {
        for (int i = impl->firstGuest(); i < MaxPlayers; ++i) {
            if (!(impl->mask & (1 << i))) continue;
            const auto& claim = impl->claims[i];
            result |= seatKits(i, claim.alternate, claim.tune);
        }
    }
    return result;
}
bool Net::awaitingResume() const {
    if (!hosting()) return false;
    const auto now = Clock::now();
    for (int i = impl->firstGuest(); i < MaxPlayers; ++i) {
        const auto& claim = impl->claims[i];
        if (!(impl->mask & (1 << i)) && claim.dropped && claim.expires > now && claim.token != GuestToken{})
            return true;
    }
    return false;
}
bool Net::resumed() const { return impl->mode == Impl::Mode::Guest && impl->returned; }
MissedClears Net::missedClears() const {
    return impl->mode == Impl::Mode::Guest ? impl->missed : MissedClears{};
}
Byte Net::takeVacated(Byte* dropped) {
    if (dropped) *dropped = impl->droppedSeats;
    impl->droppedSeats = 0;
    return std::exchange(impl->vacated, Byte{});
}
Byte Net::takeResumed() { return std::exchange(impl->resumed, Byte{}); }
std::uint16_t Net::port() const { return impl->port; }
std::string_view Net::status() const { return impl->status; }
std::string_view Net::key() const { return impl->key; }
U32 Net::epoch() const { return connected() ? impl->epoch : 0; }
U32 Net::submitted() const { return connected() ? impl->commandSeq : 0; }
U32 Net::acknowledged() const { return connected() ? impl->ack : 0; }

int Net::ping() const {
    int ms = 0;
    if (impl->mode == Impl::Mode::Guest) return static_cast<int>(impl->server->roundTripTime);
    if (hosting())
        for (const auto& c : impl->peers)
            if (c.slot >= 0) ms = std::max(ms, static_cast<int>(c.peer->roundTripTime));
    return ms;
}

int Net::ping(int slot) const {
    if (!hosting() || slot < impl->firstGuest() || slot >= MaxPlayers) return 0;
    for (const auto& c : impl->peers) {
        if (c.slot != slot || !c.peer || c.peer->state != ENET_PEER_STATE_CONNECTED) continue;
        // ENet initializes roundTripTime to 500 ms. Only its acknowledgement
        // handler sets lastReceiveTime after taking a real RTT sample.
        if (c.peer->lastReceiveTime) return static_cast<int>(c.peer->roundTripTime);
    }
    return 0;
}

Input Net::input(int slot) {
    if (hosting() && slot >= impl->firstGuest() && slot < MaxPlayers && !(impl->botSeats & (1 << slot)))
        for (auto& c : impl->peers)
            if (c.slot == slot) {
                auto command = c.commands.consume(Clock::now());
                // A recovered attack carries old buttons. Keep its aim, but
                // use the newest hold or release while operating a terminal.
                // Outside a channel a queued salvage tap still counts.
                if (impl->phase == RunPhase::Travel && (c.commands.held.interact || impl->operatorSlot == slot + 1))
                    command.interact = c.commands.held.interact;
                if (c.offer.pending.choice >= 0) {
                    const auto pick = std::exchange(c.offer.pending, Pick{});
                    command.proceed = false;
                    command.choice = pick.choice;
                    command.deal = pick.deal;
                }
                return command;
            }
    return {};
}

void Net::publish(const State& state) { impl->publish(state); }
void Net::submit(const Input& input) { impl->submit(input); }

bool Net::receive(State& result) {
    if (!impl->unread) return false;
    result = impl->latest;
    impl->offerVisible = impl->offered != 0;
    impl->unread = false;
    return true;
}

Net::Stats Net::stats() const {
    impl->collect();
    return impl->stats;
}

} // namespace ml
