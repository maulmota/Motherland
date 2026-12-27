// Internal to net.cpp. Live multi-datagram snapshots use equally sized
// independent slices plus one XOR repair slice. No retransmit and no waiting
// on an older frame. Reliable end-of-district messages still go through ENet.
constexpr std::size_t SlicePayload = 1168;
constexpr std::size_t SliceHeader = HeaderBytes + 7; // Serial, total bytes, index.
constexpr std::size_t sliceCount(std::size_t n) { return (n + SlicePayload - 1) / SlicePayload; }
constexpr std::size_t sliceWidth(std::size_t n) { return (n + sliceCount(n) - 1) / sliceCount(n); }
static_assert(SlicePayload + SliceHeader < SinglePacket && sliceCount(PacketLimit) < 31);

bool sendLive(ENetPeer* peer, const Wire& packet, U32 serial, Net::Stats& stats) {
    const auto size = packet.bytes.size();
    if (size <= SinglePacket) return sendPacket(peer, Realtime, packet);
    const auto count = sliceCount(size);
    const auto width = sliceWidth(size);
    std::array<Byte, SlicePayload> parity{};
    Wire part(Message::Slice);
    part.word(serial);
    part.raw(static_cast<U32>(size), 2);
    part.bytes.resize(SliceHeader + width);
    auto* payload = part.bytes.data() + SliceHeader;
    for (std::size_t i = 0; i <= count; ++i) {
        part.bytes[SliceHeader - 1] = static_cast<Byte>(i);
        if (i == count) std::copy_n(parity.begin(), width, payload);
        else {
            const auto len = std::min(width, size - i * width);
            std::copy_n(packet.bytes.data() + i * width, len, payload);
            std::fill(payload + len, payload + width, Byte{});
            for (std::size_t j = 0; j < len; ++j) parity[j] ^= payload[j];
        }
        if (!sendPacket(peer, Realtime, part)) return false;
        // A single UDP loss must never take two slices from this frame.
        enet_host_flush(peer->host);
    }
    ++stats.protectedSnapshots;
    stats.repairBytes += part.bytes.size();
    return true;
}

struct SliceQueue {
    struct Frame {
        U32 serial{}, mask{};
        std::size_t size{};
        std::vector<Byte> pieces;
    };
    std::array<Frame, 8> frames{};

    // Only a complete, validated frame ever reaches the snapshot decoder.
    // Each serial owns a bounded slot, so reordering across frames is safe.
    std::span<const Byte> accept(Wire& part, U32 latest, U32& serial, bool& repaired) {
        part.word(serial);
        const std::size_t size = part.raw(0, 2);
        const std::size_t index = part.raw(0, 1);
        if (!part.ok || size <= SinglePacket || size > PacketLimit || !serial) { part.ok = false; return {}; }
        const auto count = sliceCount(size);
        const auto width = sliceWidth(size);
        if (index > count || part.source.size() != SliceHeader + width) { part.ok = false; return {}; }
        if (!newer(serial, latest)) return {};
        auto& f = frames[serial % frames.size()];
        if (!f.mask || f.serial != serial) {
            if (f.mask && !newer(serial, f.serial)) return {};
            f.serial = serial;
            f.mask = 0;
            f.size = size;
            f.pieces.resize((count + 1) * width);
        }
        if (size != f.size) { part.ok = false; return {}; }
        const U32 bit = 1u << index;
        if (f.mask & bit) return {};
        f.mask |= bit;
        std::copy_n(part.source.data() + SliceHeader, width, f.pieces.data() + index * width);
        if (std::popcount(f.mask) < static_cast<int>(count)) return {};
        const U32 missing = ((1u << count) - 1u) & ~f.mask;
        if (missing) {
            // Exactly one data slice is absent and the parity slice is present.
            const auto lost = static_cast<std::size_t>(std::countr_zero(missing));
            auto* dest = f.pieces.data() + lost * width;
            std::copy_n(f.pieces.data() + count * width, width, dest);
            for (std::size_t i = 0; i < count; ++i) {
                if (i == lost) continue;
                const auto* src = f.pieces.data() + i * width;
                for (std::size_t j = 0; j < width; ++j) dest[j] ^= src[j];
            }
            repaired = true;
        }
        return {f.pieces.data(), size};
    }
};
