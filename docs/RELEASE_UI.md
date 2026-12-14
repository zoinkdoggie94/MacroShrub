MacroShrub alpha.12 — restart and visual cleanup hotfix

- Fix Auto Macro being cancelled by normal-mode checkpoint callbacks during full restarts.
- Preserve nested reset/input-injection state and schedule retry after confirmed deaths even if the game's normal auto retry is disabled.
- Keep real practice mode unsupported. Auto Macro remains protected and limited to 100 attempts.
- Clear MacroShrub live trajectory preview and hitboxes on startup, stop and level exit/entry. They must be explicitly enabled again for a new level.
- Clear stale session errors and end-of-playback flags.
- Regression tests cover checkpoint classification and automatic retry conditions.

Physical iOS testing remains required. The UI layout and replay format are unchanged.
