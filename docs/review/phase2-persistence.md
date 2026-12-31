# Code review, phase 2: saving and loading

Reviewed: patch save/load (`dataToJson`/`dataFromJson`), mapping library files (read, write, import,
export, factory library), the library menu actions in `OrestesOneWidget.cpp`/`PyladesWidget.cpp`, and the
plugin settings file (`pluginsettings.cpp`), at commit `59c1ae7` (branch `v2.1.10`).

Orestes-One and Pylades have the same persistence code apart from whitespace, the parameter array's name,
and Pylades' OSC settings. Every finding applies to both unless it says otherwise.

Nothing in `src/` was changed. This document reports findings and suggests fixes; it does not apply them.

## Summary

| # | Finding | Effect | Evidence |
| --- | --- | --- | --- |
| P3 | When a patch's library can't be read, the factory library is written over the user's library | **Data loss** | Reproduced (test) |
| P2 | Choosing a file with no mappings in it (e.g. a `.vcvm` preset) as the library empties the library and later overwrites that file | **Data loss** | Reproduced (test) |
| P1 | Missing or wrong-typed text fields in patches and library files crash Rack | Crash | Reproduced (test) |
| P7 | NRPN numbers from patches and library files are not range-checked | Crash / memory corruption | Reproduced (test) |
| P4 | Undo does not undo library changes (delete, import) | Undo silently does nothing | Reproduced (test) |
| P5 | Two modules sharing a library file overwrite each other's changes | Lost mappings | Reproduced (test) |
| P9 | Library files are rewritten in place, and write errors go unnoticed | Corrupt library after a crash or full disk | Code path traced |
| P8 | Library file I/O, and possibly a modal dialog, while the engine is locked | Audio dropout or freeze | Code path traced, timed |
| P6 | Rack mappings on NRPN 299 are dropped when saved | Lost mapping | Reproduced (test) |
| P10 | Small JSON and memory leaks | Minor | Code path traced |

"Reproduced (test)" means a `KNOWN_BUG` test in `tests/persistence_cases.hpp` shows it, for both modules.
Tests that crash run in a forked child process, so the crash is reported without ending the test run.

Suggested order of work: P3 and P2 (they destroy users' own mappings), P1 and P7 (crashes from a
hand-edited or damaged file), then P9, P4, P5, P8, P6, P10.

## How saving and loading work today

- **The patch** stores the module's settings, its current mappings (`maps`), page labels, the rack-level
  mapping, and the **absolute path** of the mapping library file. It does not store the library itself
  (`OrestesOne.cpp:1782-1785`).
- **The library** (`midimap-library.json`, about 893 KB with the factory mappings) is read by
  `dataFromJson()` every time the module state is loaded: opening a patch, loading a module preset, and
  every undo/redo of this module's changes.
- If the library can't be read, `createMappingLibraryFromFactory()` loads
  `presets/factory-midimap-library.json` and, if needed, saves a copy as the user's default library
  (`<Rack user folder>/presets/RSBATechModules/<module>/midimap-library.json`).
- **Every library change** (save mapping, delete, import, automap) rewrites the whole library file from
  memory (`expMemSaveLibrary()` → `saveMappingLibraryFile()`).

## What is already correct

- JSON objects that the code creates are passed with the `_set_new`/`_append_new` calls that take
  ownership, and every `json_loadf` is paired with a `json_decref` (in `DEFER` blocks). P10 lists the few
  exceptions.
- Array bounds are checked for map slots (`< MAX_CHANNELS`), page labels (`< MAX_PAGES`) and rack-mapping
  NRPNs. P7 covers the NRPNs that are not checked.
- Missing numeric fields fall back to 0 (`json_integer_value(NULL)`), and missing arrays are skipped
  (`json_array_foreach` on NULL does nothing). Only text fields crash (P1).
- A patch saved before page labels existed loads cleanly; `dataFromJson()` clears the module page labels.
  (The rack-mapping page labels are not cleared; that is the `MemModule::reset()` known bug.)
- The widget's `step()` loads the library when `midiMapLibraryFilename` is empty
  (`OrestesOneWidget.cpp:333-339`). This does not repeat every frame when loading fails, because
  `loadDefaultMappingLibraryFromPresetFolder()` always sets the file name.
