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

Open a level and pause, then choose **Macros**. Record starts from the beginning and
saves existing input data first. Stop saves the recording. Play rejects a different
level ID. Saved copies receive new filenames; Trash moves files to a recovery folder.
Import/export uses the platform file picker and reports unsupported picker errors.
The editor's input indexes begin at zero; players are 1/2 and buttons 1/2/3 are
jump/left/right. Saving editor changes creates another copy.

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

MacroShrub adds no buttons or labels during gameplay. Open **Macros** from the pause
menu for **Record**, **Play**, and **Saved macros**. Stop an active recording with
**Save & stop**. File operations are under **Saved macros → Manage**; editing, speed,
frame stepping, export and diagnostics are under **Tools**. Progress protection
status is visible only inside the popup. Other mods retain control of their overlays.
