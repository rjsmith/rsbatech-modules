# Work order for the code review findings

One sequence of work and testing that addresses every finding from the eight review phases, with as
few manual tests as possible.

| Phase | Report | Findings |
| --- | --- | --- |
| 1 Threading | [phase1-threading.md](phase1-threading.md) | T1-T9 |
| 2 Saving and loading | [phase2-persistence.md](phase2-persistence.md) | P1-P10 |
| 3 Controller protocols | [phase3-protocol.md](phase3-protocol.md) | R1-R8 |
| 4 Parity | [phase4-parity.md](phase4-parity.md) | Q1-Q5, plus the shared-code refactoring proposal |
| 5 Memory | [phase5-memory.md](phase5-memory.md) | M1-M6 |
| 6 UI, build, CI | [phase6-ui-build.md](phase6-ui-build.md) | U1-U4, B1, C1-C2, `authorEmail` |
| 7 Electra One preset | [phase7-electra-one.md](phase7-electra-one.md) | E1-E9 |
| 8 Mapping libraries | [phase8-libraries.md](phase8-libraries.md) | L1-L7, plus the library size suggestions |

AGENTS.md says not to fix a known bug without the maintainer's agreement. Agreeing a stage below counts
as agreement for the findings in it.

## Principles

- **Decisions first, in one sitting.** Five findings can't be fixed until a behaviour is chosen, and the
  shared code forces one choice for each.
- **Small fixes that already have tests go first, into 2.1.10.** Each turns a `KNOWN_BUG` into a passing
  `TEST`, so the tests guard correct behaviour before the refactoring starts.
- **Shared logic is fixed once, during the phase 4 refactoring, not twice before it.** Persistence,
  library, threading and widget fixes each land in the refactoring step that moves that code into shared
  code. Fixing them before would mean writing each fix twice and then merging.
- **Threading comes late.** Those fixes need the shared base, and they are checked by the ThreadSanitizer
  stress tests, not by hand.
- **Manual testing happens once, before the release.** Everything
  else is checked by `make test`, `make -C tests asan`, `leaks` and `tsan`, the CI builds, and the E1's
  own tests.

## Stages

### Stage 0: Decisions (no code)

Decided by the maintainer on 2026-12-23:

| Decision | Findings | Decided |
| --- | --- | --- |
| One full-scale value for both modules and the TouchOSC layout | Q2, R7 | **16383 everywhere.** Pylades changes from 16384, and the TouchOSC layout from 16535 |
| Whether a module forgets the controller's last value after sending | Q4 | **Forget, as Pylades does**, in both modules |
| What Initialize does with Pylades' network settings | Q5 | **Turn receiving and sending off, keep the IP and ports** |
| Whether to change the E1-to-plugin SysEx manufacturer id | R8 | **Keep `00 7F 7F`.** No protocol break |
| The automap NRPN scheme | E1 | **NRPN = i + i/36, in both modules.** The first 216 parameters land on the 216 controls both layouts have; later ones stay unmapped |
| Theme 2 ("bright"), which has no panels | U3 | **Remove it.** Any value other than 1 (Dark) falls back to Light |
| The host-name length limit | U2 | **Raise it to 253** (the longest DNS name) |
| The `authorEmail` spelling | manifest | **Change it to `rsbatechnology`** |

On 2026-12-23 the maintainer also decided to release all stages together as **2.1.10**, with no separate
release after stage 3. Keeping the SysEx id means 2.1.10 needs no protocol change, and the E1 preset changes in stage 9 are a
patch revision with no new `E1_PRESET_VERSION`.

### Stage 1: 2.1.10 data and documentation

- L6: the three missing `[MAP]` lines in `CHANGELOG.md`.
- L1: remap the 10 modules with a shared NRPN, in Rack. Re-export each plugin and regenerate the factory
  library.
- L4: re-export VCV-Pro, so the Compressor has a per-plugin file.
- L5: `git mv` the two misnamed files.
- `authorEmail` in `plugin.json`.
- The check skipped in phase 8: every mapped plugin and module slug against the locally installed
  plugins.

**Check:** `make test`. The L1, L4 and L5 known bugs become `TEST`.

**Done** (f8b8a7c, 0bbf788).

### Stage 2: 2.1.10 small code fixes, both modules

- Q1, Q3: initialise `scrollToModule`, `receiving` and `sending`.
- M1, M2, M3, R4: the leaks and the wrong-module save.
- One guard block in `expMemApply()` and `dataFromJson()`, covering P7, L2 and L3 together: stop at 300
  entries, skip parameters the module doesn't have, range-check NRPNs.
