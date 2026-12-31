# Launcher UI Modernization Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Restyle the UC2 launcher (Direction A) — dark card-style home screen with a readiness checklist and big Play button, and promote Graphics settings from a popup dialog to a full-screen Activity page — with zero new dependencies and every existing behavior preserved.

**Architecture:** Framework-only Android Views, built programmatically as today. A small shared `Ui` helper supplies dp conversion, card containers, and button/section styles backed by `GradientDrawable` selectors (rounded corners read as modern cards on Android 11+). `LauncherActivity` keeps all its logic methods; only its view construction and `refresh()` presentation change. `Graphics` keeps all setting/toggle/preset/apply logic; only its container changes (`show()` dialog → `build()` returning a View) and a new `GraphicsActivity` hosts that view full-screen.

**Tech Stack:** Java 17, Android framework Views only (compileSdk 35, minSdk 30, targetSdk 30), Gradle 8.7 `assembleRelease`, NDK-built `libuc2rt.so` unchanged.

**Spec:** `docs/superpowers/specs/2026-11-09-launcher-ui-design.md`

## Global Constraints

- No new dependencies — `android/app/build.gradle` must still have no `dependencies` block (no AndroidX, no Material).
- `minSdk 30`, `compileSdk 35`, `targetSdk 30` unchanged; legacy packaging unchanged.
- Same signing configuration (debug-keystore fallback when `UC2_KEYSTORE` unset) — signer must match the v1.0.0/v1.0.1 releases.
- `fullSensor` orientation on both activities; every screen stays inside a `ScrollView`.
- All existing behavior preserved: folder picking, all-files-access flow, Play extras (`iso`, `data_dir` = folder + `/uc2-data`), diagnostics export, shader-cache clear, Graphics presets (Performance/Balanced/Quality/Ultra table over RES_SCALE, FILTER, AA, AF, SHARPEN, BLOOM, BLOOM_STRENGTH, SSAO, HALF_AO, FSR_PERCENT, DYNAMIC, FPS_LIMIT; any other KEYS change → Custom), `apply()` env vars set before SDL loads the runtime, Reset clears prefs immediately.
- No copyrighted game assets or artwork; geometric framework drawables only.
- Keep the `Graphics.java` logic diff minimal (container + styling calls only) to avoid conflicts with Astra's parallel work.

## Review Focus

- **Rotation with a setting-choice dialog open:** rotating while a per-setting AlertDialog is showing must not crash (leaked-window warnings are acceptable, a crash is not) and must not lose the chosen value.
- **Back from Graphics page:** pressing Back returns to the launcher and any setting changed on the page is already persisted (prefs written on change, as today) — no "save on exit" step may be introduced.
- **Play button disabled state:** with no ISO chosen (or no all-files access) Play is disabled; the checklist on the same card must make the missing step obvious so this doesn't read as a broken button.
- **Portrait and small screens:** rotated to portrait or on a narrow window, all content remains reachable by scrolling; nothing is clipped off-screen.
- **Reset semantics:** Reset on the Graphics page clears prefs immediately and repaints all rows to defaults, exactly as the dialog's neutral button does today.

---

### Task 1: Shared `Ui` styling helper + drawables

**Files:**
- Create: `android/app/src/main/java/com/uc2android/Ui.java`
- Create: `android/app/src/main/res/drawable/card_bg.xml`
- Create: `android/app/src/main/res/drawable/btn_primary.xml`
- Create: `android/app/src/main/res/drawable/btn_secondary.xml`
- Create: `android/app/src/main/res/drawable/btn_row.xml`
- Modify: `android/app/src/main/res/values/colors.xml`

**Interfaces:**
- Consumes: nothing.
- Produces (used by Tasks 2 and 3, exact signatures):
  - `public final class Ui`
  - `public static int dp(Context c, float v)` — density-independent pixels → px.
  - `public static LinearLayout card(Context c)` — vertical card: `card_bg` background, 20dp padding, 14dp bottom margin, MATCH_PARENT width / WRAP_CONTENT height.
  - `public static Button primaryButton(Context c, String label)` — big rounded filled button (`btn_primary`), white bold 18sp text, 56dp height.
  - `public static Button secondaryButton(Context c, String label)` — outlined button (`btn_secondary`), 52dp height.
  - `public static Button rowButton(Context c, String label)` — full-width left-aligned list row (`btn_row`), 52dp height; label set via `setText` by callers.
  - `public static TextView sectionLabel(Context c, String label)` — small caps-style grey section heading, 14sp, top padding 18dp.
  - `public static TextView body(Context c, String label)` — 16sp primary-text label for checklist rows.

