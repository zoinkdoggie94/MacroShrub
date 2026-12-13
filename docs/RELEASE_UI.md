MacroShrub alpha.8 — reliability and usability

- Defer library scanning until needed, cache unchanged macro metadata, and incrementally display rows.
- Reduce initial recording allocations and eliminate no-op undo snapshots.
- Preserve the previous recovery journal until a replacement opens; recover recordings without replacing the active draft and remove empty journals.
- Clear stale diagnostics on new takes, loading and saving edits; display errors directly in the manager.
- Preserve finite position samples, refresh selected input after undo/redo, and validate imported names before replacing a draft.
- Simplify recorder status and refine the selected-macro panel.


Native iOS MP4/audio and gameplay behavior still require device verification; active CBF remains deferred. This alpha is not a stable release.
