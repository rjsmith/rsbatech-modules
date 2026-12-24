# Code review, phase 4: Orestes-One / Pylades parity

Reviewed: every difference between `OrestesOne.{hpp,cpp}` and `Pylades.{hpp,cpp}`, and between
`OrestesOneWidget.cpp` and `PyladesWidget.cpp`; the commits since Pylades was created
(`d8c2088`, 2024-10-08) that changed only one of the two modules; and which findings from phases
1–3 apply to one module or both. At commit `39eb6dd` (branch `v2.1.10`).

The second half of this document recommends how to restructure the two modules so that they share
their common code.

Nothing in `src/` was changed. This document reports findings and suggests fixes; it does not apply them.

## Summary

| # | Module | Finding | Effect | Evidence |
| --- | --- | --- | --- | --- |
| Q3 | Pylades | `receiving` and `sending` are never initialised in a new module | OSC receiver or sender can start unasked when the patch is reopened | Reproduced (test) |
| Q1 | Orestes-One | `scrollToModule` is never initialised or reset; Pylades resets it | "Scroll to selected module" can be on in a new module, and Initialize doesn't turn it off | Reproduced (test) |
| Q2 | Pylades | Full scale is 0–16384; Orestes-One uses 0–16383 | Same as phase 3 R7 | Reproduced (test) |
| Q4 | Pylades | After sending a value, Pylades forgets the controller's last value; Orestes-One doesn't | Different echo and learn behaviour; unclear which is intended | Code path traced |
| Q5 | Both | Intended or harmless differences, and dead code | None, or questions for the maintainer | Code path traced |

"Reproduced (test)" means a `KNOWN_BUG` in `tests/parity_cases.hpp` shows it. Those tests run the same
checks on both modules.

**How close the modules are.** After normalising module and transport names, and ignoring blank lines
and line comments:

| Files | Lines (Orestes-One / Pylades) | Identical lines |
| --- | --- | --- |
| Module `.cpp` | 1748 / 1683 | 1344 (77% / 80%) |
| Widget `.cpp` | 1097 / 1152 | 1058 (96% / 92%) |

Almost all of the remaining differences are transport code: MIDI/SysEx/Lua in one module, OSC and
sockets in the other. Apart from the findings below, the non-transport logic is the same in both
modules:

- the mapping loop in `process()`
- learn
- module apply
- rack mapping
- page labels
- library handling
- persistence
- the context menus

None of the phase 1–3 findings in shared code turned out to affect only one module.

## What was checked

1. **Line-by-line diff** of the normalised module and widget sources: 101 and 27 hunks. Each hunk is
   classified as transport, intended, one-sided fix, or drift.
2. **One-sided commits.** 24 commits since 2024-10-08 changed only one module. Of these:
   - 20 are transport-only (sockets, SysEx, OSC addresses), cosmetic (debug lines, wording), or renames.
   - `79eddbe` ("Fixed crash importing mappings from factory library", Orestes-One only) is already
     present in Pylades, which was written from the fixed code.
   - `5fd3e7f` (scroll to module) changed both modules, but only Pylades got the line in `onReset()`
     (Q1).
   - `26fb629` ("Refactored Pylades variable names") also changed behaviour: it introduced Q2 and Q4.
     A commit described as a rename that also changes behaviour is the kind of change that leaves two
     copies quietly out of step.
3. **Phase 1–3 findings in each module:**
   - Both modules: T1–T3, T7–T9, and all of P1–P10. The phase 2 tests run on both modules.
   - One module only, because the code is transport-specific: T4–T6 (Pylades sockets), R1–R4
     (Orestes-One SysEx/Lua), R5–R6 (Pylades OSC).
   - R5 has a parity cause: Orestes-One checks the incoming NRPN range, and Pylades lost that check
     when the inbound path was rewritten for OSC.
