# Code review, phase 6: UI, widgets, build and CI

Reviewed, at commit `ebc6807` (branch `v2.1.10`):

- **Widgets:** the user-facing widget code of both modules (`OrestesOneWidget.cpp`, `PyladesWidget.cpp`)
  and the shared UI code (`MapModuleBase.hpp`, `ui/`, `components/`, `components.hpp`,
  `RSBATechModulesWidget.hpp`). Earlier phases covered their threading, library and memory aspects.
- **Assets:** the panel and font files the code loads.
- **Build:** the plugin build and `make dist` package.
- **Metadata:** `plugin.json` and the release metadata.
- **CI:** the GitHub Actions workflow (`.github/workflows/build-plugin.yml`) and its recent runs.

The `electra-one/` folder is not part of this phase; phase 7 below covers it.

Nothing in `src/` or the workflow was changed. This document reports findings and suggests fixes; it does
not apply them.

## Summary

| # | Area | Finding | Effect | Evidence |
| --- | --- | --- | --- | --- |
| U1 | UI | The "Clear first" learn hotkey is Rack's "duplicate with cables" hotkey, and the module doesn't block it | Pressing it also duplicates the module | Code path traced; check in Rack |
| C1 | CI | The release job has never run with the current action versions, and the artifact actions are on two major versions | The first tagged release may fail to publish | Workflow and run history |
| C2 | CI | The build container, third-party actions and token permissions are not pinned | Released binaries depend on unpinned third-party images and actions | Workflow |
| U2 | UI | Pylades resolves its host name on the UI thread, and also while a patch loads; the host field allows only 15 characters | UI or engine stall on a slow lookup; host names longer than 15 characters can't be entered | Code path traced |
| M | Metadata | `authorEmail` in `plugin.json` looks misspelt (`rbatechnology`) | Wrong contact address in the VCV Library | Manifest |
| U3 | UI | Theme 2 ("bright") has no panels | A hand-edited patch or settings file gets a missing panel | Code path traced |
| B1 | Build | Three compiler warnings in our code, on every platform | None; noise that hides new warnings | Local and CI builds |
| U4 | UI | Minor UI issues | Minor | Code path traced |

**Already correct:**
- The plugin builds without errors locally (macOS arm64) and in CI (Windows, Linux, both Macs as of
  2026-10-11).
- Every asset the code loads for the themes it offers exists.
- `plugin.json` is valid, with tags Rack recognises.
- The versions in `plugin.json`, the README badge and `CHANGELOG.md` agree.
- `make dist` packages only `plugin.dylib`, `plugin.json`, `LICENSE`, `res/` and `presets/`.
- The release job checks that the tag matches `plugin.json`.

New tests in `tests/test_assets.cpp` guard all of these, so a future change that breaks one fails
`make test`.

## Widgets and UI

### What is already correct

- **Module browser (`module == NULL`).** Rack builds each widget without a module for the browser preview.
  Every `step()`, `draw()` and event handler that reads module state checks for that:
  - `MapModuleChoice` and `MapModuleDisplay`
  - `MemDisplay`
  - the main widgets' `step()`
  - the overlay provider, which is registered only with a module

  `ThemedModuleWidget` loads the light and dark panels for the preview, and both exist. Two handlers
  in `OrestesOneWidget::onHoverKey()`, Escape and Space, use the module without a check. Preview widgets
  don't receive keyboard events, so these are only fragile, not a bug.
- **Learn and apply.** These follow MIDI-CAT: `onDeselect` checks that the dragged widget belongs to
  another module before learning or applying.
- **Text fields.** Slot labels and page labels change only on Enter. Page labels are cut to 20 bytes.

### U1. The "Clear first" learn hotkey is also Rack's "duplicate with cables"

