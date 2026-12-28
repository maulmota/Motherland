// An overlay on one display sample. Raw events stay available to the run
// log, replay, achievements and host statistics. Only presentation consumers
// see an early local launch, and only after the controller accepted the input.
struct WeaponCues {
    struct Volley {
        std::array<Event,3> rays{};
        int count{};
        U32 command{};
    };
    struct Receipt {
        Event launch{};
        U32 command{};
        double played{};
    };
    // A rail can release on the tick immediately before a buffered dodge.
    std::array<Volley,2> launches{};
    int launchCount{};
    std::array<Receipt,8> receipts{};
    int receiptCount{};
    int armed{-1}, canceledCombo{-1};
    U32 cancelCommand{};
    U32 armedAt{}, shotAt{};
    Player shot{};
    bool released{};
    bool ready{};
    std::array<Event,MaxEvents> original{};
    int saved{-1};
    State* overlay{};

    void cancel() {
        launchCount = 0;
        armed = saved = -1;
        ready = released = false;
        overlay = nullptr;
    }

    void clear() {
        cancel();
        receiptCount = 0;
    }

    void beginFrame() {
        canceledCombo = -1;
        launchCount = 0;
        released = false;
        ready = true;
        saved = -1;
        overlay = nullptr;
    }

    void start(const Map& map, const Player& p, int slot, Vec2 from, U32 sequence) {
        if (p.action == Action::Attack && diverRanged(p.diver)) {
            armed = p.combo;
            armedAt = sequence;
            return;
        }
        if (p.action != Action::Dash && p.action != Action::Attack) return;
        if (launchCount == int(launches.size())) return;
        auto& group = launches[launchCount++];
        group.command = sequence;
        group.count = 1;
        if (p.action == Action::Dash) {
            const float distance = diverDashDistance(p.diver);
            const Vec2 to = p.diver == Diver::Mote ? moteBlink(map,from,dir(p.yaw))
                                                   : map.move(from,dir(p.yaw)*distance,PlayerRadius);
            group.rays[0] = {EventKind::Dash,p.element,from,to,distance,slot,0};
        } else {
            group.rays[0] = {EventKind::Swing,p.element,from,from+dir(p.yaw)*p.reach,float(p.combo),slot,0};
        }
    }

    // Keep the aim from the actual release tick if several commands land
    // in one draw. A subsequent aim pivot or dash must not steer that shot.
    void release(const Player& p, U32 sequence) {
        if (released || !diverRanged(p.diver) || p.action != Action::Attack ||
            p.phase < diverAttackPhase(p.diver,p.combo)) return;
        shot = p;
        shotAt = sequence;
        released = true;
    }

    void finish(const State& s, const Map& map, int slot, U32 sequence) {
        if (armed < 0) return;
        const Player& p = s.players[slot];
        release(p,sequence);
        if (released && shot.combo == armed && !later(armedAt,shotAt) && launchCount < int(launches.size())) {
            if (p.action == Action::Attack && p.combo == armed) shot.pos = p.pos;
            const bool finisher = armed == 2;
            const bool spell = shot.diver == Diver::Mote;
            const float heading = !spell && shot.alternate ? scatterHeading(s,map,shot) : shot.yaw;
            if (spell) shot.reach = moteReach(shot.reach,shot.alternate);
            else if (shot.alternate) shot.reach = std::max(0.f,shot.reach - 4.f);
            // Keep host order, including the Trident's centre-first fan.
            // The staff stops on the first body even on its third shot.
            // Effects on contact and charge gains are host-only.
            auto& group = launches[launchCount++];
            group.command = shotAt;
            group.count = 0;
            constexpr std::array<int,3> staff{0,-1,1}, carbine{-1,1,0};
            for (int side : spell ? staff : carbine) {
                if (side && !shot.alternate) continue;
                shot.yaw = spell ? moteHeading(heading,side) : heading + float(side)*(Tau/30.f);
                const auto trace = traceRail(s,map,shot,false,!spell && finisher,0);
                const auto end = spell && trace.count ? s.enemies[trace.line[0].index].pos : trace.target;
                group.rays[group.count++] = {spell ? EventKind::Spell : EventKind::Rail,shot.element,shot.pos,end,
                                              finisher ? 1.f : 0.f,slot,0};
            }
            // A dodge already queued in this same frame follows its shot.
            if (launchCount == 2) std::swap(launches[0],launches[1]);
            armed = -1;
        }
        if (p.action != Action::Attack || p.combo != armed) armed = -1;
    }

    // The wire carries a cumulative input ACK, not an action sequence on
    // each event. A movement coalesce can put the release two ticks ahead.
    // Limit matching to a local launch with the same kit payload and origin.
    static bool matches(const Event& host, const Event& preview, U32 command, U32 ack) {
        return preview.slot == host.slot && preview.kind == host.kind && preview.value == host.value &&
               preview.element == host.element && !later(command,ack+2) &&
               lengthSq(host.from-preview.from) <= 2.5f*2.5f &&
               (host.kind == EventKind::Rail || host.kind == EventKind::Spell ||
                dot(host.to-host.from,preview.to-preview.from) >= 0.f);
    }

