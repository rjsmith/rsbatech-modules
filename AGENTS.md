# AGENTS.md

Guidance for coding agents working in this repository.

## What this is

`RSBATechModules` is a [VCV Rack 2](https://vcvrack.com/) plugin, written in C++. It has two modules
that map rack module parameters to external controllers, with feedback in both directions:

| Module | Controller | Transport | Main sources |
|---|---|---|---|
| **Orestes-One** (`OrestesOne`) | Electra One | MIDI NRPN (14-bit) plus SysEx that runs Lua on the E1 | `src/OrestesOne.hpp`, `src/orestes/` (E1Link, E1Decoder), `src/OrestesOneWidget.{hpp,cpp}`; shared: `src/mapping/` |
| **Pylades** (`Pylades`) | TouchOSC | OSC over UDP (bundled `oscpack`) | `src/Pylades.hpp`, `src/pylades/` (OscLink, OscDecoder), `src/PyladesWidget.{hpp,cpp}`, `src/osc/` |

Most of the code comes from stoermelder's MIDI-CAT (PackOne) and from Oscelot. Keep that lineage in
mind: when you fix or port something, check whether upstream already solved it the same way.

## Layout

- `src/MapModuleBase.hpp` and `src/digital/ScaledMapParam.hpp` are ported from PackOne.
- `src/osc/oscpack/`: third-party oscpack, patched to build on macOS arm64. Change it only when you must.
- `res/`: panel SVGs (`dark/`, `bright/` themes), components and fonts. Licensed CC BY-NC-ND 4.0, unlike the GPL code.
- `presets/`: module mapping libraries (see below). The whole folder ships in the plugin.
- `touchosc/Pylades vX.Y.Z.tosc`: the TouchOSC layout that goes with Pylades.
- `electra-one/`: the Electra One preset (`main.lua`, `preset.json`, `data.json`, `overrides.json`), copied from the controller. The Electra One desktop app watches this folder and can push it to the controller: read and follow `electra-one/CLAUDE.md` before changing anything in it. Its `.electra/` working folder (reference files, journal, baseline) is git-ignored.
- `build/`, `dist/`, `dep/`, `plugin.dylib`: build outputs, git-ignored. Never edit or commit them.

### Orestes-One and Pylades run in parallel

The modules share `MappingModule`; their own headers (`src/OrestesOne.hpp`, `src/Pylades.hpp`) hold only the
transport, with the controller link and message decoder in `src/orestes/` (MIDI and SysEx) and `src/pylades/` (OSC). They also share one widget, `MappingWidget` (`src/mapping/MappingWidget.{hpp,cpp}`):
the display, every menu, learn modes, hotkeys and the library commands. Each module's widget adds only its
transport's panel controls, and the wording comes from `MappingModule::wording()`. **A feature or fix in one
module's transport, or in one widget's panel controls, usually needs the same change in the other.** Make both, or
say plainly that only one was changed and why.

## Build

You need the Rack SDK for your architecture. CI uses SDK **2.6.6**.

```sh
RACK_DIR=~/Projects/Rack-SDK-arm64 make            # build plugin.dylib/.so/.dll
RACK_DIR=~/Projects/Rack-SDK-arm64 make dist       # package dist/RSBATechModules-<ver>-<arch>.vcvplugin
RACK_DIR=~/Projects/Rack-SDK-arm64 make install    # install into the local Rack2 plugins folder
RACK_DIR=~/Projects/Rack-SDK-arm64 make test       # build and run the unit tests in tests/
```

- The Makefile picks the oscpack `win32/` or `posix/` sources per platform, and links `ws2_32`/`winmm` on Windows.
- To verify a change: run `make test`, build the plugin without new warnings, install it, restart Rack, and watch `log.txt` in the Rack2 user folder (`tail -f log.txt`). Behaviour on the controllers needs a person with the hardware or app. Say so instead of claiming it works.
- CI does not run the tests yet. Run them locally.

### Unit tests (`tests/`)

- How the harness, the sanitizer targets and the module tests work is in `tests/CLAUDE.md`.
- `make -C tests RACK_DIR=... tsan` and `asan` report nothing today. Keep it that way.
- Shared logic (`src/mapping/`) is tested once, against `FakeModule` and `FakeLink` (`tests/fake_module.hpp`). The links and decoders have their own protocol tests. Only what a real module adds (its saved keys, its transport fields, the stress tests) is tested per module.
- `test_assets.cpp` checks that `plugin.json`, the README badge and `CHANGELOG.md` agree: bump all three versions together. `test_libraries.cpp` checks `presets/`: run `make test` after a mapping commit.
- `KNOWN_BUG(name, reason)` marks a test for a reported, unfixed bug. Its failure is reported, not counted. If it starts passing the run fails: change it to `TEST`. Don't fix a known bug without the maintainer's agreement.
- Tested only on macOS arm64. The Makefile has Linux and Windows branches that have not been run.
- CI (`.github/workflows/build-plugin.yml`) builds win-x64, lin-x64, mac-x64 and mac-arm64 on every push and PR. A clean local macOS build does not prove that the Windows and Linux builds pass.

## Mapping libraries (`presets/`)

Most commits in this repo add or update module mappings, not code.

- File format: `{"plugin": "...", "data": {"midiMap": [ {"ps": pluginSlug, "ms": moduleSlug, "pn": ..., "am": ...}, ... ]}}`.
- `presets/<PluginSlug>-v<pluginVersion>.json`: a per-plugin mapping export, made with the module's export function. Name it after the mapped plugin's version. Keep older versions in place unless the change is a fix-up of the same version. Put new files **in `presets/`**, not at the repo root; that mistake has been made before.
- `presets/factory-midimap-library.json`: the merged factory library that ships with the plugin and is loaded when the user has no library of their own. It is a single minified JSON line written by the module. Don't hand-edit or reformat it; regenerate it in Rack. Keep it valid JSON, since a parse error makes the module skip the factory library.
- `presets/empty-midimap-library.json`: the empty starter library.
- A typical mapping commit: the new `presets/<Plugin>-vX.json` + the updated `factory-midimap-library.json` + a `[MAP]` line in `CHANGELOG.md`. Commit messages look like `Mapped <Plugin> vX.Y.Z` or `Updated <Plugin> mappings to vX.Y.Z`.

## Versioning and releases

The Electra One and TouchOSC presets check the plugin's version when they connect. **Major.minor must
match**; patch may differ (`sendOrestesOneVersion` / `sendPyladesVersion` send `plugin->version`).

**Patch bump** (no API change):
1. `version` in `plugin.json`
2. The version badge in `README.md`
3. `CHANGELOG.md`: rename the `## X.Y.Z Unreleased` heading to the release date
4. Tag `vX.Y.Z` and push. The tag must equal `v` + `plugin.json` version, or the publish job fails. The tag triggers the GitHub release.

**Minor bump** (breaking change to the controller protocol): do all of the above, and also update
`OSC_PRESET_VERSION` in the `.tosc` ROOT script and `E1_PRESET_VERSION` in `electra-one/main.lua`
(which has to be pushed to the controller and published on app.electra.one). An agent cannot do these alone. Raise them with the maintainer.

Agents should not create tags, push, or publish releases unless asked.


## Conventions

- C++11-era Rack style: tabs/spaces as found in each file (it is mixed; match the surrounding lines), `namespace RSBATechModules { namespace OrestesOne|Pylades { ... } }`.
- Log with Rack's `INFO`/`WARN`/`DEBUG`. Commented-out `// DEBUG(...)` lines are normal; leave existing ones alone.
- Jansson (`json_t*`) for all JSON. Pair every `json_loadf`/`json_*_new` with a `json_decref`.
- Code on the OSC receive path crosses threads. Pylades uses a lock-free `dsp::RingBuffer` for that, after a crash fix in 2.1.7. Don't add locks or STL queues on the audio/process thread.
- Pylades sends from `OscSender`'s own thread, which alone owns the socket. Each thread that sends uses its own producer queue and packet buffer (`OscSender::ENGINE`, `OscSender::UI`). `ControllerLink::beginModuleChange()`, `sendPageLabel()` and `sendModuleList()` are called from the UI thread and the other link calls from the engine thread. `E1Link` and `OscLink` rely on that.
- `process()` must not use `APP->scene`, the mapping library or `updateParamHandle()`. Work like that goes to `MappingModule::stepUi()`, which the widget calls from `step()`: `process()` sets a command bit (`requestCommand()`) or pushes onto a ring buffer. The UI thread changes a slot only while it is unmapped (`unmapSlot()`, which takes the engine's exclusive lock).
- `CHANGELOG.md`: newest entry at the top, under `## X.Y.Z Unreleased` until release. Prefixes: none for features, `[FIX]`, `[MAP]`, `[DOC]`.
- Branches: release work happens on branches named after the version (e.g. `v2.1.10`), features on `feature/*`, and PRs target `main`.
- Licences: `src/` is GPL-3.0-or-later and `res/` is CC BY-NC-ND 4.0. Don't import code under an incompatible licence, and don't make derived versions of the panel artwork without asking.

## Required reference: Rack developer notes

Before doing any VCV Rack–specific work (modules, DSP, panels, widgets, the plugin API), read
**<https://github.com/Paul-Dempsey/rack-dev-notes>**:

- Start with its README to see which notes it has, then read the notes that apply to your task.
- Read the Markdown files directly (for example via `raw.githubusercontent.com`, or a local clone). Don't rely on memory of them.
- If you can't fetch them, say so before you continue.
- If those notes disagree with this file, this file wins for this repository. If they disagree with
  Rack SDK 2.6.6 headers, the headers win.