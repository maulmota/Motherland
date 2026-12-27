# Hosting a private run

A standalone Motherland server runs the district and combat without graphics, audio or a player character. All four players connect through **Join Co-op**. Any one of them can leave without closing the game for the other three. If one of the players can keep the game open, choose **Host Co-op** in the game instead. That option needs no additional download.

Players can mix Vesper, Rook and Sable or bring the same diver with different kits. Each desktop saves its own diver’s Renown and loadout. The server tracks the current expedition, with no account database or permanent save.

## Start a run

Use the server only with trusted players on a private network. Invites and reconnect tickets travel in plain text. Run the command in the extracted folder. Set `--party` to the number who will be there at the start.

Extract the matching Windows x64, Apple Silicon or Linux x86-64 package on a machine your party can reach. Get the [server download matching your game version](https://github.com/maulmota/Motherland/releases/tag/v0.4.1). Match the hexadecimal code printed at startup to the client release. In 0.4.1 the code is `0be4c55d`. A server console can omit the leading zero and show `be4c55d`. The example below starts four people in The Salt Divide.

```sh
./motherland_server --listen --seed 24017 --party 4 --difficulty onslaught
```

In PowerShell run

```powershell
.\motherland_server.exe --listen --seed 24017 --party 4 --difficulty onslaught
```

1. The interactive console shows a new disposable key. When it finds a LAN address, it also shows an invitation that starts with **Motherland**. Send this line privately to your group.
2. Each player chooses **Join Co-op** and picks a diver. Press **T** to adjust their loadout. Continue to the connection screen, use **Paste Invite**, check the destination and select **Connect**. Use `127.0.0.1` on the server machine itself. Other computers need its reachable IPv4 address or host name.
3. In the opening lobby, wait for the number set by `--party`. Anyone can now move, attack, dash or cast to start. The lobby stays safe until that first action. Players may still join an open seat during play.

## Continue or leave

- **District Clear** is an intermission. For up to 90 seconds after a victory, any connected player can select **Push Deeper** for the whole party. Coordinate first. If everyone leaves or time expires, the server closes.
- The next district opens in a safe lobby. Only one player is required from here on, even if some teammates left. Wait for everyone to load, then move to start combat. Connected players keep their kits, circuit, ultimate meter, earned Renown and the imprints picked in the district just cleared. Older imprints and Redline expire. Everyone starts at full health.
- A defeat ends the expedition. Results remain for up to 90 seconds or until the last person leaves. Launch the server again for a new run. Ctrl+C stops it at any time.
- After a disconnect, reconnect from the same running game to the same address, port and key within 60 seconds. The original seat must still be free. Wait for a missing teammate to rejoin **before** crossing districts. The crossing clears absent players’ reservations.
- When everyone disconnects during play, simulation stops and the server waits up to 65 seconds for a return. An empty lobby expires after 15 minutes. The overall process limit still applies in all phases.

## Reachability

Use a trusted private network or an existing VPN shared by the players. For friends on separate networks, use an already reachable machine or replace the address in the invite with its reachable VPN address. **UDP 42963** is the default port. The suggested local address often only works on the same LAN. Receiving an invitation alone does not create a route to a private address.

`--listen` accepts traffic on all IPv4 interfaces. Choose `--loopback` for tests on just the local computer. The game does not create firewall rules, map router ports or establish a relay. Key validation and reconnect tickets are unencrypted. This build has no user accounts, production authentication, moderation, matchmaking or public server discovery. Keep a server private, share only disposable invites and stop it after the session.

## Options

| Option | Effect |
| --- | --- |
| `--difficulty NAME` | Choose `story`, `standard` (default), `onslaught` or `cataclysm`. This choice covers every district and joining player. |
| `--seed N` | Set the 32-bit run seed. Try 24017 for The Salt Divide, 24018 for Brineworks, 24019 for Glass Reach or 24020 for Iron Wake. Omit to roll a new route. |
| `--port N` | Override UDP 42963. Zero asks the operating system for a free port. |
| `--party 1` through `--party 4` | Set the minimum party for the opening lobby only. The default is one. |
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