- P1: one helper for reading text fields.
- P6: keep rack mappings on NRPN 299.
- R1, R2, R5, R6: input checks on SysEx and OSC.
- B1: the compiler warnings.
- U4: the log noise.
- U1: consume the learn hotkey.
- Added at stage 2: four known bugs from before the review phases: `MemModule` page labels not
  reset, `RackParam` members not initialised, and `OscBundle` copy and reserve.

**Check:** `make test`, `asan` and `leaks`. About 25 known bugs become `TEST`.

**Done** (001ba30, 84fec37, 8eb3e4c, 0711289, e7b98a5 and the commit that records it). 30 known bugs became
`TEST`: `make test` gives 124 passed, 0 failed, 13 known bugs. `asan` reports nothing. `leaks` reports only
the test names the harness keeps (100 blocks, 5.6 KB, down from 26.8 MB). Our sources build without
warnings. Under `leaks`, `runsWithoutCrash()` now reports no crash without running its check, because the
crash checks are regression tests now; they still run in `make test` and `asan`.

### Stage 3: CI

- C1, C2: update and pin the workflow actions. The next push's CI builds must pass on all four platforms.
- No manual session and no tag: everything is released together at stage 10.

**Done.** CI run 51383344633 (commit dc8ea91, which contains stages 3 to 5) built all four platforms,
including both Mac builds.

### Stage 4: Refactoring steps 1-2: shared constants and `MappingLibrary`

- Apply the Q2 decision (one full-scale constant).
- In `MappingLibrary`:
  - P2, P3: validate before replacing; never write over a file that failed to load.
  - P9: save to a temporary file and rename it over the library.
  - P8: load the library off the engine lock.
  - P4: undo of library changes.
  - P5: one shared library per file, which also removes M1's per-module copies (phase 8, "Library size").
  - P10: the small leaks.
- M4, M6: ownership cleanup.

**Check:** the persistence and memory tests. Add the lock-hold measurement from phase 8's library size
section as a test, so the P8 dropout can't come back.

**Done** (b5c99eb, 26fec83, 5111d8c, c4d5b0f, 9c37201, 7640758, a8f75fa and the commit that records it).
- `make test`: 135 passed, 0 failed, 2 known bugs (R3, E1). `asan` reports nothing; `leaks` reports only
  the test names. Our sources build without warnings.
- The library is in `src/mapping/MappingLibrary.{hpp,cpp}`. The modules keep their old method names as thin
  wrappers until stage 6.
- The NPRN adapters are not merged yet: that needs the controller link from stage 5.
- P4 also covers "automap all modules", which had the same undo problem.
- M6 removed `OscController` and `MapModuleBase`/`CVMapModuleBase` (stage 7 keeps the rest of Q5).
- The lock-hold test checks that `dataFromJson()` doesn't read the library and takes under 5 ms with the
  factory library.
- Libraries are now swapped by pointer when one is loaded or chosen. The engine thread still reads the
  library for the controller's module list (T1, T7), so that race is still open until stage 6.

### Stage 5: Refactoring step 3: `E1Link` and `OscLink`

- R3: escape Lua strings. This also fixes E4.
- R8: the minor protocol items.
- T4, T5, T6, U2: the Pylades socket and thread fixes.
- T2: a send queue, so sending leaves the engine thread.

**Check:** the protocol tests, and ThreadSanitizer is clean for T4 and T5.

**Done** (7b03511, 9c824d8, 1065814, e691ed1, f997639 and the commit that records it).
- `make test`: 148 passed, 0 failed, 1 known bug (E1). `tsan` is clean: no reports, and every test
  passes, including all three stress tests. `asan` reports nothing; `leaks` reports only the test names. Our
  sources build without warnings.
- `ControllerLink` and one `NprnAdapter` are in `src/mapping/ControllerLink.hpp`. `E1Link` and `OscLink`
  implement the link, and both modules use the one adapter.
- Q4 was done here, not in stage 6: the merged adapter forgets the controller's last value in both modules.
- New finding T10 (phase 1): Orestes-One built its UI-thread module-change SysEx in the same buffer as the
  engine thread's sends. `E1Link` now has one buffer per thread. Rack's MIDI driver already sends from its
  own thread, so Orestes-One needs no sender thread of its own.
- T4: oscpack's break flag is now a `std::atomic<bool>` (POSIX and Win32). `stop()` repeats the break until
  the listener thread finishes, because `Run()` clears the flag when it starts.
