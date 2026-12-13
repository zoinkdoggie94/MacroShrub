# v0.1.0-alpha.8 — reliability and usability

- Defer library scanning until needed, cache unchanged macro metadata, and incrementally display rows.
- Reduce initial recording allocations and eliminate no-op undo snapshots.
- Preserve the previous recovery journal until a replacement opens; recover recordings without replacing the active draft and remove empty journals.
- Clear stale diagnostics on new takes, loading and saving edits; display errors directly in the manager.
- Preserve finite position samples, refresh selected input after undo/redo, and validate imported names before replacing a draft.
- Simplify recorder status and refine the selected-macro panel.

# v0.1.0-alpha.7

- Native iOS screen capture with game audio and MP4 export through ReplayKit and AVFoundation; microphone disabled.
- Simplified recorder: contextual primary action, clearer file and library labels, and fewer inactive buttons.
- Video status and file export reflect the native recording lifecycle. Other platforms retain the silent AVI fallback.

# v0.1.0-alpha.6

- Fix drag editor narrowing error on all compilers.
- Capture actual gameplay frames into a silent, portable 30 FPS AVI file, with bounded storage and automatic finalization.
- Add optional read-only live movement extrapolation and dedicated showcase controls.

# v0.1.0-alpha.5

- Drag input markers in the editor, retain zoom, and splice a matching take's selected interval with boundary checks and undo.
- Branch active synchronized playback into a new named recording without overwriting the original.
- Preview recorded positions and export an animated GIF of the sampled trajectory.
- Refine the recorder status panel and button styling; prevent duplicate pause-menu injection.
- Add optional stop-on-desync behavior and CBF compatibility information.

# v0.1.0-alpha.4

- Star recordings and filter the library to favorites; remember search, filters, selection and scroll position.
- Improve recording/playback transitions, preserve drafts on recording-capacity exhaustion, and retain protection after playback ends.
- Add a timeline ruler and input-frame playhead with centered zoom; preserve unsaved drafts before saving editor copies.
- Display the first detected timing or position divergence in diagnostics.

# v0.1.0-alpha.3

- Named recording workflow and searchable, scrollable macro library with metadata, level filter, sorting, rename/copy/export, and recoverable Trash.
- Compact Recorder/Library/Editor/Settings navigation with active macro and draft state.
- Six input lanes with visible holds, timeline zoom/navigation, range copy/paste and shifts, undo/redo, named Save As, and unsaved-change protection.
- Preserve old files, prevent overwrite, skip redundant saves, and validate cross-platform names.
- Clear stale diagnostic probes on recording restart or input editing; restore checkpoint playback end state.

# 0.1.0-alpha.2 — UI cleanup

Removed in-level overlays. Added a focused home menu and separate library, file-management and tools pages. Bundled a minimal dark rounded UI theme. Existing recordings and progress protection are preserved.

# 0.1.0-alpha.1 — unreleased

Development implementation of replay storage, controls, management, editing and
progression interception. No production release and no runtime compatibility claims.
See docs/VALIDATION.md for completed checks and remaining work.