**Where.** `OrestesOneWidget::onHoverKey()` ([OrestesOneWidget.cpp:916-961](../../src/OrestesOneWidget.cpp#L916-L961)),
and the same code in `PyladesWidget.cpp`. Ctrl+Shift+D (Cmd+Shift+D on a Mac) starts
`LEARN_MODE::BIND_CLEAR`, and the menu advertises it. The handler doesn't consume the event, and passes it
on to `ThemedModuleWidget::onHoverKey()` and then `ModuleWidget::onHoverKey()`.

**Problem.** In Rack 2, Ctrl+Shift+D over a module means "duplicate with cables". `ThemedModuleWidget`
can block that, and it checks exactly these keys (`disableDuplicateAction`,
[ThemedModuleWidget.hpp:135-146](../../src/ui/ThemedModuleWidget.hpp#L135-L146)). Neither module sets
`disableDuplicateAction`, though, so Rack also duplicates the module. Shift+D and Alt+Shift+D don't
collide.

**Evidence.** Traced from the code. It needs a check in Rack: hover over Orestes-One, press Ctrl+Shift+D,
and see whether a second module appears.

**Suggested fix.** Consume the event after `enableLearn(…)` (`e.consume(this); return;`), or choose a key
that Rack doesn't use. A duplicate made by accident also starts a second module on the same library (P5)
and, for Pylades, on the same port.

### U2. Pylades resolves its host name on the UI thread and during patch load

**Where.** `senderPower()` calls `OscSender::start()`, which builds `IpEndpointName(host, port)`, and
oscpack resolves the name with a blocking `gethostbyname()` call. This is called from:
- the widget's `step()`, when the send button is pressed (UI thread);
- `dataFromJson()` ([Pylades.cpp:1809-1810](../../src/Pylades.cpp#L1809-L1810)), which Rack runs under
  the engine's exclusive lock when loading a preset or undoing (phase 1).

**Problem.** A host name such as `studio-ipad.local` needs an mDNS lookup. That can take seconds when the
device is asleep or away. Meanwhile Rack's UI freezes, and in the `dataFromJson()` case so does the
audio engine. An IP address resolves at once.

Also, the host field allows only 15 characters (`ip->maxTextLength = 15`,
[PyladesWidget.cpp:216](../../src/PyladesWidget.cpp#L216)): enough for `255.255.255.255`, but not for most
host names. The code accepts host names; the field just stops the user typing them.

**Suggested fix.**
- Resolve the name off the UI and engine threads: start the sender from a worker, or resolve once and
  keep the address.
- In `dataFromJson()`, only record the settings, and start the sockets from the widget's next `step()`.
- Raise or remove the length limit.

### U3. Theme 2 ("bright") has no panels

`ThemedModuleWidget::panel()` maps theme 2 to `res/bright/<name>.svg`
([ThemedModuleWidget.hpp:121-131](../../src/ui/ThemedModuleWidget.hpp#L121-L131)). There is no
`res/bright/` in the repository, and no version has ever shipped one. The theme menu offers only Light and
Dark, so theme 2 comes only from a hand-edited patch (`"panelTheme": 2`) or settings file, or a future
change. Rack then fails to load the SVG and the panel is blank.

**Suggested fix.** Remove case 2, so that any value other than 1 falls back to the light panel.

### U4. Minor UI issues

- **Log noise.** Orestes-One logs `INFO` lines when its widget is created, destroyed or removed
  ([OrestesOneWidget.cpp:245, 295-303](../../src/OrestesOneWidget.cpp#L245)), and from `MemDisplay`. The
  module browser creates and destroys widgets for its previews, so this adds lines to `log.txt` while
  browsing. Pylades doesn't do this (phase 4).
- **Page labels.** These are cut to 20 **bytes**, which can split a multi-byte character. Orestes-One strips
  non-ASCII bytes before sending to the E1 (`stripUnicode`). For Pylades, check what TouchOSC does with
  invalid UTF-8; that path was not traced.
- **Label undo.** Slot-label and page-label edits create no undo entry, unlike library changes, which push `history::ModuleChange`.
  MIDI-CAT behaves the same.
- **Page labels in Lua.** A page label typed with a `"` or `\` breaks the Lua command sent to the E1
  (phase 3 R3). These text fields are where such labels are typed.

## Build

### What is already correct

- **Local build** (macOS arm64, Rack SDK 2.6.6, the plugin's own Makefile flags): builds without errors.
- **`make dist`:** a 368 KB `.vcvplugin` with `plugin.dylib`, `plugin.json`, `LICENSE`, `res/` and
  `presets/`. `tests/`, `docs/`, `.github/` and `electra-one/` are not packaged. (A local `make dist`
  also picks up untracked `.DS_Store` files. Releases are built from a clean CI checkout, so they don't
  contain them.)
- **Assets:** every asset loaded for the offered themes and the module browser exists:
  - `res/OrestesOne.svg`, `res/Pylades.svg`
  - `res/dark/…`
  - `res/components/Screw.svg`
  - `res/fonts/RobotoMono-Medium.ttf`

  The `*Text.svg` files in `res/dark/` aren't loaded by any code. They look like artwork sources.
  `OrestesOneText.svg` is git-ignored on purpose; `PyladesText.svg` is tracked.
- **CI** builds all four platforms. The last complete run, 2026-10-11, passed on Windows, Linux and both
  Macs.

### B1. Compiler warnings in our code

All of them are harmless, but because they appear in every build, a new warning is easy to miss.

| Warning | Where | What it is |
| --- | --- | --- |
| `-Wmisleading-indentation` | [OrestesOne.cpp:1707](../../src/OrestesOne.cpp#L1707), [Pylades.cpp:1584](../../src/Pylades.cpp#L1584) | Mixed tabs and spaces in `isModuleAutomappable()`; the code is correct |
| `-Wtype-limits` (GCC: Linux, Windows) | [OrestesOne.cpp:38](../../src/OrestesOne.cpp#L38) | `c >= 0` on an `unsigned char` is always true, in `invalidASCIIChar()` |
| `-Wnonnull` (clang: macOS) | [PyladesWidget.cpp:314](../../src/PyladesWidget.cpp#L314) | `module ? module->ip : NULL` inside `if (module)`; the `NULL` branch can't run, but if it did it would build a `std::string` from `NULL` |

The macOS build also prints "The selected platform is no longer supported by libc++". That comes from the
Rack SDK's minimum macOS version setting with a current Xcode, not from this plugin.

### Unused code

These were noted in phases 4 and 5:
- **`OrestesPort`** in `components.hpp` loads `res/components/Port.svg`, which doesn't exist. Nothing uses
  it, so this is harmless, but it is dead code that would fail if used.
- **`OscController`** and **`MapModuleBase` / `CVMapModuleBase`.** `OscController.cpp` is still compiled
  into the plugin.

## Manifest and release metadata

- **`plugin.json`** parses. Its slug is `RSBATechModules`, and its two models (`OrestesOne`, `Pylades`)
  match `createModel<>()`. Every tag is one Rack recognises (`rack::tag::findId`).
- **Versions agree:** `plugin.json` `2.1.10`, the README badge `2.1.10`, and the newest `CHANGELOG.md`
  heading `2.1.10 Unreleased`.
- **`authorEmail` looks misspelt.** It is `rsmith@rbatechnology.co.uk`, while the domain elsewhere in the
  project is `rsbatechnology`. The VCV Library shows this address. Please confirm which is correct.

## CI workflow

### C1. The release job has never run with the current action versions

**Where.** Commit `6a61de7` (2026-10-11) moved the workflow to `checkout@v6`, `cache@v5`,
`upload-artifact@v7` (Mac) and `download-artifact@v7` (publish). The Windows and Linux job still uses
`upload-artifact@v4`, which GitHub warns about: "Node.js 20 is deprecated … actions/upload-artifact@v4".
The last release, `v2.1.9`, was on 2025-08-22, before the change.

**Problem.** The publish job only runs on a `v*` tag. It downloads every artifact with
`download-artifact@v7`: two uploaded by v4 and two by v7. Both versions use the same artifact service, so
this should work, but nothing has ever run it. The first time will be the `v2.1.10` release.

**Also:** the most recent push (2026-12-22) has both Mac jobs cancelled at start, so the current commit has
no Mac CI result.

**Suggested fix.**
1. Move the Windows/Linux job to `upload-artifact@v7`.
2. Before tagging `v2.1.10`, run the publish path once: push a throwaway tag such as `v0.0.0-test` to a
   fork, or add a `workflow_dispatch` dry run. The tag check will fail on purpose, but everything up to
   it gets exercised; or test the steps separately.
3. Re-run the cancelled Mac jobs.

### C2. Unpinned build image, actions and permissions

- **Build container.** Windows and Linux binaries are built in `ghcr.io/bloodbat/rack-plugin-toolchain-win-linux`.
  That is a third-party image with no tag or digest, so `latest` is used. Whatever that image contains at
  build time ends up in the released plugin.
- **Third-party actions** are pinned by tag only: `FranzDiebold/github-env-vars-action@v2`,
  `softprops/action-gh-release@v2`, `svenstaro/upload-release-action@v2`. A moved tag changes what runs in
  the job that holds the release token.
- **Permissions.** The workflow has no `permissions:` block, so the token gets the repository's default
  permissions on every job, including pull-request builds.

**Suggested fix.**
- Pin the image by digest (`image: ghcr.io/…@sha256:…`) and the third-party actions by commit SHA. Update
  them on purpose; Dependabot can do this.
- Add `permissions: contents: read` at the top, and `contents: write` on the publish job only.

### Other CI notes

- **Version stamp.** The version job stores the rewritten `plugin.json` in the Actions cache, and each
  build job restores it. If that cache restore misses, which the jobs don't check, a build silently uses
  the plain `2.1.10` and looks like a release build. This only affects development builds.
- **Duplicate runs.** The workflow runs on both `push` and `pull_request`, so every push to a PR branch
  builds twice (visible in the run list). That costs runner time but does no harm.
- **Tests.** CI doesn't run `make test`. That was the agreed scope for this review. A macOS job running
  `make test` would now protect the 86 passing tests, and the known-bug markers, on every push.

## Summary of the whole review (phases 1–6)

| Phase | Report | Findings | Tests added |
| --- | --- | --- | --- |
| 1 Threading | `phase1-threading.md` | T1–T9 | TSan stress tests |
| 2 Saving and loading | `phase2-persistence.md` | P1–P10 | Persistence tests, both modules |
| 3 Controller protocols | `phase3-protocol.md` | R1–R8 | Protocol tests, both modules |
| 4 Parity | `phase4-parity.md` | Q1–Q5, plus a refactoring proposal | Parity tests |
| 5 Memory | `phase5-memory.md` | M1–M6 | Memory tests, `asan` and `leaks` targets |
| 6 UI, build, CI | this file | U1–U4, B1, C1–C2, manifest | Asset and manifest tests |

`make test` at the end of phase 6: 86 passed, 38 known bugs, 0 failed.

### Most important findings

1. **Users' own mappings can be lost or corrupted.**
   - P3: the factory library is written over the user's library.
   - P2: a file with no mappings is accepted as the library, and later overwritten.
   - M3: "Add module to library" saves other modules' mappings into the chosen module's entry.
   - P9: library files are rewritten in place, and write errors go unnoticed.
2. **Pylades can be crashed, or its memory written, from the network.**
   - R5: the incoming NRPN is not range-checked.
   - R6: incoming OSC arguments are not checked.
   - Q3: the receiver can start without the user turning it on.
3. **Crashes from threading.**
   - T4, T5: OSC sockets deleted while in use.
   - T1, T7: the engine thread reads UI and library state.
   - T8: unmapping a slot while its knob moves.
4. **Crashes from bad input.**
   - P1, P7: malformed patches and library files.
   - R1, R2: short or malformed SysEx.
5. **Leaks.**
   - M1: the whole library, each time a module is destroyed.
   - R4: every control update sent to the E1.

### Suggested order of work

1. **One-line fixes, each with a test that turns green:**
   - Q1, Q3: initialise `scrollToModule`, `receiving` and `sending`.
   - M3: the `&&` in `expMemSave()`.
   - M2: free the unused `MemModule`.
   - M1: `resetMap()` in the destructor.
   - R4: free the JSON in `sendE1ControlUpdate()`.
   - R5: range-check the incoming NRPN.
   - P6: `<` vs `<=` for NRPN 299.
   - U1: consume the hotkey.
2. **Data safety:** P3, P2, P9, then P4 and P5.
3. **Input hardening:** P1, P7, R1, R2, R6, R3.
4. **Threading:** T4, T5, T1, T7, T8, T9, T3, T6, T2, U2.
5. **CI before the next release:** C1, C2, and the `authorEmail`.
6. **Decide the parity drift** (Q2/R7, Q4), then the shared-code refactoring proposed in phase 4. It turns
   many of the fixes above into one change instead of two.

Each `KNOWN_BUG` test marks the fix it waits for. When a fix lands, the test starts passing and the run
fails until the marker is changed to `TEST`. That is the check that the fix works.

## Planned next: phase 7, the Electra One preset

The preset is now in `electra-one/` (`main.lua`, about 1,300 lines; `preset.json`; `data.json`;
`overrides.json`). Its `CLAUDE.md` says the Electra One desktop app watches that folder, and that writing
`.electra/request.json` pushes changes to the controller. A review therefore only **reads** the folder: no
request files, no edits.

Phase 7 will do the checks that phase 3 deferred:
1. Every SysEx message the preset sends has the lengths `parseE1SysEx()` expects (R1, R2).
2. How its Lua handles a command that fails to parse (R3).
3. Its version check accepts `2.1.10-<git rev>`.
4. It uses the same 14-bit range as the plugin (compare R7).

It will also review the preset's own code and layout against the firmware-generated reference in
`electra-one/.electra/reference/`. That reference is to be read before judging any Lua or preset JSON.

## Reproducing

```sh
RACK_DIR=~/Projects/Rack-SDK make test        # includes tests/test_assets.cpp
RACK_DIR=~/Projects/Rack-SDK make              # plugin build: see the warnings in B1
RACK_DIR=~/Projects/Rack-SDK make dist         # package contents
gh run list --limit 10                         # CI history
```