- T2: Pylades builds each OSC packet without allocating and queues it, with a sequence number, on a
  lock-free queue for its thread (engine or UI). `OscSender`'s thread sends the packets oldest first, about
  once a millisecond, and is the only thread that touches the socket (T5). Orestes-One still formats its
  feedback text in `process()`. Both modules send the value and label of at most 32 parameters per mapping
  step, so a full resend is spread over several steps.
- U2: the host is looked up on the sender thread, so `start()` no longer blocks. `dataFromJson()` still
  starts the sockets itself, because neither start blocks now. The host field takes 253 characters, but it
  doesn't scroll, so stage 7 should still look at how long names show.
- R8: the Pylades force-send item is fixed by `OscLink::sendValue()`, which checks that sending is on first.
- Not pushed: CI has not built these commits yet. The Win32 oscpack change is built only by CI.
- Needs a person with the hardware (stage 10 session): TouchOSC over a real network with a host name, the
  send light when the host can't be found, and an E1 module change with quotes in a page label.

### Stage 6: Refactoring steps 4-5: `MappingModule` and shared persistence

- T1, T3, T7, T8, T9.
- The Q5 decision (Q4 was done in stage 5).
- The E1 automap scheme.

**Check:** the full ThreadSanitizer stress suite is clean. From here it is a permanent gate.

