MacroShrub alpha.11 — everyday macro update

- Main screen follows the approved compact design: selected macro, Record / Play, status, and Edit / Video / Tools / Settings.
- Sans-serif label rendering with bitmap fallback, fewer redundant controls, simplified editor with advanced tools under More.
- Quick Record with level/take naming, smart draft autosave, preserved original macro copies, recovery notices, last-used per-level macro selection and recent sorting.
- Input isolation (configurable), retry, repeat playback, recording/playback indicator, optional pause shortcuts, speed-linked audio pitch, diagnostic editor jump.
- Auto Macro (experimental): bounded live-game evolutionary search for classic normal levels. Runs protected test attempts, tries up to 100 candidates and mutates the best surviving prefix. Saves only after a real completion. No guarantee of success; no platformer or practice support.
- Input-only 240 TPS GDR JSON, GDR2 and uncompressed vanilla TTR3 import detection. Reject unsupported custom corrections, subframe timing and compressed TTR3 instead of silently damaging macros.
- Timing compatibility temporarily disables CBS/CBF input processing for whole-frame sessions and restores previous settings. True substep CBS/CBF replay remains unsupported.
- Added portable regression tests for search limits and input-only format validation.

Requires real-device QA, especially on iOS for font rendering, touch handling, audio, native export, reset/checkpoint timing and Auto Macro. Compilation tests do not prove in-game correctness.
