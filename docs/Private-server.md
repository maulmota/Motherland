# Hosting a private run

Use a matching client and host. The 0.6.5 source uses compatibility code `d490d064`. The 0.6.4 release uses `c3deead7`. Choose Manual / LAN or Server for a dedicated session. The three INSANE tiers in 0.6.5 bring three, four or five simultaneous guardians. Defeat them all to clear the district.

The dedicated host has no local player. It never creates personal run history. Each human player controls their own client reports with **F8** in the title or pause menu.

A standalone Motherland server runs the district and combat without graphics, audio or a player character. Up to four players connect through **Join Co-op**. Any one of them can leave without closing the game for the others. For a simpler two-device session, one player can choose **Host Co-op** and the other can join directly.

Players can mix Vesper, Rook, Sable and (in 0.6.5) Mote or bring the same diver with different kits. Each desktop saves its own diver’s Renown and loadout. The server tracks the current expedition, with no account database or permanent save.

## Start a run

For 0.6.5, [build the server from source](#build-without-the-desktop-game) on a machine your party can reach. For a published version, extract the matching server archive. Use a server from the same release as your client. For packaged builds, check the eight hexadecimal digits in build.json against the release notes. The console prints the same code at startup and can omit leading zeroes. The example below waits for four people in The Salt Divide.

```sh
./motherland_server --listen --seed 24017 --party 4 --difficulty onslaught
```

In PowerShell run

```powershell
.\motherland_server.exe --listen --seed 24017 --party 4 --difficulty onslaught
```

1. The interactive console shows a new disposable key. When it finds a LAN address, it also shows an invitation that starts with **Motherland**. Send this line privately to your group.
2. Each player picks a diver and can open **Loadout** with **T** or a right-stick click. Choose **Join Co-op**, use **Paste Invite**, check the destination and select **Connect**. Use `127.0.0.1` on the server machine itself. Other computers need its reachable IPv4 address or host name.
3. In the opening lobby, wait for the number set by `--party`. Anyone can now move, attack, dash or cast to start. The lobby stays safe until that first action. Players may still join an open seat during play.

## Play with AI teammates

To start with two friends at the controls and two AI companions, run the following on the server. The first two seats must be filled by humans before combat can start.

```sh
./motherland_server --listen --party 2 --bots 2 --seed 24017 --difficulty standard
```

The host runs the AI for the whole team. The four seats include all humans and companions. New players take priority, and a live return ticket holds its seat for the disconnected player. An empty server never plays by itself. A single connected player can read cards at their own pace. With two or more humans, each draft has a 30-second deadline.

Aim at a target and press **G** or click the left stick to concentrate fire. Tap the same enemy again to clear your order. Start operating a raid terminal yourself and a companion can join the hold. Companions can revive you, set up assists and answer your ultimate. You keep Renown and collection progress. Timed Blackout records require a human-only team.

## Continue or leave

- **District Clear** is an intermission. Any connected player can select **Push Deeper** for the whole party. Coordinate first. After a Blackout, wait four seconds. Any connected player can then choose **Assault Motherland** for a five-sector siege or continue the regular circuit. The first accepted choice takes the party through together. The usual deadline is 90 seconds. An eligible return ticket can extend the screen up to 155 seconds from victory. A clean exit by everyone closes the server.
- The next district opens in a safe lobby. Only one player is required from here on, even if some teammates left. Wait for everyone to load, then move to start combat. Connected players keep their kits, weapon mods, reactors, scrap, circuit, ultimate meter, earned Renown and all imprint ranks. In 0.6.5, personal gear and Threat also carry over. The 30 imprints hold 88 ranks between them. Only the last drive captured in the previous district carries over. Health refills, Trace resets and Redline expires.
- A defeat ends the expedition. Results remain for up to 90 seconds or until the last person leaves. Launch the server again for a new run. Ctrl+C stops it at any time.
- If the connection drops, keep the game open. It tries to recover the seat once. On a dedicated victory screen, choose **Rejoin Party** if offered. A vacant seat can cross one district boundary during this outage. Return to the same host, port and key within 60 seconds and before 3,600 simulation ticks have elapsed. A new occupant, another crossing or a restart ends the reservation. Missed fights do not pay out.
- When everyone disconnects during play, simulation stops and the server waits up to 65 seconds for a return. An empty lobby expires after 15 minutes. The overall process limit still applies in all phases.

## Reachability

Use a trusted private network or an existing VPN shared by the players. For friends on separate networks, use an already reachable machine or replace the address in the invite with its reachable VPN address. **UDP 42963** is the default port. The suggested local address often only works on the same LAN. Receiving an invitation alone does not create a route to a private address.

`--listen` accepts traffic on all IPv4 interfaces. Choose `--loopback` for tests on just the local computer. The game does not create firewall rules, map router ports or establish a relay. Key validation and reconnect tickets are unencrypted. This build has no user accounts, production authentication, moderation, matchmaking or public server discovery. Keep a server private, share only disposable invites and stop it after the session.

## Options

| Option | Effect |
| --- | --- |
| `--difficulty NAME` | Choose `story`, `standard` (default), `onslaught`, `cataclysm`, `insane`, `insane-ii` or `insane-iii`. The last two require 0.6.5. This choice covers every district and joining player. |
| `--seed N` | Set the 32-bit run seed. Try 24017 for The Salt Divide, 24018 for Brineworks, 24019 for Glass Reach, 24020 for Iron Wake, 24021 for Rime Array or 24022 for Floodline in 0.6.5. Omit to roll a new route. |
| `--port N` | Override UDP 42963. Zero asks the operating system for a free port. |
| `--party 1` through `--party 4` | Set the minimum human count for the opening lobby only. The default is one. |
| `--bots 0` through `--bots 3` | Fill up to this many unused seats with AI allies. The default is zero. |
| `--seconds N` | Limit total wall time. Default 10,800 seconds, maximum 86,400. |
| `--report PATH` | Create a new JSON file with outcome and network counters. It contains no invitation or IP address. |
| `--key-stdin` | Supply one line of 4–24 letters, digits or hyphens from a private input stream. Required if standard output is redirected. The server suppresses its invite display in this mode. |

## Build without the desktop game

Use CMake 3.24 or newer and a C++20 toolchain. The ENet sources and notice are included. Keep build and install directories on a local disk.

```sh
cmake -S . -B build-host -DMOTHERLAND_SERVER_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-host --config Release --parallel
ctest --test-dir build-host -C Release --output-on-failure
cmake --install build-host --config Release --prefix host-out
```

The server build omits raylib and all game assets. The headless test suites cover maps, simulation, transport, guest presentation, server lifecycle, pilots, progression, new enemies, skills and district transitions. A full desktop build also provides the `motherland_server` target. Matching rules and transport sources generate the same compatibility number across platforms.