**Done** (be2eb56, 9beb97e, dc8ea91, 91fcade, 3d65922, 1bc6a5a, 77a058e, b0b6435 and the commit that records it).
- `make test`: 158 passed, 0 failed, 0 known bugs. `tsan` is clean (157 passed, including the module stress
  tests), `asan` reports nothing (152 passed), and `leaks` reports only the test names (132, from 116: the
  new tests' names). Our sources build without warnings.
- `src/mapping/MappingModule.{hpp,cpp}` holds what both modules share, including saving and loading. The
  modules keep their transport: `receiveMessages()`, `processLights()`, `transportReset()`,
  `transportToJson()`/`transportFromJson()`, and the controller's message decoding, which calls
  `onControllerValue()`. First a commit only renamed the fields the two modules named differently.
- Q5: Initialize now really turns Pylades' receiving and sending off. Stage 2's CHANGELOG line said it did,
  but the code didn't.
- T9: the controller's commands are bits in one `std::atomic<uint32_t>`; the selected module's position is
  two atomics written before its bit.
- T1, T7: feedback reads the mapped module from its `ParamHandle`. The module list and locate mode run in
  `stepUi()`, which the widget calls from `step()`; `process()` only sets a command bit or pushes the slot on
  a ring buffer.
- T3: `onControllerValue()` only records the NRPN to learn; `stepUi()` learns it on the UI thread.
- T8: a slot is reset only while it is unmapped (`unmapSlot()` takes the engine's exclusive lock). The new
  module stress tests (`tests/stress_module_cases.hpp`, a real `Engine` on its own thread) found that
  `process()` still read and reset the adapters of unmapped slots, and that `mapLen` was a plain int: fixed
  in b0b6435.
- E1: automap gives parameter `i` NRPN `i + i / 36`, and none from parameter 216, in both modules.
- Still open (new finding T11, phase 1): the UI thread's menus change a mapped slot's label, options, mode
  and limits as plain fields while `process()` reads them. The stress tests don't use the menus.
- Not pushed after 6c (dc8ea91).
- Needs a person with the hardware (stage 10 session): learning a control from the E1 and from TouchOSC,
  automap of a module with more than 36 parameters, locate mode, and the module list.

### Stage 7: Refactoring step 6: the shared widget template

- L7, with the grouped "A-C", "D-F", ... library menus.
- U2: the host field length (raised to 253 in stage 5; the field doesn't scroll long names yet).
- U3.
- The rest of U4: page labels cut by bytes, label undo.
- M5: menu items that outlive their module.
- The rest of the Q5 dead code (the unused `Map*Slider`/`Map*Label` widgets, `OSCMSG_MODULE_START`/`END`,
  `lights[0]`), and the unused `OrestesPort`.

**Done** (939be6f, 3542c80, 84f4177, 558c2a6, d8b2ec5, 43dcc44 and the commit that records it).
- `make test`: 171 passed, 0 failed, 0 known bugs. `tsan` is clean (170 passed), `asan` reports nothing
  (165 passed), and `leaks` reports only the test names (148, from 132: the new tests' names). Our sources build without warnings.
- The shared widget is a plain base class, `MappingWidget` (`src/mapping/MappingWidget.{hpp,cpp}`), not a
  template. `OrestesOneWidget.cpp` (32 lines) adds the MIDI ports, and `PyladesWidget.cpp` (112 lines) the
  network fields and switches. Each was about 1,260 lines. Two Pylades-only lines went: a DEBUG log, and an
  extra separator in the library menu.
- T11: fixed for the label. Label edits, learning, and applying a library entry or the rack mapping write a
  slot's fields while it is unmapped. The stress tests now apply library entries and edit labels: before the
  fix ThreadSanitizer reported 20 races there, and one more on `sendEndMessage` (`moduleChange` since the slider fix), now atomic. The numeric menu
  settings are left as documented in phase 1.
- U4: slot and page label edits are one undo step each, and page labels are cut at 20 characters, not bytes.
- L7: `libraryMenuGroups()` (`MappingLibrary`) gives one item per plugin slug, sorted ignoring case, in
  submenus 0-9, A-C, D-F, G-I, J-L, M-O, P-R, S-U, V-Z and Other once there are more than 20 plugins.
- M5: the slot menu items find their module by id each time and do nothing once it is gone.
- U2: the host field scrolls to keep the cursor in view.
- U3: theme 2 shows the light panel. Q5 dead code removed, including `OrestesPort`, which loaded a
  `res/components/Port.svg` that never existed.
- Needs a person (stage 10 session): both panels, every menu, label undo, the host field, the library
  submenus, and the parameter menu of a parameter mapped by Orestes-One and of one mapped by Pylades.
- CI: run 51561864045 (74bf5da) built win-x64, lin-x64 and mac-x64; mac-arm64 got no runner (see stage 8).

### Stage 8: Refactoring step 7: test restructure

- Shared logic tested once, against a fake controller link.
- The parity tests are retired; the persistence key test stays.

**Done** (fa098c2, 12eb534, 422dfc3 and the commit that records it).
- `make test`: 137 passed, 0 failed, 0 known bugs. `tsan` is clean (139 passed), `asan` reports nothing
  (134 passed), and `leaks` reports only the test names (68, from 148: fewer tests are registered). Our
  sources build without warnings.
- The tests went from 171 to 137 with no check dropped: the 30 shared cases ran on both modules and now run
  once, against `FakeModule` and `FakeLink` (`tests/fake_module.hpp`); the 14 parity tests became 5 shared
  tests and 2 per module (saved keys, leftover memory); Pylades' missing-"ip" patch case became its own test.
- Also done, as phase 4 proposed: the links and decoders have their own files (`src/orestes/E1Link.hpp`,
  `E1Decoder.hpp`, `src/pylades/OscLink.hpp`, `OscDecoder.hpp`), and the protocol tests drive them directly.
  The decoders feed any `MappingModule`. No test includes a module `.cpp`: each module's code is now in its
  header, which also stops the plugin compiling it twice (17 KB smaller).
- The stress tests stay per module, because they also cover each transport's threads.
- CI: in run 51589987893 (66a8940) the mac-arm64 job was cancelled again, for the third time in four
  pushes: "not acquired by Runner of type hosted", with GitHub's notice of capacity constraints on macOS
  arm64 runners. Both Mac jobs asked for a `macos-15` runner at once. 996c6e7 builds both architectures in
  one Mac job, and run 51593488457 (996c6e7, which also removes unused NRPN parse fields in f8e4a5f and
  39bf648) built and checked all four platforms.

### Stage 9: Controller files

These can be prepared in parallel with stages 4-8 and pushed together with stage 6 or later.

- **E1 preset** (`electra-one/`), following `electra-one/CLAUDE.md`:
  - E9 first: write `main-tests.lua`.
  - Then E2, E3, E5, E6, E7 and E8 in one preset revision.
- **TouchOSC layout:** R7, the scale set to the Q2 value.

**Check:** each push from the Electra One desktop app runs `main-tests.lua` on the controller. That needs
the E1 connected, but no manual steps.

**Done** (fb613ec, 796c840, f670707 and the commit that records it).
- E9: `electra-one/main-tests.lua` has six cases: settings load as saved or on (E2), packed NRPN feedback
  for NRPN 0 and 119 (E3), the packed NRPN a turn sends, the version warning, the next-page hint at maxId
  37 (E7), and a short SysEx (E6). None is approved: that is for the maintainer, who confirmed the
  behaviour on the instrument.
- The preset revision is 2.1.10 (`E1_PRESET_VERSION` and the preset name, which said v2.1.5): E2, E3, E5,
  E6 and E7 as suggested, and the safe part of E8 (local globals, unused code and constant removed, the
  byte 4 comment, `ticks` in `timer.onTick`). Not done from E8 at first: naming the SysEx interface or
  sending through the device, checking the input port, and the `window.stop()` held across commands
  (the first two were done later, below).
- Pushed to the E1 (mk2, firmware 5.1.0, bank 2 slot 6) on 2026-12-24: 6 of 6 cases passed. The
  maintainer then confirmed on the instrument: Orestes-One connects, values move both ways, SAVE TO E1
  keeps a setting across a reload (title "SETTINGS v2.1.10 -> O1 V2.1.10"), the next-page hint, and the
  pot-touch actions.
- Case 1 can't show E2 on that slot: its `data.json` saves all nine settings, which overwrite whatever the
  load did. E2 stays in the stage 10 session, on a slot with no saved settings. The tests were not run
  against the old preset, so cases 2, 5 and 6 have not been seen to fail on it.
- R7: `touchosc/Pylades v2.1.10.tosc` replaces v2.1.3. Its ROOT script scales faders by 16383 both ways
  (it was 16535) and `OSC_PRESET_VERSION` is 2.1.10. Not yet tried in TouchOSC.
- Still to do by the maintainer: publish the preset on app.electra.one.
- After the manual session (2026-12-24), at the maintainer's request:
  - The six cases are approved (31892d2, on their own), after cases 2 and 6 were changed to pass a real
    MIDI input (0fbd1ac).
  - E8, the rest except `window.stop()`, which is left as it is by choice (259b9b1): every SysEx to
    Orestes-One goes through the VCVRack device instead of every interface of port 1, and `midi.onSysex`
    ignores other ports. New unapproved case for the port check. Pushed to bank 2 slot 6: 7 of 7 passed.
    Checked on the instrument: values both ways, a module change from Rack, and prev, next, apply and
    module select from the E1.
  - Found in the controller log: a module change that ended on page 11 or 12 raised in
    `showNextPageHint()` (prev-page group 276 or 277), so `endChangeE1Module()` stopped early. In the
    2.1.6 preset too. Fixed in 6e80e3d: no hints above page 6, and control set 1 only on pages 1-6.
    A test case can't cover it (`pages.display()` takes effect only after a test run). Checked on the
    instrument: a module selected on page 12 loads and jumps to page 1, and a module change from Rack
    on page 11 stays on page 11.

### Stage 10: Release 2.1.10

- **The manual session** (below), then tag `v2.1.10`.
  Done on 2026-12-24, all 15 tests pass: [manual-session-2.1.10.md](manual-session-2.1.10.md), which also lists
  three changes for after 2.1.10.
- Publish the E1 preset (v2.1.10) on app.electra.one.

### Afterwards

The planned phase from phase 8: an automap that learns from the factory library.

## Manual tests

These are the only manual tests. Everything else is automated.

### The session (before the 2.1.10 tag, about 30 minutes)

1. With a fresh Rack user folder, add Orestes-One and check that the factory library loads.
2. Map a module from the E1, and check that values move both ways.
3. Do the same from TouchOSC with Pylades.
4. Press the learn hotkey, and check that the module isn't duplicated (U1).
5. Save a mapping, restart Rack, and check that it is still there.
6. Select two of the remapped L1 modules, and check that each parameter has its own control.

Also:

- On a fresh E1 slot, the preset's settings start **on** (E2).
- Page 4, knob 9 on the E1 follows Rack (E3).
- TouchOSC with `Pylades v2.1.10.tosc` shows v2.1.10 and connects to Pylades, and a full-scale fader
  matches the parameter (R7).
- SAVE TO E1 sends nothing to Rack (E5): no Orestes-One CC mapping moves when it is pressed.
- One undo while audio plays, with no dropout (P8 is also tested automatically, so this is just a quick
  listen).
- Both panels (light and dark) and every menu of both modules look right after the stage 7 widget merge.
- Rename a slot and a page, then undo each with one Ctrl/Cmd+Z.
- Type a long host name into Pylades' host field: the cursor stays in view, and a click places it.
- "Manage library mappings" with the factory library: letter submenus, each plugin once.
- A mapped parameter's menu has one section, headed by the module that holds its mapping (Orestes-One or
  Pylades), whose items act on that module; an unmapped parameter has none. A parameter has one mapping at a
  time.

Windows and Linux get CI builds only. If they should be run for real, one user smoke test of steps 1-6
on Windows covers it.
