# Code review, phase 5: memory ownership

Reviewed: who owns each heap allocation in both modules, at commit `2b21ef8` (branch `v2.1.10`):

- **The mapping library:** `midiMap`, a `std::map` of raw `MemModule*`, each holding a
  `std::list<MemParam*>`. Every path that adds, replaces, deletes or clears entries.
- **Module lifetime:** constructors, `onReset()`, destructors.
- **Non-owning pointers:** `ParamHandle.module`, `RackParam.paramQuantity`, menu items holding
  `&module->midiParam[id]`.
- **Types that own raw pointers:** `MemModule`, `OscMessage`, `OscBundle`, `OscController`.
- **Widget and menu allocations.**
- **JSON ownership** in the widget actions not covered by phases 2 and 3.

The two modules have the same library and lifetime code (phase 4), so every finding here applies to
both.

Nothing in `src/` was changed. This document reports findings and suggests fixes; it does not apply them.

## Summary

| # | Finding | Effect | Evidence |
| --- | --- | --- | --- |
| M1 | The mapping library is never freed when a module is destroyed | About 1.1 MB leaked per module deleted, and per patch closed or loaded | Reproduced (test) |
| M3 | "Add module to library" saves other modules' mappings into the chosen module's entry | **Wrong mappings in the library**; wrong module name | Reproduced (test) |
| M2 | `expMemSave()` leaks when nothing is mapped | About 220 bytes per save | Reproduced (test) |
| M4 | `MemModule` owns raw pointers but can be copied | Double free if it is ever copied; not today | Code path traced |
| M5 | A context menu can outlive the module its items point into | Use-after-free in a narrow case | Code path traced |
| M6 | Unused code that hands out owning raw pointers | None today | Code path traced |

M3 is a logic bug, not a memory bug, but it is in the code this phase reviewed.

"Reproduced (test)" means a `KNOWN_BUG` in `tests/memory_cases.hpp` shows it, for both modules. Heap
leaks are measured from the process's bytes in use (`malloc_zone_statistics`), over many repetitions
or with the 893 KB factory library, so a leak stands out from allocator noise.

