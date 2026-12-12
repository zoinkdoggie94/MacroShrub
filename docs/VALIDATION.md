# Validation ledger

This is development software, not a completed or production-approved release.

## Executed

- Portable replay tests on Linux, including AddressSanitizer and UndefinedBehaviorSanitizer.
- CMake/CTest on GitHub Linux.
- Five-platform SDK builds for commit 568f691: Windows x64, macOS, iOS ARM64, Android ARM32, Android ARM64.
- Commit 235a5e4 passed all five builds and combined archive validation, including universal macOS and iOS ARM64. This predates subsequent changes.
- Package-validator tests using synthetic headers (these are parser tests, not game binaries).

Current revision's results are authoritative only when its GitHub Actions run completes.

## Not executed

No game runtime or real-device testing has occurred. No Enterprise Mode installation,
level entry, level exit, checkpoint, death, app suspension, progression protection,
performance benchmark, leak check, QOLMod interoperability or CBF replay acceptance
has been tested in the game. Compilation does not establish any of these.

## Source findings

Geode 6.1.0 commit 2c0cff17d903d2dff7e416e63a009e7cd6f9039a explicitly targets
GD 2.2091. Its modify macros emit static hook markers used by the patchless installer.
MacroShrub uses these SDK hooks, with no direct patches, executable memory allocation,
mprotect, JIT generation, raw address detours, telemetry or network requests.
The iOS artifact must still be inspected and installed through the Enterprise pipeline.

CBF source inspected at theyareonit/Click-Between-Frames commit
5c393e43e0613bd70067711c8a96792357b3724b splits PlayerObject updates and performs
additional collision and rotation work. Frame-number recording alone cannot reproduce
that behavior. Active CBF recording/playback is explicitly blocked in this build.
It is not CBF-compatible yet. Installed but soft-disabled CBF has not been tested either.

xdBot source inspected at WinterEquinox75/xdBot commit
4b5768ff3232923719347d449ef5c3deef1fc723 uses m_isTestMode around completion and
suppresses new-best presentation. Its target version differs. MacroShrub additionally
intercepts level percentage persistence, completedLevel, user coin storage, stat and
challenge increments. These guards have not been proven exhaustive: platformer bests,
editor verification, secret coins, rewards and leaderboard paths need game acceptance
and further audit. Never use this development build to test on valuable save data.

TheSillyDoggo/QOLMod's public repository contains a README and releases, not the
implementation required for a source-level hook interoperability audit.

## Outstanding functionality

CBF substep adapter; exhaustive progression protection; configurable start position/TPS; deterministic state and seed diagnostics;  trajectory simulation; desktop keybinds; video/audio rendering;
 Existing controls are implemented, but runtime behavior remains
unverified. Recovery journals flush input records while recording and recover the valid prefix on startup; portable interruption tests pass. Power-loss durability has not been tested. Checkpoint input restoration is not yet game-tested.

## Release automation

The publish workflow reuses an immutable successful build artifact. It requires real
runtime evidence in qa/acceptance.json matching that exact artifact hash and commit.
No acceptance report has been created because no runtime testing has occurred. The
workflow must fail without it; it must never be populated with invented results.
