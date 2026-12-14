MacroShrub alpha.9 — interface repair and simplification

- Rebuilt Home, Macros, Tools and Settings; no new replay engine changes.
- Fixed overflowing library rows by replacing the broken scrolling container with bounded pages of three recordings.
- Select a recording to see Play, Load, Edit and Manage actions. Old numeric names are shown with a readable level label.
- Safe Mode explicitly offers Auto, On and Off. Off applies after a full level restart; existing protected attempts stay protected, and the game's own Test Mode is independent.
- Secret Mode hides the pause button and enables five quick taps in the right quarter of the pause screen. Turn it off in Geode settings if needed.
- Native iOS document picker exports actual completed video, macro and GIF files rather than the Geode temp.file placeholder.
- Added automated safety-policy, gesture and pagination regression checks.

This is an alpha; physical iPad testing is still needed for the new gesture, layout and export picker.
