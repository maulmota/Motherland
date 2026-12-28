# Building Motherland with a teammate

Clone [Motherland](https://github.com/maulmota/Motherland) into a short local path with Git and open the repository root as the project in T3 Code. Use a separate clone per person. A downloaded source ZIP lacks Git history and cannot pick up new changes. Anyone can clone the public project. Pushing to it requires write access, or you can use a fork and propose a pull request.

```sh
git clone https://github.com/maulmota/Motherland.git
cd Motherland
```

For Astra-led work, choose the newest available Astra in the T3 model picker, ideally 6.3 or higher. Starting in Opus or Fable works too. That session keeps its lead and requests an Astra review.

Start a thread and describe a player experience. For example, “Make the Howitzer's second shell easier to spot through the snow. Show me before and after on seed 24021.” You do not need a custom prompt or a second computer.

[AGENTS.md](AGENTS.md) is the shared instruction file. [CLAUDE.md](CLAUDE.md) imports it for clients that read Claude project memory. [Game context](docs/GameContext.md) maps a feature to its rules, art, persistence and tests. Keep instructions in one place. The client supplies the lead model, installed providers and permission to delegate. Files in the repo cannot enable a subscription, force a model switch or guarantee an independent review.

## Staying in sync

The lead checks for updates before editing, after long work and just before handing off or pushing. Run these from a trusted clone. No Git hooks, global settings, background polling or credentials in the repository are required.

| When | Windows PowerShell | macOS or Linux |
| --- | --- | --- |
| Start a change | `.\tools\sync.cmd start` | `sh tools/sync.sh start` |
| Check progress or hand off | `.\tools\sync.cmd check` | `sh tools/sync.sh check` |

Git Bash on Windows can use the `sh` column. The Windows wrapper uses Git for Windows' bundled shell. Both commands fetch. **Only `start` can update files**, by fast-forwarding a clean branch to its verified, same-name upstream. It does not merge the default branch into a topic, change branches, stash edits or push. `check` leaves your branch, index contents and working files alone. The tool checks the remote's advertised default branch, preferring `upstream` for forks, then `origin`, then a sole remote. It checks the current branch's tracking remote too. A new local topic that inherited tracking of the remote default uses that ref as a base only. It never fast-forwards to a differently named branch.

| Result | What to do |
| --- | --- |
| `CURRENT` (0) | HEAD includes both fetched tips, or the base for an unpublished branch. Read any local edits. Record your starting commit and the base hash printed by the command. Reopen changed instructions after a fast-forward. |
| `REVIEW` (2) | Check `git status`. Preserve pending edits and Git operations. Inspect `git log --oneline --left-right HEAD...origin/main` and `git diff --stat HEAD...origin/main`, substituting the actual reported base or tracking ref. Retry a transient index lock after the other Git process finishes. Never delete another writer’s lock. |
| `UNVERIFIED` (3) | No reliable remote comparison. Typical causes are an archive, an offline machine, renamed or deleted refs, a limited clone or missing access. Keep local work, flag the limitation and recheck before integrating. Leave TLS verification enabled. |
| Usage error (1) | Use `start` or `check`. |

**Work in parallel.** On a fresh clone or a clean default branch, create a short-lived topic before you edit, for example `git checkout -b gameplay/howitzer-warning`. Respect a contributor's existing topic or explicit branch choice. Keep temporary captures in ignored `build/captures/`. Use one writer per file. A shared checkout has one Git index, so designate one integrator. Parallel reviewers need the uncommitted diff and new files, or a reachable commit. Do not assume another worktree contains them.

**When someone else lands work.** Fetch again. Compare your start and end base hashes. Read their commits and compare overlapping files. On a clean, owned topic that is simply behind, use `git merge --ff-only <verified-base-hash>` after inspecting the incoming diff. On a fork this can be the advertised upstream default, even if the fork's default is older. If both sides have new commits, integrate the verified base with a normal merge on your topic when authorized to commit. If the intent conflicts, pause that part and explain the competing changes. Do not reset or rewrite a collaborator's branch. Retest the combined result. If the branch is dirty, finish or isolate your work without dropping theirs. If the branch moved mid-push, fetch and reconcile again. An explicit request to publish does not authorize force-pushing. Without a push or merge, other clones cannot see a local edit. No files change in the background.

**Default handoff.** Leave the tested diff on the local topic and clearly mark unpublished work. An explicit request such as “Share this change in a pull request” authorizes committing the scoped changes, fetching again, retesting the combined result, pushing the topic and opening a PR. Include the tested revision, seed and remaining platform checks. Other collaborators get the change on their next sync after merge. A teammate who needs it sooner can explicitly work from that published topic.

## Build on this computer

Use **CMake 3.24+**, a C++20 compiler and the local SDK. On Windows use x64 MSVC with the **Desktop development with C++** tools and a Windows SDK. If CMake is only available inside Visual Studio, use its x64 developer environment. On a Mac use Apple Clang with the command-line tools. Prefer a short local checkout for Windows path limits. Only build the host platform. No network drive, second OS, signing identity or Apple tools are needed on Windows.

If CMake or a compiler is missing, inspect the existing developer tools first. Complete checks that can run, report the specific missing prerequisite and get permission before installing system software. Lack of Rust still allows both `rules` and `desktop`.

Choose the smallest preset that exercises the change. New builds use Release and separate directories. Only build trusted revisions, since CMake executes project code.

| Preset | What it covers | Additional requirements |
| --- | --- | --- |
| `rules` | Combat, maps, crews, progression, networking rules, server and headless tests | Bundled ENet. No window, downloads, graphics library or Rust required. |
| `desktop` | Full solo, AI crew, LAN, visuals, audio, menus, local history | First configure fetches pinned raylib 5.5. Playing and frame tests need OpenGL 3.3. Internet invites are disabled. |
| `internet` | Desktop plus encrypted Internet invites and transport tests | Rust 1.91+ and Cargo, x64 MSVC target on Windows. First build downloads locked dependencies. A test run does not contact a live peer by default. |

For a rules change run these from the repository root. Substitute `desktop` or `internet` throughout for broader coverage.

```sh
cmake --preset rules
cmake --build --preset rules
ctest --preset rules
```

For a playable copy with assets, run the following. Use `internet` in all four commands for remote co-op.

```sh
cmake --preset desktop
cmake --build --preset desktop
ctest --preset desktop
cmake --install build/desktop --config Release
```

Launch `build/desktop/play/motherland.exe` on Windows or `./build/desktop/play/motherland` on macOS. The Internet build lives under `build/internet/play`. Launch the installed copy with `--selftest` for a six-frame graphics smoke test. It opens a hidden graphics context, so skip it on a displayless host. A passing smoke test cannot establish frame pacing, sound quality or multiplayer latency.

### Reproduce a combat frame

For the Howitzer example, run this from the repository root on Windows after installing the desktop preset. It records a short scripted fight with a fixed clock, two visible targeting circles at frame 120 on the tested build and no live invite. On macOS use `./build/desktop/play/motherland` instead of the Windows executable.

```powershell
.\build\desktop\play\motherland.exe --demo --fixed --hidden --clean --seed 24021 --diver mote --difficulty standard --frames 180 --shot 120 --out build/captures/snow --log build/captures/snow/game.log --events build/captures/snow/events.txt
```

Open `build/captures/snow/Motherland-000120.png`. Use a different folder for the second capture. Omit `--clean` to see the HUD. If timing changed, find the new hit in the event log and compare equivalent moments. This is a scripted run. Ask a player to judge how the warning feels in motion.

For a focused check after building, use `ctest --preset rules -R "^(map|director|hunting)$"`. Run the wider affected suite before handoff. With Python 3.9+ you can run `python -B -m unittest discover -s tools -p "test_*.py"` for tool changes. The sync tests use temporary local Git repositories with no Internet access. A documentation-only change usually needs link and command checks, not a complete build.

[Balance experiments](tools/balance/README.md) can reproduce a tier comparison or test when each diver should call the guardians.

## Review and handoff

1. **Give reviewers evidence.** Include the player goal, reproduction seed, diver, loadout, difficulty, crew, changed files and real results. Use a fresh-context Opus review for normal Astra-led work. Ask Fable about consequential technical or UI options before committing to them. In an Anthropic-led session ask Astra. Use the model family and availability rules in [AGENTS.md](AGENTS.md).
2. **Check what you can run.** For UI, include small-window and controller coverage. For art or animation compare the same moment before, during and after contact. For network changes compare client and server compatibility, recovery and authority. Distinguish offline validation, loopback, relayed play and human play. Do not use another person's live saves or private history as fixtures.
3. **Hand off unsupported targets.** For example, “Windows x64, `desktop`, all tests passed. macOS skipped, no Mac available. On Apple silicon, check this commit with the same preset and seed 24021.” Name actual failures separately. Do not start a release to fill a platform gap.
4. **Leave a small diff.** Check `git diff --check`, staged changes and untracked files. Report the base and topic revision, sync status, test commands, skipped checks and remaining risks. Keep only needed local build trees. Do not clear shared caches, source, saves, active builds or other contributors' files. Distribution and tags are separate, explicitly authorized operations.