    // A held repeat can start on the host a tick before a local dodge.
    // Suppress its aborted windup only if this view already played the
    // canceling dodge. The raw host swing survives for the session log.
    bool canceledWindup(const Event& e, int index, const Player& host, U32 ack) const {
        if (e.kind != EventKind::Swing) return false;
        for (int i=0;i<receiptCount;++i) {
            const auto& dodge = receipts[i];
            if (dodge.launch.kind != EventKind::Dash || dist(e.from,dodge.launch.from) > 1.5f) continue;
            if (e.value == canceledCombo && dodge.command == cancelCommand) return true;
            // Both events can arrive together after a dropped snapshot.
            if (host.action != Action::Dash || e.value != (host.combo+1) % (host.diver==Diver::Rook ? 2 : 3))
                continue;
            for (int j=index+1;j<saved;++j) {
                const auto& next = original[j];
                if (next.slot != e.slot) continue;
                if (next.kind == EventKind::Dash)
                    return dist(e.from,next.from) < .35f && matches(next,dodge.launch,dodge.command,ack);
                if (next.kind == EventKind::Hit || next.kind == EventKind::Swing) break;
            }
        }
        return false;
    }

    void present(State& s, int slot, U32 ack, double now, const State& host,
                 GuestView::Metrics& stats, Histogram& timing) {
        if (!ready || slot < 0 || slot >= MaxPlayers) return;
        ready = false;
        if (!launchCount && !receiptCount && armed < 0) return;
        saved = s.eventCount;
        overlay = &s;
        original = s.events;
        s.eventCount = 0;
        for (int i=0; i<saved; ) {
            const auto& e = original[i];
            bool mute = false;
            int count = 1;
            // Split, shatter, channel and mutation events must arrive once
            // from the host, even when packed beside a predicted volley.
            const bool primary = (e.kind == EventKind::Rail || e.kind == EventKind::Spell) &&
                                 (e.value == 0.f || e.value == 1.f);
            if (e.slot == slot && (primary || e.kind == EventKind::Swing || e.kind == EventKind::Dash)) {
                if (primary && s.players[slot].alternate) {
                    while (count < 3 && i+count < saved) {
                        const auto& next = original[i+count];
                        if (next.kind != e.kind || next.slot != slot || next.value != e.value ||
                            next.from != e.from || next.element != e.element) break;
                        ++count;
                    }
                }
                for (int j=0; j<receiptCount; ++j) {
                    const auto& r = receipts[j];
                    if (now-r.played > 1. || !matches(e,r.launch,r.command,ack)) continue;
                    timing.record(float((now-r.played)*1000.));
                    ++stats.matchedLaunches;
                    std::move(receipts.begin()+j+1,receipts.begin()+receiptCount,receipts.begin()+j);
                    --receiptCount;
                    mute = true;
                    break;
                }
                if (!mute) mute = canceledWindup(e,i,host.players[slot],ack);
                // On a fast connection the host can beat the projected
                // release to this draw. In that case play the host cue once.
                if (!mute) {
                    for (int j=0; j<launchCount; ++j) {
                        auto& cue = launches[j];
                        if (matches(e,cue.rays[0],cue.command,ack)) cue.count = 0;
                    }
                    if (primary && armed >= 0 && !later(armedAt,ack) && e.value == (armed==2 ? 1.f : 0.f))
                        armed = -1;
                }
            }
            if (!mute) {
                std::copy_n(original.begin()+i,count,s.events.begin()+s.eventCount);
                s.eventCount += count;
            }
            i += count;
        }

        // Process a late packet first, then retire unmatched receipts. A
        // rejected input cannot silence a subsequent press of the same kind.
        int keep = 0;
        for (int i=0; i<receiptCount; ++i) {
            const auto& r = receipts[i];
            // An idle sample alone can be the last tick before a buffered
            // swing. A reported dash cooldown also establishes a denial.
            if (r.launch.kind == EventKind::Dash && !later(r.command,ack) &&
                walking(host.players[slot].action) && host.players[slot].dashCd > 0) continue;
            if (!later(ack,r.command+5) && now-r.played <= 1.) receipts[keep++] = r;
        }
        receiptCount = keep;
        for (int i=0; i<launchCount; ++i) {
            const auto& cue = launches[i];
            if (!cue.count || s.eventCount+cue.count > MaxEvents || receiptCount == int(receipts.size())) continue;
            std::copy_n(cue.rays.begin(),cue.count,s.events.begin()+s.eventCount);
            s.eventCount += cue.count;
            receipts[receiptCount++] = {cue.rays[0],cue.command,now};
            ++stats.previewedLaunches;
        }
    }

    void restore(State& s) {
        if (saved < 0 || overlay != &s) return;
        s.eventCount = saved;
        s.events = original;
        saved = -1;
        overlay = nullptr;
    }
};
