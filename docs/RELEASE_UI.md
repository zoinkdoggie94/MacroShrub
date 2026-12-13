UI cleanup for MacroShrub. Same replay format and recording/playback implementation as alpha.1.

- Removed MacroShrub's in-level Step button and Protected attempt text entirely, including for existing installations.
- Simplified the main menu to Record, Play, Saved macros and Tools. While assistance is running, a single Stop action replaces Record/Play.
- Moved file operations into Saved macros → Manage, and diagnostics into Tools.
- Replaced the bright green button wall with restrained dark buttons and smaller typography.
- Kept progress protection intact; its status is shown in the pause-menu popup only.
- Frame stepping remains available under Tools, without an always-visible gameplay control.

Download `zoinkdoggie94.macroshrub.geode` and install it through Geode. On Enterprise iOS, follow the same signed installation process used for alpha.1.

The user reported that alpha.1 records successfully on their device and supplied UI screenshots. This release's UI has been source-reviewed and compiled; it has not been visually tested in the game by the developer. Existing CBF and runtime-validation limitations remain; see README.md. Labels belonging to other installed mods are not modified.
