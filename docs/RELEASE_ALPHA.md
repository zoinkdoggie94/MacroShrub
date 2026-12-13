Installable alpha build for Geometry Dash 2.2091 and Geode 6.1.0.

**This is not a production-ready or feature-complete release. Active standalone CBF recording and playback are blocked.** It does not yet meet the requested CBF-enabled setup.

### Download and installation
Download `zoinkdoggie94.macroshrub.geode` below and import it through Geode's local mod installer. For iOS Enterprise Mode, use the launcher's signed mod-installation process. Do not copy the dylib directly into the app. Open a level, pause, and select **Macros**.

The package contains Windows x64, universal macOS (Intel and ARM64), Android ARM32 and ARM64, and an actual iOS ARM64 dylib. It uses conventional ZIP compression. SHA256SUMS.txt identifies the exact package.

### Included implementation
Recording/playback controls; native checksummed replays; macro search, rename, duplicate and reversible deletion; native import/export and restricted input-only GDR JSON import; input timeline and range editing with undo/redo; recovery journals; checkpoint input restoration; speed controls and frame stepping; configurable desktop shortcuts and touch controls; hitboxes; playback-end policies; input timing and sampled-position diagnostics; progression interception and persistence-field restoration.

### Validation and known limitations
All five platform builds, portable tests and package checks passed for commit `bf25a68df013c51e667fdd0bafc3e5c7d8775e5e`:
https://github.com/zoinkdoggie94/MacroShrub/actions/runs/49056449210

The actual packaged iOS dylib passed static checks for architecture, load-command structure, writable executable segments, selected direct memory-patching imports, and Geode static hook markers. These checks do not certify Enterprise runtime behavior.

No Geometry Dash runtime or real-device tests were performed. Enterprise Mode, QOLMod interoperability, exhaustive Safe Mode progression protection, replay determinism and performance remain unverified. Back up game saves before testing; progression protection must not be assumed complete.

Still unavailable: CBF subframe replay, configurable start-position/TPS adapters, full deterministic state/seed diagnostics, trajectory simulation and video/audio rendering. Existing position diagnostics are not proof of deterministic playback.

Published at the repository owner's explicit request to make the available build downloadable despite missing device verification. No runtime acceptance evidence has been fabricated, and the production acceptance workflow has not been marked passed.
