# AGENTS.md

Guidance for coding agents working in this repository.

## What this is

`RSBATechModules` is a [VCV Rack 2](https://vcvrack.com/) plugin, written in C++. It has two modules
that map rack module parameters to external controllers, with feedback in both directions:

| Module | Controller | Transport | Main sources |
|---|---|---|---|
| **Orestes-One** (`OrestesOne`) | Electra One | MIDI NRPN (14-bit) plus SysEx that runs Lua on the E1 | `src/OrestesOne.{hpp,cpp}`, `src/OrestesOneWidget.{hpp,cpp}` |
| **Pylades** (`Pylades`) | TouchOSC | OSC over UDP (bundled `oscpack`) | `src/Pylades.{hpp,cpp}`, `src/PyladesWidget.{hpp,cpp}`, `src/osc/` |

Most of the code comes from stoermelder's MIDI-CAT (PackOne) and from Oscelot. Keep that lineage in
mind: when you fix or port something, check whether upstream already solved it the same way.

## Layout

- `src/plugin.{hpp,cpp}`: plugin entry point. Registers `modelOrestesOne` and `modelPylades`.
- `src/RSBATechModules.hpp`: shared types (`MemParam`, `MemModule`, `RackParam`, …) and constants such as `FACTORY_LIBRARY_FILENAME`.
- `src/MapModuleBase.hpp`: the mapping context-menu widgets (from PackOne).
- `src/mapping/MappingLibrary.{hpp,cpp}`: the mapping library both modules use: entries, file format, loading and saving, one shared library per file, and the undo step for library changes.
- `src/mapping/MappingModule.{hpp,cpp}`: `MappingModule`, the base class of both modules. It holds everything they share: mapping, learning, feedback, the library commands, saving and loading. A module adds its transport through a few hooks (`receiveMessages()`, `processLights()`, `transportReset()`, `transportToJson()`/`transportFromJson()`) and passes the controller's values to `onControllerValue()`.
- `src/mapping/ControllerLink.hpp`: what a module sends to its controller (`ControllerLink`, implemented by `E1Link` in Orestes-One and `OscLink` in Pylades), and the `NprnAdapter` both modules use for each mapping's control.
- `src/ui/`, `src/components/`, `src/components.hpp`: widgets. `src/digital/ScaledMapParam.hpp` is ported from PackOne.
- `src/osc/oscpack/`: third-party oscpack, patched to build on macOS arm64. Change it only when you must.
- `res/`: panel SVGs (`dark/`, `bright/` themes), components and fonts. Licensed CC BY-NC-ND 4.0, unlike the GPL code.
- `presets/`: module mapping libraries (see below). The whole folder ships in the plugin.
- `touchosc/Pylades vX.Y.Z.tosc`: the TouchOSC layout that goes with Pylades.
- `electra-one/`: the Electra One preset (`main.lua`, `preset.json`, `data.json`, `overrides.json`), copied from the controller. The Electra One desktop app watches this folder and can push it to the controller: read and follow `electra-one/CLAUDE.md` before changing anything in it. Its `.electra/` working folder (reference files, journal, baseline) is git-ignored.
- `build/`, `dist/`, `dep/`, `plugin.dylib`: build outputs, git-ignored. Never edit or commit them.

### Orestes-One and Pylades run in parallel

The modules share `MappingModule`; their own `.cpp` files hold only the transport (MIDI and SysEx in
Orestes-One, OSC in Pylades). Their widgets are still near-copies of each other. **A feature or fix in
one widget, or in one module's transport, usually needs the same change in the other.** Make both, or say plainly that only one
was changed and why.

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

- A small harness in `tests/test.hpp` (`TEST`, `CHECK`, `CHECK_EQ`, `CHECK_NEAR`) and one `test_*.cpp` per area. The runner links against the SDK's `libRack`. `test_main.cpp` sets up a Rack context with an `Engine`, because `ParamQuantity` reads values through `APP->engine`.
- Run a subset with `make -C tests RACK_DIR=... run FILTER=Osc` (matches on test name).
- `make -C tests RACK_DIR=... tsan` also builds `stress_*.cpp` threading tests with ThreadSanitizer (into `tests/build/tsan`). With it, the two module test files also include `stress_module_cases.hpp`, which runs each module in an `Engine` on its own thread while the test learns, clears and saves on the UI thread. They reproduce races that have been fixed (T4, T5, T8 in `docs/review/phase1-threading.md`), so ThreadSanitizer should report nothing; keep it that way. `make test` leaves them out.
- `make -C tests RACK_DIR=... asan` runs the tests under AddressSanitizer (into `tests/build/asan`); `make -C tests RACK_DIR=... leaks` (macOS) runs them under the system `leaks` tool. ASan should print no reports. `leaks` reports the test names the harness keeps for the whole run, so it exits non-zero; any other leak is new. Under `leaks` the forked crash checks don't run (`docs/review/phase5-memory.md`).
- They cover the header-only code (`ScaledMapParam`, `RackParam`, `MemModule`, the `src/osc/` classes), `MappingLibrary` (`test_mapping_library.cpp`), the modules' saving and loading, and their controller protocols. They compile `src/` unchanged: `test_orestes_persistence.cpp` and `test_pylades_persistence.cpp` `#include` the module `.cpp` files, and `module_fixture.hpp` gives a module a stand-in plugin/model and a scratch Rack user folder. Shared cases for both modules are in `persistence_cases.hpp`; protocol tests are in `protocol_orestes.hpp` and `protocol_pylades.hpp`, checks that the two modules behave alike are in `parity_cases.hpp`, memory ownership tests are in `memory_cases.hpp`, checks against the Electra One preset's layout are in `e1_preset_cases.hpp` (Orestes-One only), and how library entries are applied is in `library_cases.hpp`, all included by the same two files (each module `.cpp` can be compiled into the runner only once). `test_assets.cpp` checks `plugin.json`, that its version matches the README badge and `CHANGELOG.md`, and that the panels and fonts the widgets load exist: bump all three versions together. `test_libraries.cpp` checks the mapping libraries in `presets/` (fields and ranges, controller NRPN layout, factory library in step with the newest per-plugin files): run `make test` after a mapping commit.
- `test::runsWithoutCrash()` (in `module_fixture.hpp`) runs code in a forked child, so a test can show a crash without ending the run.
- `KNOWN_BUG(name, reason)` marks a test for a reported, unfixed bug. Its failure is reported, not counted. If it starts passing the run fails: change it to `TEST`. Don't fix a known bug without the maintainer's agreement.
- From `tests/`, include the plugin header as `"../src/plugin.hpp"`, because Rack's own `plugin.hpp` comes first on the include path. `OscReceiver.hpp` needs `OscSender.hpp` included before it.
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
- Pylades sends from `OscSender`'s own thread, which alone owns the socket. Each thread that sends uses its own producer queue and packet buffer (`OscSender::ENGINE`, `OscSender::UI`). `ControllerLink::beginModuleChange()` and `sendModuleList()` are called from the UI thread and the other link calls from the engine thread. `E1Link` and `OscLink` rely on that.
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