- [ ] **Step 1: Add colors**

In `colors.xml` add (keep existing `ic_launcher_background` #0B2F34):
`uc2_card` #14262B, `uc2_card_stroke` #2A4A52, `uc2_primary` #2FA8A0,
`uc2_primary_pressed` #258379, `uc2_btn_bg` #1B343B, `uc2_btn_stroke` #33565F,
`uc2_text` #E8F4F2, `uc2_text_dim` #9DB8B4, `uc2_ok` #7BD88F, `uc2_warn` #FFC46B.

- [ ] **Step 2: Add drawable selectors**

`card_bg.xml`: shape rectangle, solid `@color/uc2_card`, stroke 1dp `@color/uc2_card_stroke`, corners 16dp.
`btn_primary.xml`: selector — pressed solid `@color/uc2_primary_pressed`, default solid `@color/uc2_primary`, disabled solid `@color/uc2_btn_bg`; corners 28dp (pill).
`btn_secondary.xml`: selector — pressed solid `@color/uc2_btn_stroke`, default transparent fill + 1.5dp stroke `@color/uc2_btn_stroke`, disabled stroke `@color/uc2_card_stroke`; corners 26dp.
`btn_row.xml`: selector — pressed solid `@color/uc2_btn_bg`, default transparent; corners 12dp.

- [ ] **Step 3: Write `Ui.java` with the exact signatures above**

Buttons: gravity CENTER for primary/secondary, CENTER_VERTICAL|START for rows, text sizes per Interfaces, text colors `@color/uc2_text` (primary button text white #FFFFFF). `card()` sets orientation VERTICAL. All sizes via `dp()`.

- [ ] **Step 4: Build check**

Run: `UC2_ANDROID_ABI=arm64-v8a gradle -p android assembleRelease --no-daemon -q`
(with NDK/Cargo/JAVA_HOME env from the repo journal; if `libuc2rt.so` is missing from `jniLibs`, rebuild native first per journal recipe.)
Expected: BUILD SUCCESSFUL (unused code compiles fine).

- [ ] **Step 5: Commit**

```bash
git add android/app/src/main/java/com/uc2android/Ui.java android/app/src/main/res/drawable/card_bg.xml android/app/src/main/res/drawable/btn_primary.xml android/app/src/main/res/drawable/btn_secondary.xml android/app/src/main/res/drawable/btn_row.xml android/app/src/main/res/values/colors.xml
git commit -m "Android: shared card/button styling helper for launcher UI"
```

---

### Task 2: Launcher home restyle (visual only)

**Files:**
- Modify: `android/app/src/main/java/com/uc2android/LauncherActivity.java` (view construction in `onCreate` + presentation in `refresh()` only)

**Interfaces:**
- Consumes: `Ui.card/primaryButton/secondaryButton/rowButton/body/sectionLabel/dp` (Task 1).
- Produces: nothing for later tasks.

- [ ] **Step 1: Rebuild `onCreate` view tree as cards**

Keep the outer `ScrollView` + vertical root (padding 20dp). New tree:
1. Title `TextView` (text NOT hardcoded: `"Unreal Championship 2"` + versionName below), 26sp bold, `@color/uc2_text`.
2. Version line: `"v" + versionName` read via `getPackageManager().getPackageInfo(getPackageName(),0).versionName` (catch `NameNotFoundException` → empty), 14sp `@color/uc2_text_dim`. This kills the current hardcoded `v1.0.1` string so future bumps can't drift.
3. Status card (`Ui.card`): one `body()` row per readiness item, text set by `refresh()` (Step 2).
4. Play: `Ui.primaryButton("Play")` — wired to existing `play()` click logic unchanged.
5. Secondary card with rows (`Ui.rowButton`): "Choose folder" (existing choose click), "Graphics and controls" (Task 3 replaces its handler — for this task keep `new Graphics(this).show()` so the build stays green standalone), "Export diagnostics" (existing export click), "Clear shader cache" (existing confirm dialog).
`findIso()`, `clearShaders()`, `export(Uri)`, `chooseFolder()`, `onActivityResult`, `treeToPath()`, `play()`, `appendLaunchLog()` bodies stay byte-identical.

- [ ] **Step 2: Restyle `refresh()` as a checklist**

`refresh()` keeps reading the same prefs (`folder`, `iso`, `gpu`) and the same all-files check, but writes one line per card row instead of one blob:
- `✓ Game folder: <name or "not chosen">` / `✗ …` (✗ in `@color/uc2_warn`, ✓ in `@color/uc2_ok` via `setTextColor` on the row)
- `✓ Disc image: <iso file name or "not found">`
- `✓ Graphics API: <gpu or "—">` (informational)
- `✓ All-files access granted` or `⚠ All-files access needed (grants file access)`
Store the four row `TextView`s in fields set in `onCreate`.
Also set Play enabled state: `play.setEnabled(folder != null && iso != null && Environment.isExternalStorageManager())`. The `play()` method's own guards stay as a safety net.

- [ ] **Step 3: Build + emulator smoke**

Build both ABIs per journal recipe (ninja → strip → `assembleRelease`).
Install x86_64 APK on the emulator (`adb root` first, not needed for launcher), start `com.uc2android/.LauncherActivity`.
Expected: title + version visible, status card shows ✗ rows (fresh prefs) or ✓ rows (existing prefs), Play greyed when not ready, all four rows render. Screencap and inspect.

- [ ] **Step 4: Commit**

```bash
git add android/app/src/main/java/com/uc2android/LauncherActivity.java
git commit -m "Android: card-style launcher home with readiness checklist"
```

---

### Task 3: Graphics as a full-screen page

**Files:**
- Modify: `android/app/src/main/java/com/uc2android/Graphics.java`
- Create: `android/app/src/main/java/com/uc2android/GraphicsActivity.java`
- Modify: `android/app/src/main/java/com/uc2android/LauncherActivity.java` (one handler line)
- Modify: `android/app/src/main/AndroidManifest.xml`

**Interfaces:**
- Consumes: `Ui` helpers (Task 1); `Graphics` constructor/`apply()`/`enabled()` unchanged.
- Produces: `public View Graphics.build()` — the full settings ScrollView, replacing `show()`. `GraphicsActivity` hosts it.

- [ ] **Step 1: Find all `Graphics` call sites before touching anything**

Run: `grep -rn "new Graphics" android/app/src/main/java`
Expected: launcher handler + the `apply()` call site (must stay exactly as-is). Note both; only the launcher handler changes in Step 4.

- [ ] **Step 2: Convert `Graphics.show()` → `Graphics.build()`**

Rename `show()` to `build()`, change return type to `View`, drop the `AlertDialog` construction (title/Done/Reset buttons move to the Activity in Step 3). The method returns the same `ScrollView` it builds today. Inside, swap plain `Button` creation for `Ui.rowButton` in `setting()` and `Ui.sectionLabel` in `section()`; `describe()`, `toggle()`, `refresh()`, preset logic, and `apply()` are untouched. Per-setting choice `AlertDialog`s stay exactly as they are.

- [ ] **Step 3: Create `GraphicsActivity`**

`public class GraphicsActivity extends Activity`. `onCreate`: root vertical `LinearLayout` (dark background `@color/uc2_card` detached — use window background #0B2F34 to match launcher feel; simplest: set root background to `android.R.color.background_dark` is wrong theme — instead add no background and rely on theme; the panel cards carry the look). Header row: title `TextView` "Graphics & controls" (20sp bold) + `Ui.primaryButton("Done")` (weight 0, width wrap — set `LayoutParams` width WRAP_CONTENT, minWidth 110dp) calling `finish()`. Below: `new Graphics(this).build()` with weight 1. Bottom row: `Ui.secondaryButton("Reset settings")` — click clears the same `graphics-<MODEL>` prefs file immediately (same `p.edit().clear().apply()` as today's neutral button) then calls the panel's `refresh()`; to reach `refresh()` from the Activity, store the `Graphics` instance in a field and call a new package-private `refreshPanel()` that delegates to the existing `refresh()`.

- [ ] **Step 4: Wire it up**

Manifest: add
```xml
<activity android:name=".GraphicsActivity" android:exported="false" android:screenOrientation="fullSensor" />
```
Launcher: replace `new Graphics(this).show()` handler body with
`startActivity(new Intent(LauncherActivity.this, GraphicsActivity.class));`

- [ ] **Step 5: Build + emulator test**

Expected checks:
1. Tap "Graphics and controls" → full-screen page, header + all four sections render.
2. Change a preset (e.g. Ultra) → rows repaint; Back → launcher; reopen Graphics → preset persisted.
3. Open any setting's choice dialog, rotate emulator → no crash (Review Focus #1).
4. Tap Reset → prefs cleared, rows back to defaults without leaving the page.
5. Rotate page portrait↔landscape → scroll position content reachable, no clipped rows.
Screencap each state and inspect.

- [ ] **Step 6: Commit**

```bash
git add android/app/src/main/java/com/uc2android/Graphics.java android/app/src/main/java/com/uc2android/GraphicsActivity.java android/app/src/main/java/com/uc2android/LauncherActivity.java android/app/src/main/AndroidManifest.xml
git commit -m "Android: Graphics settings as full-screen page instead of dialog"
```

---

### Task 4: Release v1.0.2

**Files:**
- Modify: `android/app/build.gradle` (versionCode 2 → 3, versionName "1.0.1" → "1.0.2")

**Interfaces:**
- Consumes: Tasks 1–3. Produces: published release.

- [ ] **Step 1: Bump version**

Edit only the two version lines in `build.gradle`. (Launcher title reads versionName dynamically since Task 2 — no second edit site.)

- [ ] **Step 2: Build both ABIs + copy share APK**

Per journal recipe. Arm64 APK → `$HOME/uc2-apk-final-arm64/uc2-android.apk` and `/mnt/hdd4/files/opencode/recomp-android/uc2-android.apk` (chmod a+rw). Verify signer unchanged: `apksigner verify --print-certs` SHA-256 still starts `180ccd51`, ends `d10`.

- [ ] **Step 3: Emulator smoke of the release build**

Install x86_64 release APK, launch launcher, start game once (ISO already on emulator at `/storage/emulated/0/xbox-files/UC2.iso`; `adb root` trick for GameActivity if needed), confirm title screen. Then **power the emulator down**: `adb emu kill`, verify `adb devices` is empty.

- [ ] **Step 4: Push source + publish release**

Push main to GitHub (worktree/fast-forward method from journal — never force-push the rewritten local history). Create release:
`gh release create v1.0.2 --repo soltros/uc2-android` with assets `uc2-android.apk` (arm64) + `recompa.json` (unchanged schema; description tweak optional).
Append a milestone entry to `/mnt/hdd4/files/opencode/recomp-android/journal.md`.

- [ ] **Step 5: Hand to user for tablet test**

Tell user: new APK in `OpenCode Files/recomp-android/uc2-android.apk` and at the v1.0.2 release; test rotation (launcher + settings page), preset change persistence, and a normal play session. Recompa catalog pickup may lag a few hours.

- [ ] **Step 6: Commit**

```bash
git add android/app/build.gradle /mnt/hdd4/files/opencode/recomp-android/journal.md
git commit -m "Android: release v1.0.2 — modernized launcher UI"
```
(journal.md lives outside the repo — commit it only if it is tracked; otherwise just leave the appended entry.)

---

## Self-review notes

- **Spec coverage:** card home ✓ (Task 2), checklist ✓ (Task 2 Step 2), big Play ✓, settings full-screen ✓ (Task 3), zero-dep ✓ (Global Constraints + Task 1), behavior preservation ✓ (per-task "untouched" lists), rotation ✓ (Task 3 Step 5 checks), release/Recompa ✓ (Task 4).
- **Untested-by-design:** per-setting choice dialogs and preset tables are code-identical to today; covered indirectly by Task 3 Step 5 checks 2–3.