- Round trips work: a patch saved and loaded again gives identical JSON, and a library saved and loaded
  again gives identical mappings (tests "patch state survives save and load", "library file survives save
  and load"). The factory library loads in full and is copied to the user's default library.

## Findings

### P3. The factory library is written over the user's library

**Where.** `dataFromJson()` ([OrestesOne.cpp:1973-1992](../../src/OrestesOne.cpp#L1973-L1992)) and
`createMappingLibraryFromFactory()` ([:2008-2022](../../src/OrestesOne.cpp#L2008-L2022)); Pylades
[Pylades.cpp:1855-1905](../../src/Pylades.cpp#L1855-L1905).

**Problem.** When the library named in the patch can't be read, `dataFromJson()` goes straight to the
factory library. It never tries the user's default library. Then:

1. **Library file missing.** For example, a patch made on another computer, whose library path doesn't
   exist here. `createMappingLibraryFromFactory()` checks `system::exists(midiMapLibraryFilename)`. That is
   the missing path, not the default library's path, so the check fails, and it saves the factory library
   **over the user's default `midimap-library.json`**. Every mapping the user made is replaced.
2. **Library file present but unreadable.** For example, a hand edit with a syntax error, or a file
   truncated by P9. The factory library is loaded into memory, but the file name still points at the
   user's file. The next mapping save, delete or import writes the factory library over it.

**Evidence.** Tests "a patch whose library is missing leaves the user's default library alone" and "a
library file with a syntax error is not overwritten" both find the factory mappings in the user's file.

**Failure scenario.** Open a patch someone else shared, or a patch from your old computer: your own
default library is silently replaced by the factory mappings.

**Suggested fix.** When the patch's library can't be read, try the user's default library next, and only
fall back to the factory library when there is no default library. Never write to a file that failed to
load: clear `midiMapLibraryFilename` (or remember that loading failed) so autosave can't overwrite it, and
tell the user. Fix the `exists()` check to test the default library's path.

### P2. A file with no mappings in it is accepted as the library

**Where.** `loadMidiMapFromLibrary()` ([OrestesOne.cpp:2096-2117](../../src/OrestesOne.cpp#L2096-L2117))
checks only that `"plugin"` is `"RSBATechModules"`. If there is no `data.midiMap`, it still clears the
library (`resetMap()`) and returns `true`. "Change mapping library file..." then makes that file the
library (`loadMidiMapLibrary_action`, [OrestesOneWidget.cpp:555-590](../../src/OrestesOneWidget.cpp#L555-L590)).

**Problem.** The file dialog offers "VCV Rack module preset (.vcvm)" (`LOAD_MIDIMAP_FILTERS`). A module
preset of Orestes-One or Pylades has the right `"plugin"` but no `midiMap`. Choosing one empties the
library in memory. The next mapping change then saves the library into the `.vcvm` file, replacing the
preset. A Pylades library is also accepted by Orestes-One and the other way round. That may be intended,
since the format is the same.

**Evidence.** Test "a file without a midiMap is rejected and the library kept": loading returns success
and the library goes from 2 modules to 0.

**Suggested fix.** Reject files without a `data.midiMap` array, without changing the current library. If
`.vcvm` files are only accepted for presets from old versions that stored the map in the module data,
check for that explicitly; otherwise remove `.vcvm` from the library filters.

### P1. Missing or wrong-typed text fields crash Rack

**Where.** `json_string_value()` returns NULL when the field is missing or is not a string. Assigning NULL
to a `std::string` crashes. Unchecked uses:

| Code | Field |
| --- | --- |
| [OrestesOne.cpp:2133-2138](../../src/OrestesOne.cpp#L2133-L2138), [:2153](../../src/OrestesOne.cpp#L2153), [:2170](../../src/OrestesOne.cpp#L2170) | Library entries: `ps`, `ms`, `pn`, `mn`, `l` (label), page labels |
| [OrestesOne.cpp:2101](../../src/OrestesOne.cpp#L2101) | Library `plugin` when it is not a string |
| [OrestesOne.cpp:1947](../../src/OrestesOne.cpp#L1947) | Patch: rack-mapping `label` |
| [OrestesOne.cpp:1910](../../src/OrestesOne.cpp#L1910), [:1965](../../src/OrestesOne.cpp#L1965) | Patch: page labels |
| [OrestesOne.cpp:1978](../../src/OrestesOne.cpp#L1978) | Patch: `midiMapLibraryFilename` when it is not a string |
| [Pylades.cpp:1806-1808](../../src/Pylades.cpp#L1806-L1808) | Pylades patch: `ip`, `txPort`, `rxPort`, read with no check at all |
| `mergeMidiMapPreset_convert()` in both widgets | Imported entries: `ps`, `ms`, then the same loader |

The same lines exist in Pylades (`Pylades.cpp:1790, 1828, 1846, 1859, 1984, 2015-2020, 2035, 2052`).

**Evidence.** Tests "a library entry with a missing field does not crash" and "a patch with a missing or
wrong-typed field does not crash": every case listed crashes with SIGSEGV.

**Failure scenario.** A hand-edited or hand-merged library file (users are invited to share and curate
mappings), an exported mapping edited in a text editor, or a patch edited by a script. Rack crashes while
opening the patch. Because the library is re-read on every patch load, a bad library crashes Rack every
time a patch with this module is opened.

**Suggested fix.** One helper, e.g. `std::string jsonString(json_t* j, const char* fallback = "")`, used
for every text field. Skip library entries without `ps`/`ms`.

### P7. NRPN numbers from patches and libraries are not range-checked

**Where.** `dataFromJson()` passes the patch's `nprn` straight to `setNprn()`
([OrestesOne.cpp:1879](../../src/OrestesOne.cpp#L1879)), and `expMemApply()` does the same with a library
entry's `n` ([:1543](../../src/OrestesOne.cpp#L1543)). `setNprn()` stores any value
([:339-342](../../src/OrestesOne.cpp#L339-L342)). On the engine thread, the NRPN adapter then reads
`valuesNprnTs[nprn]` and `valuesNprn[nprn]` (300 entries, [:308-309](../../src/OrestesOne.cpp#L308-L309))
and `setPackedNPRNValue()` writes `lastNPRNValues[nprn]` (300 entries, [:181-183](../../src/OrestesOne.cpp#L181-L183)).
Rack-mapping entries are range-checked on load; module maps and library entries are not. Pylades has the
same code ([Pylades.cpp:254-264](../../src/Pylades.cpp#L254-L264)).

**Evidence.** Test "an out-of-range NRPN in a patch is rejected": loading a patch mapping with NRPN
100000000 and running the adapter's `process()` crashes (SIGBUS). A value just past 299 doesn't crash at
once; it reads and **writes** neighbouring memory instead.

**Failure scenario.** A hand-edited library with a typo in an `"n"` value. Applying that module's mapping
corrupts memory on the audio thread.

**Suggested fix.** Treat NRPNs outside `0..MAX_NPRN_ID` as unmapped (`-1`) when loading patches and
library entries. Optionally also guard `setNprn()`.

### P4. Undo does not undo library changes

**Where.** "Delete module mappings", "Delete plugin mappings", "Clear all", "Import mappings" and "Import
from factory library" record an undo step with the module's `toJson()` before the change
([OrestesOne.cpp:1432-1490](../../src/OrestesOne.cpp#L1432-L1490),
[OrestesOneWidget.cpp:620-697](../../src/OrestesOneWidget.cpp#L620-L697)). The menu then saves the library
file ([OrestesOneWidget.cpp:1074-1075, 1097-1098](../../src/OrestesOneWidget.cpp#L1074)).

**Problem.** The module's JSON holds only the library's **file name**. Undo calls `dataFromJson()` with
the old JSON, which re-reads that file. The file already contains the change, so undo restores nothing.
Redo does nothing either. "Select mapping library" is the one library action whose undo works, because
there the file name itself changes.

**Evidence.** Test "undo restores a deleted module mapping": after deleting a module mapping, saving, and
loading the pre-delete state, the mapping is still gone.

**Suggested fix.** Either put the affected library entries into the undo step (a custom
`history::Action` that holds the removed or replaced `MemModule`s and re-saves the library on undo/redo),
or stop recording undo steps for these actions so users aren't misled.

### P5. Two modules sharing a library overwrite each other's changes

**Where.** Each module instance keeps its own copy of the library (`midiMap`) and rewrites the whole file
on every change (`saveMappingLibraryFile()`, [OrestesOne.cpp:2179-2213](../../src/OrestesOne.cpp#L2179-L2213)).

**Problem.** Two Orestes-One modules (or two Pylades modules) normally use the same default library.
Mappings saved from module A are written to the file, but module B's copy doesn't change. When B next
saves, it writes its copy, without A's mappings. The README advertises using several modules at once.

**Evidence.** Test "two modules sharing a library keep each other's changes": after A and then B save, the
file contains only B's new mapping.

**Suggested fix.** Before saving, re-read the file and merge (or apply only this module's change to the
file's contents). Alternatively, share one in-memory library between instances of the same module type,
or notify other instances to reload after a save.

### P9. Library files are rewritten in place, and write errors go unnoticed

**Where.** `saveMappingLibraryFile()` and `exportPluginMidiMap_action()` open the target with
`fopen(..., "w")`, which empties it first, then write with `json_dumpf()`
([OrestesOne.cpp:2195-2212](../../src/OrestesOne.cpp#L2195-L2212), [:1662-1676](../../src/OrestesOne.cpp#L1662-L1676);
[Pylades.cpp:2078, 1536](../../src/Pylades.cpp#L2078)). The return value of `fclose()` (in `DEFER`) is
ignored.

**Problem.**

- If Rack crashes or the disk fills during a save, the user's only library file is left empty or cut off.
  At the next load it can't be parsed, and P3 then replaces it with the factory library.
- Buffered data is written at `fclose()`. A write error there, such as a full disk, is reported as a
  successful save.
- The whole library (about 893 KB with the factory mappings) is formatted and written on the UI thread for
  every single mapping change.

**Suggested fix.** Write to `<file>.tmp`, check both `json_dumpf()` and `fclose()`, then `rename()` over
the real file. This is the same approach Rack's own `patch::Manager::saveAutosave()` takes.

### P8. Library file I/O, and possibly a modal dialog, while the engine is locked

**Where.** When state is loaded into an existing module (undo/redo of this module's changes, and loading a
module preset), `dataFromJson()` runs inside Rack's `moduleFromJson()`, which holds the engine's exclusive
lock. (Opening a whole patch does not: Rack creates the modules before adding them to the engine.) Inside
`dataFromJson()` the module reads and parses the library file, may write the factory copy, and on a write
error
`saveMappingLibraryFile()` opens a **modal** dialog (`osdialog_message`,
[OrestesOne.cpp:2208](../../src/OrestesOne.cpp#L2208)).

**Problem.** No module processes audio while the lock is held. Reading the factory library and writing its
copy took about 90 ms in the (unoptimised) test build, which is far longer than an audio block. That is a
dropout on every undo of this module's changes and every module preset load. A write-error dialog would
stop audio until it is dismissed.

**Suggested fix.** Don't touch the library file in `dataFromJson()`. Store the file name there, and load
the library from the widget's `step()` (on the UI thread, without the engine lock), as is already done
when the file name is empty. Replace the dialog in `saveMappingLibraryFile()` with a log message and an
on-panel status, or show it from the UI thread only.

### P6. Rack mappings on NRPN 299 are dropped when saved

**Where.** `dataToJson()` writes rack-mapping entries with `nprn < MAX_NPRN_ID`
([OrestesOne.cpp:1758](../../src/OrestesOne.cpp#L1758), [Pylades.cpp:1639](../../src/Pylades.cpp#L1639)),
but `dataFromJson()` accepts `nprn <= MAX_NPRN_ID` ([OrestesOne.cpp:1945](../../src/OrestesOne.cpp#L1945),
[Pylades.cpp:1826](../../src/Pylades.cpp#L1826)). `MAX_NPRN_ID` is 299, the last valid NRPN.

**Evidence.** Test "a rack mapping on NRPN 299 is saved".

**Suggested fix.** Use `<= MAX_NPRN_ID` in `dataToJson()`.

### P10. Small JSON and memory leaks

- The menu actions build the undo state with `toJson()` first and return early without freeing it when
  nothing changed: [OrestesOneWidget.cpp:580, 637, 684](../../src/OrestesOneWidget.cpp#L580) (load library,
  import, factory import), [PyladesWidget.cpp:644, 701, 749](../../src/PyladesWidget.cpp#L644), and
  `expMemDelete()` when the module isn't in the library ([OrestesOne.cpp:1433](../../src/OrestesOne.cpp#L1433),
  [Pylades.cpp:1310](../../src/Pylades.cpp#L1310)).
- A library with the same plugin/module twice leaks the first entry: `midiMap[key] = a` replaces the
  pointer without deleting the old `MemModule` ([OrestesOne.cpp:2173](../../src/OrestesOne.cpp#L2173),
  [Pylades.cpp:2056](../../src/Pylades.cpp#L2056)).
- `OrestesSettings::saveToJson()` uses `json_object_set` with newly created values, so each one leaks
  ([pluginsettings.cpp:15-25](../../src/pluginsettings.cpp#L15)), and `readFromJson()` replaces `mbModelsJ`
  without releasing the old one. The settings are only saved when the default panel theme changes, so this
  is minor. The `mb*` module-browser settings come from PackOne and appear unused in this plugin.

## Reproducing

```sh
RACK_DIR=~/Projects/Rack-SDK make test
```

The persistence tests (`tests/test_orestes_persistence.cpp`, `tests/test_pylades_persistence.cpp`, cases
in `tests/persistence_cases.hpp`) include `src/OrestesOne.cpp` and `src/Pylades.cpp` unchanged, give the
module a stand-in plugin and model, and point Rack's user folder at a scratch directory that is deleted
afterwards. At `59c1ae7`: 59 passed, 22 known bugs (18 of them from this phase), 0 failed.