Suggested order of work: M3 (it corrupts users' libraries), then M1 and M2 (one or two lines each),
then M4. M5 and M6 can wait for the shared-code refactoring proposed in phase 4.

## What is already correct

- **Replacing and deleting library entries.** Every path that removes or replaces an entry deletes the
  old `MemModule`, and `~MemModule()` deletes its `MemParam`s:
  - `resetMap()`
  - `expMemDelete()`, `expMemPluginDelete()`, `expMemPluginDeleteAll()`
  - `expMemSave()` when it overwrites an entry
  - the widget's import and merge (`mergeMidiMapPreset_convert()`)

  The test "reloading the library frees the old one" loads the factory library five times with no
  growth. The one exception, a duplicate key inside one library file, is phase 2 P10.
- **The rack mapping** is a `MemModule` held by value. `reset()` deletes its parameters before refilling
  it.
- **Stored `ParamQuantity` pointers.** `midiParam[id].paramQuantity` (`rackParam` in Pylades) keeps a
  pointer into the mapped module after that module is deleted. It is only dereferenced inside
  `process()`, though, right after being reassigned from a live `ParamHandle`
  ([OrestesOne.cpp:643](../../src/OrestesOne.cpp#L643)). The menu sliders and labels that hold a
  `RackParam*` read only `min`, `max`, `slew` and the limits. `setMin()`/`setMax()` check the pointer
  for null but don't dereference it. So the stale pointer is never used.
- **`ParamHandle.module`.** Rack clears this pointer under the engine lock when the mapped module is
  removed. The module and widget code check `moduleId >= 0` (and the save menu also checks `module`)
  before using it.
- **JSON in the widget actions.** Each `json_loadf()` has a `DEFER` that frees it, and the undo entries
  take ownership of their JSON. The early returns that leak the undo state are phase 2 P10. The new test
  "patch load/save and library save/load free all their JSON" counts every jansson allocation through
  a patch load, patch save, library save and library load, and finds none left over.
- **Widgets and menus.** Every widget created is added to a parent, which then owns it. That includes
  the items collected in a `std::list` before being spliced into the parameter context menu
  ([OrestesOneWidget.cpp:845-875](../../src/OrestesOneWidget.cpp#L845-L875)). The sliders in
  `RSBATechModulesWidget.hpp` delete the `Quantity` they create, which is correct, because
  `ui::Slider` doesn't own its quantity.
- **`OscMessage`** has a deep copy constructor and assignment that clear first. (`OscBundle`'s
  assignment doesn't clear first; that is an existing known bug.)

## Findings

### M1. The mapping library is never freed when a module is destroyed

**Where.** `~OrestesOneModule()` ([OrestesOne.cpp:484-488](../../src/OrestesOne.cpp#L484-L488)) and
`~PyladesModule()` ([Pylades.cpp:452-456](../../src/Pylades.cpp#L452-L456)) only remove the parameter
handles. `midiMap` is a `std::map<…, MemModule*>`. Destroying a map of raw pointers frees the map's
nodes, but not the `MemModule`s or the `MemParam` lists they own.

**Evidence.** Test "destroying a module frees its mapping library": creating a module, loading the
factory library (759 modules) and destroying the module leaves **1,151 KB** allocated. Reloading the
library in a live module frees the old copy (test "reloading the library frees the old one"), so the
loss is in the destructor alone.

**When it happens.** Every module destruction:
- deleting the module;
- closing a patch, or loading another one, which destroys every module in the old patch;
- undo or redo steps that remove the module;
- quitting Rack, which doesn't matter.

A session that loads 20 patches, each with an Orestes-One and a Pylades, leaks about 45 MB.

**Suggested fix.** Call `resetMap()` in the destructor. Better, hold the entries by value or as
`std::unique_ptr` (see M4), so the map frees them itself.

### M3. "Add module to library" saves other modules' mappings into the chosen module's entry

**Where.** The loop in `expMemSave()` ([OrestesOne.cpp:1398-1412](../../src/OrestesOne.cpp#L1398-L1412),
[Pylades.cpp:1272-1289](../../src/Pylades.cpp#L1272-L1289)):

```cpp
if (paramHandles[i].module->model->plugin->slug != pluginSlug && paramHandles[i].module->model->slug == moduleSlug) continue;
```

**Problem.** The intent is to skip slots that belong to a different module. The condition skips a slot
only when the plugin differs **and** the module slug is the same, which almost never happens. As a
result:

- **Every other mapped module's slots are saved into this module's entry.** Their `paramId`s refer to
  the other module's parameters.
- **The entry takes the wrong names.** `pluginName` and `moduleName` come from the **last** slot saved,
  which may be another module.

The line has been there since the first port (`0c00abb`). Current MIDI-CAT has restructured this code,
so there is no upstream fix to compare against.

**Evidence.** Test "saving one module's mapping saves only that module's parameters": two stand-in
modules are added to the engine, and two parameters of `PluginA/VCO` and one of `PluginB/LFO` are mapped.
Saving `PluginA/VCO` stores 3 parameters, named `PluginB` / `LFO`.

**Failure scenario.** The save menu lists each mapped module separately, which shows that mapping
several modules at once is expected (for example, after "Apply rack mapping"). Saving one of them stores
the others' slots too. When that library entry is applied to the module later, those extra slots map
whatever parameters of this module have the same index, or nothing if the index is out of range. The
library file, and any per-plugin export made from it, then carries the error.

Mappings made with automap aren't affected, because automap clears every other slot first.

**Suggested fix.** Skip the slot when *either* slug differs:

```cpp
if (m->model->plugin->slug != pluginSlug || m->model->slug != moduleSlug) continue;
```

Also check `paramHandles[i].module` for null first, as the save menu does.

**Follow-up.** Libraries saved this way may already contain extra slots. Checking the shipped
`presets/*.json` files would show whether any entry has a `paramId` beyond its module's parameter
count. That check needs the plugins themselves, so it is not done here.

### M2. `expMemSave()` leaks when nothing is mapped

**Where.** [OrestesOne.cpp:1395, 1415](../../src/OrestesOne.cpp#L1395-L1415) and the same lines in
Pylades. `MemModule* m = new MemModule;` comes first, then `if (!hasParameters) return;`.

**Evidence.** Test "saving with nothing mapped does not leak": 20,000 calls leak 4,375 KB, about 220
bytes each.

**When it happens.** Only when "Add module to library" or automap runs for a module with no mapped
parameters. That is rare, so the effect is small.

**Suggested fix.** Allocate the `MemModule` after the check, or `delete m` before returning. With
`std::unique_ptr` (M4), the leak can't happen.

### M4. `MemModule` owns raw pointers but can be copied

**Where.** `struct MemModule` ([RSBATechModules.hpp:45-60](../../src/RSBATechModules.hpp#L45-L60)) owns
`std::list<MemParam*>` and deletes the entries in its destructor. It has no user-defined copy
constructor or assignment operator, so the compiler supplies ones that copy the pointers.

**Problem.** Any copy, for example `MemModule copy = *it->second;`, or passing one by value, deletes the
same `MemParam`s twice. No code copies one today. `rackMapping` is initialised as
`MemModule rackMapping = MemModule();`, a copy from an empty temporary that compilers elide. This is a
trap for future changes, including the refactoring proposed in phase 4.

**Suggested fix.** Hold parameters by value (`std::vector<MemParam>`), or as
`std::vector<std::unique_ptr<MemParam>>`. Make the library a
`std::map<key, std::unique_ptr<MemModule>>`, or hold the `MemModule`s by value. This fixes M1 and M2,
and P10's duplicate-key leak, by construction. If raw pointers stay, delete the copy constructor and
assignment operator (`= delete`), so that a copy is a compile error.

### M5. A context menu can outlive the module its items point into

**Where.** `extendParamWidgetContextMenu()` adds Orestes-One/Pylades items to **another module's**
parameter context menu ([OrestesOneWidget.cpp:845-875](../../src/OrestesOneWidget.cpp#L845-L875)).
`SlewSlider`, `MinSlider`, `MaxSlider`, `ScalingInputLabel` and `ScalingOutputLabel` hold
`&module->midiParam[id]`. Their `step()` reads it every frame while the menu is open.

**Problem.** If the Orestes-One or Pylades module is destroyed while that menu is open, the items read
freed memory. Rack normally closes menus on the next click. Destruction without a click (an undo hotkey,
or the controller loading a patch) would have to happen while the menu stays open. Not reproduced; it
would need the UI.

**Suggested fix.** Low priority. Items could hold the module pointer plus an index, and check that the
module is still in the engine (`APP->engine->getModule(id)`) before using it, as some Rack core menus do.
Or the shared widget from phase 4 could close its menus when the module is removed (`onRemove`).

### M6. Unused code that hands out owning raw pointers

- **`OscController`** (`src/OscController.cpp`, `src/osc/OscController.hpp`): `OscController::create()`
  returns a `new`-allocated fader, encoder or button, which the caller must delete. Nothing in the
  plugin calls it; `Pylades.hpp` only includes the header. It is compiled into the plugin.
- **`MapModuleBase` / `CVMapModuleBase`** in `MapModuleBase.hpp` (phase 4 Q5): unused, and they include
  their own `new`/`delete` of mapping state.

Neither does harm today. Removing them, or marking them unused, means a later change can't start
relying on their ownership rules by mistake.

## Tools added in this phase

- **`make -C tests asan`** builds the tests with AddressSanitizer into `tests/build/asan` and runs them.
  It reports use-after-free, double free and out-of-bounds access at the line where they happen.
  - **Result at `2b21ef8`:** 80 passed, 34 known bugs, exit code 0 (the heap-size tests are left out), and no new problems. It reports exactly the crashes that the known bugs from
    earlier phases describe: the `strlen` crashes from NULL strings (P1), out-of-range NRPNs (P7, R5),
    and missing OSC arguments (R6). All of them happen in forked children.
  - **Limit:** ASan doesn't see writes that stay inside the module object. For example, `valuesNprn[300]`
    landing in `valuesNprnTs[0]` (R5) is still caught only by the test's own check.
- **`make -C tests leaks`** (macOS) runs the normal test binary under the system `leaks` tool and lists
  memory that is still allocated but unreachable at exit. Known bugs and two intentional test leaks
  (the loopback receiver, test names) show up, so a report is expected.
  - **Result at `2b21ef8`:** 302,929 leaked blocks, 26.8 MB. Every leak comes from a known cause:
    - **M1:** the library entries of every test module that was destroyed with a library loaded. They
      appear as "ROOT CYCLE" (each `MemModule`'s parameter list is circular), allocated in
      `midiMapJSONToMidiMap()`. They are most of the bytes.
    - **M2:** 20,000 blocks per module from the leak test, allocated in `expMemSave()`.
    - **R4:** 100 blocks from the control-update leak test.
    - **Intentional:** test names kept for the whole run.

    No leak points to code that this or an earlier phase hasn't reported.
  - **Forked children:** the system tool stops forked child processes at exit, so `make leaks` sets
    `RSBATECH_TESTS_NO_FORK`. The crash tests, all of them known bugs, are then reported as "not run"
    instead of forking.

The heap-size tests (M1, M2, library reload) use the system allocator. They are left out of the ASan
and TSan builds, which replace it, and they run only on macOS.

## Reproducing

```sh
RACK_DIR=~/Projects/Rack-SDK make test
RACK_DIR=~/Projects/Rack-SDK make -C tests run FILTER=memory   # this phase's tests (and the phase 4 "leftover memory" one)
RACK_DIR=~/Projects/Rack-SDK make -C tests asan
RACK_DIR=~/Projects/Rack-SDK make -C tests leaks
```

The cases are in `tests/memory_cases.hpp`, registered for both modules by
`tests/test_orestes_persistence.cpp` and `tests/test_pylades_persistence.cpp`.

The M3 test adds two stand-in modules to the engine with fixed ids. Rack picks random ids otherwise,
which needs `random::init()`, and the test runner doesn't call it: `addModule()` then loops forever.

At `2b21ef8` plus these tests: 82 passed, 38 known bugs (6 of them from this phase), 0 failed.
