# MacroShrub

Standalone Geode 6.1.0 / Geometry Dash 2.2091 replay mod under active development.
**Not production-ready. Do not treat successful CI as Enterprise Mode certification.**

Source includes recording/playback, native replay files with checksums and backward
reading, pause-menu management, input editing with a clickable timeline and undo/redo,
search/rename/copy/trash, native file import/export, strict input-only GDR JSON import, crash recovery journals, checkpoint input reconstruction,
recording speed controls, touch frame stepping, hitboxes and
attempt-level progression guards and completion-field restoration. These game features still require runtime testing.

**Active standalone CBF recording and playback is currently blocked.** The requested
CBF integration is unfinished. QOLMod compatibility is not verified. See
[the validation ledger](docs/VALIDATION.md) for exact limitations and unfinished scope.

## Builds

GitHub Actions builds Windows, universal macOS, iOS, Android32 and Android64. Packaging
requires every build and the portable tests to pass. The combined archive uses ordinary
ZIP compression. An additional validator checks names, metadata, CRC integrity and
binary architectures. Development artifacts are available on successful Actions runs;
there is no approved release.

For an isolated test installation, import the `.geode` through Geode's local mod
installer. iOS Enterprise installation must follow the launcher's signed installation
process; copying a dylib into the app is not a supported installation procedure.
Back up saves before any development-runtime testing. No hardware-tested install
instructions can be given until that acceptance test has actually been performed.

Open a level and pause, then choose **Macros**.

1. **Recorder → New recording:** enter a name, then resume the level. Recording starts from the beginning. Earlier takes are preserved.
2. Pause and choose **Save & stop**. The recording appears in **Library** under its name. **Name / Save copy** gives the current recording another name without replacing the original.
3. **Library:** search by name or level, filter to this level, or sort by name/date. Tap a row, then **Load & play**, and resume the level.
4. **Editor:** inspect jump/left/right inputs in separate P1/P2 lanes. Tap a marker or use Prev/Next, edit its frame/player/button/state, then Replace. Range mode selects consecutive inputs; Copy/Paste and timing shifts operate on the selected range. Input numbers start at 1. Save As creates a new named recording.
5. **Settings:** playback end behavior, hitboxes, progression protection, replay diagnostics, export, and restoring Trash. Desktop shortcuts are configured in Geode's settings for MacroShrub.

Freeze and Queue one frame work through the pause panel: queue a step, close menus, and resume. Timeline Go/Zoom navigate recorded inputs; they do not seek game physics. Native and strict input-only GDR JSON imports use the platform file picker. Imported data is validated before replacing the current draft.

Portable tests:

```sh
cmake -S . -B build -DMACROSHRUB_CORE_ONLY=ON
cmake --build build
ctest --test-dir build --output-on-failure
python tools/test_package.py
```

Game builds require `GEODE_SDK` pointing to Geode 6.1.0 and the platform toolchain.
SDK, bindings and build action revisions are pinned in the workflow. No mod-menu
dependency is required. No upstream implementation code has been copied.

Release automation is provided in `.github/workflows/release.yml`; it refuses to
publish without acceptance evidence for the exact artifact. No such evidence exists yet.

## UI update

No MacroShrub buttons or labels appear during gameplay. The pause-menu panel has Recorder, Library, Editor, and Settings. Progress-protection status stays inside the panel. Other mods retain control of their overlays.

Saved macros from earlier builds remain readable, including timestamp filenames. Select any older recording in Library and use Rename to give it a readable name. Names are checked for cross-platform filename safety; duplicate saves receive numbered suffixes. Trash is recoverable through Settings.