4. **Persistence keys.** Both modules save the same keys, apart from transport settings.
   - Shared keys: `autosaveMidiMapLibrary`, `clearMapsOnLoad`, `locked`, `mappingIndicatorHidden`,
     `maps`, `midiIgnoreDevices`, `midiMapLibraryFilename`, `midiResendPeriodically`, `overlayEnabled`,
     `pageLabels`, `panelTheme`, `processDivision`, `rackMapping`, `scrollToModule`, `textScrolling`.
   - Orestes-One adds `midiInput`, `midiOutput`, `midiCtrlOutput`.
   - Pylades adds `receiving`, `sending`, `ip`, `txPort`, `rxPort`.
   - Pylades keeps the `midi…` key names, which is correct for sharing code. A test now pins this list
     (see the recommendations).

## Findings

### Q3. Pylades: `receiving` and `sending` are never initialised in a new module

**Where.** Declared at [Pylades.cpp:321-323](../../src/Pylades.cpp#L321-L323) without an initialiser.
Only `dataFromJson()` sets them ([:1804-1805](../../src/Pylades.cpp#L1804-L1805)); `onReset()` does not.

**Problem.** A module added from the browser has `receiving` and `sending` set to whatever was in that
memory. The receive and send buttons toggle the flags (`receiving ^= true`), so if a flag starts as
`true`, the first press turns it off. The lights show the wrong state. And `dataToJson()` saves the
value, so when the patch is reopened, `dataFromJson()` calls `receiverPower()`. That opens a UDP port
on every network interface, without the user ever having turned the receiver on. Phase 3 R5 and R6 show
what that port exposes.

**Evidence.** Test "a new module's saved state doesn't depend on leftover memory" builds the module
twice, once in zero-filled and once in `0xFF`-filled memory, and compares `dataToJson()`. The results
differ only in `"receiving"` and `"sending"`.

**Suggested fix.** Use `bool receiving = false; bool sending = false;`. Also decide whether Initialize
should turn them off (see Q5).

### Q1. Orestes-One: `scrollToModule` is never initialised or reset

**Where.** Declared at [OrestesOne.cpp:407](../../src/OrestesOne.cpp#L407). Pylades sets it in
`onReset()` ([Pylades.cpp:482](../../src/Pylades.cpp#L482)); Orestes-One's `onReset()`
([OrestesOne.cpp:490-535](../../src/OrestesOne.cpp#L490-L535)) does not. The feature commit `5fd3e7f`
changed both modules but added the reset only to Pylades.

**Problem.** In a new Orestes-One module, "Scroll to selected module" can start on, depending on
leftover memory. Initialize doesn't turn it off.

**Evidence.**
- Test "Initialize resets scroll-to-module": the flag stays `true` after `onReset()`.
- Test "a new module's saved state doesn't depend on leftover memory": only `"scrollToModule"` differs.
- Both tests pass for Pylades.

**Failure scenario.** A user adds Orestes-One and, sometimes, the rack view jumps to each module chosen
on the E1. Initialize doesn't stop it.

**Suggested fix.** Add `scrollToModule = false;` to `onReset()`, as Pylades does, or give it an
initialiser.

### Q2. Pylades: full scale is 0–16384; Orestes-One uses 0–16383

**Where.** `setLimits(0, 16384, -1)` at [Pylades.cpp:303, 441](../../src/Pylades.cpp#L303). Orestes-One
uses `128 * 128 - 1` and `16383` ([OrestesOne.cpp:349, 474](../../src/OrestesOne.cpp#L349)). This was
introduced by `26fb629`, in a commit described as renaming variables.

**Problem and fix.** See phase 3 R7, where the TouchOSC layout's 16535 makes this worse. Use one shared
constant for both modules.

**Evidence.** Test "a mapped parameter's full scale is 14-bit (16383)" fails for Pylades and passes for
Orestes-One.

### Q4. After sending a value, Pylades forgets the controller's last value; Orestes-One doesn't

**Where.** The NPRN adapters' `setValue()`:
- Pylades ([Pylades.cpp:270-277](../../src/Pylades.cpp#L270-L277)) sets `valuesNprn[nprn] = -1` after a
  value is sent ("Assume OSC client will assign its control to the value we just sent").
- Orestes-One ([OrestesOne.cpp:320-324](../../src/OrestesOne.cpp#L320-L324)) keeps the last received
  value.

This was also introduced by `26fb629`.

**Effect.** `valuesNprn[nprn]` holds "the last value the controller sent", and three things use it:

1. **Not echoing the controller's own value back** (`value == valueNprnIn` in `setPackedNPRNValue()`).
2. **Whether an incoming value counts as a change.** This drives the receive light and the return value
   of the inbound handler.
3. **The learn condition** (`valuesNprn[nprn] != value`).

After feedback is sent, the two modules differ:
- In Pylades, the next incoming value always counts as a change, and learn accepts it.
- In Orestes-One, an incoming value equal to the controller's previous one doesn't count.

The mapped parameter still follows in both modules, because the adapters use the timestamp
(`valuesNprnTs`), not the change flag. So the visible difference is limited to learn, the receive light,
and the echo check.

**Question for the maintainer.** Which behaviour is intended? Pylades' version looks deliberate. If it
fixed a problem seen with TouchOSC, the same problem may exist with the E1. Whichever is chosen should
be the one behaviour in shared code.

### Q5. Intended or harmless differences, and dead code

**Intended differences: keep these.**

| Area | Orestes-One | Pylades |
| --- | --- | --- |
| Transport | MIDI input queue, two MIDI outputs (values; Lua/control updates) | OSC receiver (UDP, own thread), OSC sender |
| Outbound gating | Always sends (MIDI output with no device does nothing) | Sends only when `sending` is on |
| Module change message | Display name only, truncated for the E1 | Module key and display name |
| Panel | MIDI device choosers | IP and port fields, send/receive buttons and lights |
| Wording | "MIDI", "NPRN", `nprn%03d` | "OSC", "FDR", `FDR%03d` |

**Questions: differences that may or may not be intended.**
- **Initialize and transport settings.** Orestes-One's `onReset()` resets the MIDI device selections, as
  Rack's own MIDI modules do. Pylades' `onReset()` leaves `receiving`, `sending`, `ip` and the ports
  alone, and the sockets stay open. Keeping the network settings may be intended. It should be a
  decision, though, and together with Q3 it means Initialize never turns the receiver off.
- **Persistence key names.** Pylades saves `midiIgnoreDevices` and `midiResendPeriodically` under their
  MIDI names. That is correct; it keeps the keys the same in both modules. Renaming them would break
  existing Pylades patches.

**Dead or inconsistent code (minor).**
- `OSCMSG_MODULE_START` and `OSCMSG_MODULE_END` ("/pylades/moduleMeowMory/…",
  [Pylades.hpp:14-15](../../src/Pylades.hpp#L14-L15)) are never used.
- `OrestesOneWidget.cpp:331` uses `lights[0]`, while Pylades uses `lights[LIGHT_APPLY]`. Both are
  correct, because `LIGHT_APPLY` is 0 in Orestes-One, but the named constant is safer.
- `MapModuleBase.hpp` defines `MapModuleBase`, `CVMapModuleBase` and the `Map*Slider`/`Map*Label` menu
  widgets from MIDI-CAT. Neither module uses them; only `MapModuleChoice` and `MapModuleDisplay` are
  used. They are leftovers from the upstream code, and a shared base would replace them.

## Recommendations: share the common code

### Why

The two modules are maintained by copy and paste, and three of the five findings above come from
exactly that:
- Q1: a line added to one copy only.
- Q2 and Q4: behaviour changed in one copy, inside a rename commit.
- R5 (phase 3): a range check lost in the rewritten copy.

Every fix from phases 1–3 in shared code also has to be made twice:
- T1, T3, T7, T8, T9 (phase 1)
- P1–P10 (phase 2)

About 1,340 lines of module logic and 1,060 lines of widget code are identical in both modules. Moving
them into one place would mean that:
- a fix or feature is written, reviewed and tested once;
- the differences that remain are, by construction, only the transport;
- each module's own code shrinks to about a fifth of its current size, which makes the threading rules from phase 1 easier to
  check.

### Target structure

```
src/mapping/
  MappingModule.{hpp,cpp}     struct MappingModule : Module — everything the two modules share:
                              paramHandles, NPRN adapters, valuesNprn, learn, the process() mapping
                              loop, module apply, rack mapping, page labels, commands, persistence
  ControllerLink.hpp          the outbound interface a transport implements (below)
  MappingLibrary.{hpp,cpp}    library file read/write, factory fallback, import/export
  MappingModuleWidget.hpp     template <class TModule> widget: display, map choices, context menus
src/OrestesOne.cpp            struct OrestesOneModule : MappingModule — MIDI ports, E1 SysEx/Lua link,
                              SysEx and NRPN decoding, transport JSON
src/Pylades.cpp               struct PyladesModule : MappingModule — OSC sender/receiver, OSC link,
                              OSC decoding, network settings JSON
```

**Outbound: one interface, two implementations.** These are the operations both output classes already
provide:

```cpp
struct ControllerLink {
	virtual ~ControllerLink() {}
	// false if not sent (unchanged, echo of the controller's own value, or link off)
	virtual bool sendValue(int nprn, int value, int lastReceived, bool force) = 0;
	virtual void sendControlUpdate(int nprn, const std::string& name, const std::string& displayValue) = 0;
	virtual void beginModuleChange(const std::string& key, const std::string& displayName, math::Vec pos,
	                               int maxNprn, const std::array<std::string, MAX_PAGES>& pageLabels) = 0;
	virtual void endModuleChange() = 0;
	virtual void sendModuleList(const std::vector<RackMappedModuleListItem>& modules) = 0;
	virtual void sendVersion(const std::string& version) = 0;
	virtual void forgetSentValues() = 0;   // today's E1MidiOutput::reset() / OscOutput::reset()
};
```

Orestes-One's `E1MidiOutput` and Pylades' `OscOutput` become `E1Link` and `OscLink`. Their bodies stay
as they are today. A virtual call per sent message costs nothing measurable at these rates.

**Inbound: decode in the transport, act in the base.** Each transport only decodes its bytes or messages
and calls into the base:

```cpp
bool onControllerValue(int nprn, int value);    // range check, learn, valuesNprn — written once
void onCommand(ControllerCommand cmd, const CommandArgs& args = {});
// ControllerCommand: Next, Prev, Select (pos), ListModules, ResetParameter (nprn), Resend,
//                    ApplyModule, ApplyRackMapping, VersionPoll
```

Some fixes then become one-place changes:
- The NRPN range check (R5) moves into `onControllerValue()`, so no transport can omit it.
- The pending-command flags become one `std::atomic<uint32_t>` bit set, which fixes T9 once.
- The transports keep only what is truly theirs: SysEx length checks (R1, R2) and OSC argument checks
  (R6).

**Persistence.** `dataToJson()` and `dataFromJson()` move to the base. They call
`virtual void transportToJson(json_t*)` and `transportFromJson(json_t*)` for the transport keys. All
existing keys must keep their names, including Pylades' `midi…` keys; old patches depend on them. The
new test "saves the shared patch keys plus its transport's own" pins the list.

**Library.** `MappingLibrary` holds the library and its file. Several phase 2 fixes belong there and
are easier to make in one small class:
- P2, P3: validate before replacing; never write over a file that failed to load.
- P9: atomic write.
- P5: one instance per file, shared by modules.

**Widget.** Rack needs concrete types for `createModel<TModule, TModuleWidget>()`, so the shared widget
is a template on the module type. The wording ("MIDI"/"OSC", "nprn"/"FDR", panel title) comes from a
small traits struct. The transport panel and menu entries come from two virtual hooks
(`addTransportWidgets()`, `appendTransportMenu(Menu*)`).

**Stage 7 built it as a plain base class**, `MappingWidget` (`src/mapping/MappingWidget.{hpp,cpp}`), not a
template: `createModel<>()` gets each module's own small widget class, which derives from it. The wording
comes from `MappingModule::wording()`, and the transport's panel work from `stepTransport()`.

**Why a base class rather than templates (CRTP).** Rack modules are normally plain classes with virtual
methods, and a non-template base keeps the 1,500 shared lines in a `.cpp` file, where they compile once
and read like today's code. A template would move them into headers. The speed difference is not
measurable at controller message rates.

**Trade-off: upstream lineage.** Porting a later MIDI-CAT fix means applying it to `MappingModule`
instead of to two files. That is less work, but the code no longer lines up with MIDI-CAT file for file.
The modules have diverged from MIDI-CAT a lot already (NPRN, libraries, page labels), so little is lost.

### Migration: small, behaviour-preserving steps

Each step is one PR. Every step must keep the existing tests passing for both modules:
- the persistence, protocol and parity tests;
- the TSan stress tests.

Patch and library formats must not change.

0. **Decide the drift first.** Q2 (16383 or 16384), Q4 (forget the controller's value after sending or
   not), and Initialize vs transport settings (Q5). Sharing the code forces one behaviour for each.
   Fix Q1 and Q3 (one line each), so the base starts from correct defaults.
1. **Shared constants and the NPRN adapter.** One `CONTROLLER_VALUE_MAX`. One adapter, which talks to a
   `ControllerLink&` (the two adapters differ only in which output they call).
2. **Extract `MappingLibrary`.** This is the largest self-contained piece, and the phase 2 tests already
   cover it on both modules.
3. **Introduce `ControllerLink`.** Turn `E1MidiOutput` and `OscOutput` into `E1Link` and `OscLink`,
   while the modules are still separate.
4. **Introduce `MappingModule`.** Move the identical members and functions into it. The inbound paths
   call `onControllerValue()` and `onCommand()`.
5. **Move persistence into the base**, with the transport hooks.
6. **Template the widget.**
7. **Restructure the tests.**
   - Shared-logic tests run once against `MappingModule` with a `FakeLink` that records outbound calls.
   - Protocol tests target `E1Link` / `OscLink` and the decoders directly.
   - The parity tests become unnecessary once there is nothing left to compare. Keep the persistence
     key test.
   - This also removes the need to `#include` the module `.cpp` files in the tests.

Steps 1–3 are worthwhile even if the later steps never happen. CI builds Windows and Linux, which have
not been built locally (see AGENTS.md), so each step should go through CI before the next one starts.

**Expected size afterwards.** About 1,500 lines in `MappingModule`, 300–400 per module for transport and
decoding, and about 1,100 in the shared widget plus 50–100 per module. That replaces roughly 7,000 lines
in the four module and widget files today.

## Reproducing

```sh
RACK_DIR=~/Projects/Rack-SDK make test
RACK_DIR=~/Projects/Rack-SDK make -C tests run FILTER=parity   # only this phase's tests
```

The parity checks are in `tests/parity_cases.hpp`. `tests/test_orestes_persistence.cpp` and
`tests/test_pylades_persistence.cpp` each define a small traits struct for their transport (how to feed
in a controller value, which patch keys are transport-only) and register the same cases.

The "leftover memory" test constructs each module with placement `new` in memory filled with `0x00`,
and again with `0xFF`, and compares the saved state. Any member that a new module leaves uninitialised
shows up as a difference.

At `39eb6dd` plus these tests: 78 passed, 32 known bugs (4 of them from this phase), 0 failed.
