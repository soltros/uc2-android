# Launcher UI Modernization — Design (Direction A)

**Status:** Approved direction (2026-12-31). Implementation plan:
`docs/superpowers/plans/2026-11-09-launcher-ui.md`.

**Why:** The launcher and settings screens still render with stock Android
widgets on a plain background — they look a decade old next to the game
itself, and every user meets them first.

**Chosen approach (A, hybrid):**
- **Home screen:** clean dark cards — title card with a readiness checklist
  (folder / ISO / GPU / all-files access), one big rounded Play button,
  then plain rows for Choose folder, Graphics and controls, Export
  diagnostics, Clear shader cache.
- **Settings:** the existing Graphics dialog becomes a **full-screen
  Activity page** (not a two-pane layout — two-pane is the riskiest option
  under `fullSensor` rotation for a rarely-visited screen).

**Constraints:**
- Zero new dependencies. `android/app/build.gradle` currently has no
  `dependencies` block at all; styling uses framework drawables
  (rounded-corner `GradientDrawable` selectors rendered on modern phones
  look like Material cards) — no AndroidX/Material3 migration.
- All behavior preserved: folder picking, all-files-access flow, Play
  intent extras (`iso`, `data_dir`), diagnostics export, shader-cache
  clear, and every Graphics preset/toggle rule (any non-preset change →
  Custom; `apply()` env vars before SDL loads the runtime).
- `fullSensor` orientation kept on both activities; layouts remain
  ScrollView-based and rotation-safe (state lives in prefs, rebuilt in
  `onResume`).
- Same signing key (debug fallback) so Recompa updates stay clean.

**Non-goals:** no new settings, no icons/artwork beyond simple geometric
drawables already in-tree, no two-pane tablet layout, no Material library.
