# Working on Motherland

A player can start with a game idea in ordinary language. Take it through implementation and verification on the equipment here. Do not make the player configure agents, a NAS, a second computer or a release pipeline.

## Start every change

1. Find the repository root. Read `git status --short --branch`, the current diff and relevant recent commits. Protect existing edits. If `docs/Studio.md` exists, read it before touching a shared checkout.
2. In an ordinary trusted clone, run `.\tools\sync.cmd start` on Windows or `sh tools/sync.sh start` in Git Bash, macOS or Linux. This fetches updates and permits a safe fast-forward. Follow [sync and conflict handling](CONTRIBUTING.md#staying-in-sync) if the result is anything other than current. For strictly read-only tasks, skip fetching. `check` updates remote-tracking refs. Re-read changed instructions and files after an update.
3. On a clean default branch, start a short-lived topic for new work after syncing. Respect a branch the contributor explicitly selected. Never switch an occupied worktree under someone else.
4. Read [Game context](docs/GameContext.md) and the relevant source and tests. Check the version in `CMakeLists.txt`. A release download can trail the source. Establish what the player should experience and one way to reproduce it.
5. Detect the local OS, available toolchain, graphics session and permitted model providers. Choose the smallest meaningful [native check](CONTRIBUTING.md#build-on-this-computer). A Windows-only contributor skips macOS builds, signing and tests. Apply the same rule in reverse. Never reach for another device just because an old note mentions it.

## Who does what

Use the latest available **Astra** (prefer 6.3+) to lead implementation, integration and tests when choosing a lead. Keep the user's active session and explicit choices. In T3 Code use `orchestrator_capabilities` when available to inspect the catalog and child permissions before the first cross-provider delegation. Resolve by family on this machine each session. Do not hardcode provider accounts or environment IDs.

- **Astra lead** — request an independent **Opus** review (prefer 5.6+) of substantive changes, including regressions, gameplay, art and animation. Bring in **Fable** (prefer 5.2+) for significant architecture, interface, navigation and readability decisions. Get input early while doing independent work.
- **Anthropic lead**, including Opus or Fable — keep that lead and ask the latest **Astra** (prefer 6.3+) for independent technical and UI review. With another lead, prefer Astra review where available.
- Use available, permitted models only. Respect explicit model constraints. If a reviewer or subagents are unavailable, say which review was skipped and do a separate self-review. Never label it independent. No account setup or silent provider switch.
- The lead assigns non-overlapping files, owns shared interfaces and integrates. Give reviewers the goal, base revision, actual diff including new files, test results and screenshots for visual work. Request concrete findings. Check them against the game. Reviewers stay read-only and do not spawn more reviewers. The lead reproduces issues and retests fixes.

## Before handoff

- Follow the [gameplay and network invariants](docs/GameContext.md#boundaries-that-matter). Add a regression case. Check the actual game for visible or timing changes when possible. Use comparable images for visual choices and record why one alternative won.
- Run `.\tools\sync.cmd check` or `sh tools/sync.sh check` again after long work and immediately before handoff or push. Inspect changes since the starting revision. Reconcile overlaps and retest. No automatic stash, reset, rebase, force-push, publishing or release.
- Use `build/captures/` for local comparisons or the workstation's approved review path. Keep game saves, histories, credentials, invites, captures with private information and build output out of Git. Clean only your own disposable work. Update the game map, controls and change notes when behavior changes.
- Leave edits local unless asked to commit or share. State what changed, how to try it, revision and sync state, tests that ran, unavailable checks and remaining risks. A skipped platform is not a failed build. A failed check on an available platform is a finding.
