# Code review, phase 7: the Electra One preset

## What was reviewed

The copy of the Electra One preset in `electra-one/`, taken from the controller (bank 2, slot 6) on
2026-12-23:

| File | What it is |
| --- | --- |
| `preset.json` | "VCV Rack 2 v2.1.5": 8 pages, 31 groups, 262 controls |
| `main.lua` | 1,295 lines |
| `data.json` | Saved settings |
| `overrides.json` | Device port |

The folder has no test files (`main-tests.lua`) and no `router.lua`. It was not yet committed when this
review was written, so this report cites `main.lua` by line number only. It has been committed since.

The review was read-only. Nothing in `electra-one/` was changed, and nothing was sent to the controller.
I checked every Lua call and preset field against the firmware-generated reference in
`electra-one/.electra/reference/`. References like "trap 23" or "§3.1" point to
`electra-one-preset-lua-agent-reference.md`.

### Method

**A local harness ran `main.lua`.** Lua 5.5 (the controller runs 5.4; `main.lua` uses nothing that
differs between them) loaded `main.lua` with stand-ins for the controller API. The stand-ins follow the
reference:
- `controls.get` and `groups.get` raise an error for an id that doesn't exist (trap 12).
- `SysexBlock:peek` raises past the end (§8.1).
- `parameterMap.set` silently does nothing for a parameter with no map entry (trap 20).
- Loading follows the order in §3.1: main chunk, then the initial pass over every value function, then
  `onReady`.

The control, group and page ids come from `preset.json`. The harness then fed in Lua commands and SysEx
formatted exactly as `src/OrestesOne.cpp` builds them. This shows what the preset does under the
reference's rules. It isn't a run on the hardware, and items that need one are marked.

**Plugin side:** a new test in `tests/e1_preset_cases.hpp` (one `KNOWN_BUG`, for E1).

## Summary

| # | Finding | Effect | Evidence |
| --- | --- | --- | --- |
| E1 | Automap gives NRPNs that the preset has no control for | A module's 37th parameter (and 74th, …, and everything past the 221st) never appears on the E1; NRPNs 223-291 can address the preset's own module-grid and settings controls | Plugin test (`KNOWN_BUG`), `preset.json`, factory library |
| E2 | Every setting starts **off** on a slot with no saved settings | A new install has pot gestures, double-tap reset and list reload all disabled, despite the defaults in `main.lua` | Harness, §3.1 step 7 |
| E3 | Control 121 (page 4, knob 9) sends `nrpn`; the other 215 parameter controls use `virtual` | That knob doesn't follow Rack, sends each change twice, and double-tap reset skips it | `preset.json`, harness |
| E4 | A `"` or a `\x`-style escape in a page label or module name breaks the Lua command (phase 3 R3, seen from the preset) | The label or module change is lost on the E1, with an error in its log | Harness |
| E5 | The "SAVE TO E1" pad sends CC parameter 325 | Every save also sends a CC message to Rack | `preset.json` |
| E6 | `midi.onSysex` doesn't check the message length | A short `00 7F 7F 00` SysEx raises a Lua error | Harness |
| E7 | The next-page hint is off by one | No "next page" hint when the next page has only its first control mapped | Harness |
| E8 | Minor issues, listed under the heading below | | |
| E9 | No `main-tests.lua` | Nothing checks the preset after a change | Folder |

### Already correct

- **Upload safety.** Every file is 7-bit ASCII. `preset.json` parses, and its control ids are unique.
- **Parameter controls.** All 215 `virtual` controls (pages 1-6) use parameter number = control id − 2,
  the mapping `sendE1ControlUpdate()` assumes (`id + 2`), with a 0..16383 range. No two controls share a
  parameter.
- **Names and ids.** Every `function`/`formatter` that `preset.json` names exists in `main.lua`. Every
  control, group and page id the Lua uses exists: the harness would have raised otherwise, and it ran
  the module change, module grid, settings page and page-hint code.
- **SysEx to the plugin.** Every message `main.lua` sends matches what `parseE1SysEx()` expects:
  - packed NRPN `00 msb lsb msb lsb`
  - commands `01 01` to `01 09`
  - module select with length-prefixed `%g` strings
  - reset with a 14-bit NRPN
- **Values from the plugin.**
  - A packed NRPN, up to 299 at full scale, decodes to a valid parameter number and value, so
    `parameterMap.set` never raises.
  - NRPNs with no control are silently ignored.
  - The plugin's writes have origin `LUA`, so `parameterMap.onChange` returns at once and nothing echoes
    back.
- **Version check.** Accepts any `2.1.x`, including CI builds (`2.1.10-abc1234`). Rejects `2.2.0`,
  `3.1.6`, `12.1.0` and `2.1`. The current plugin (2.1.10) and preset (`E1_PRESET_VERSION` 2.1.6)
  are compatible.
- **Module grid.** Built correctly from the plugin's sorted list:
  - rows break on a new y position;
  - at most 6 × 5 buttons are shown;
  - the row and column faders page through it;
  - the current module is highlighted.

  Rack 2 places modules at `RACK_OFFSET` (x ≥ 30000, y ≥ 38000), so the code's use of `0, 0` to mean
  "Rack Mapping" never matches a real module.
- **Pot gestures.** `events.onPotTouchChange` is the non-deprecated callback, and its 1-based pot id is
  converted. `preset.userFunctions` entries are called with no arguments, which the handlers allow.

## Findings

### E1. Automap gives NRPNs the preset has no control for

**Where.**
- Plugin: `OrestesOneModule::learnParamAutomap()` ([OrestesOne.cpp:1286-1296](../../src/OrestesOne.cpp#L1286-L1296)),
  called by `moduleBind(m, …, true)` for each parameter index.
- Preset: the control layout in `preset.json`.

**Problem.** The preset has 36 controls per page on pages 1-6. Control id N shows NRPN N − 2, and ids
1, 38, 75, 112, 149 and 186 are the pages' label **groups**, not controls. So the NRPNs it can show are
**0-220, except 36, 73, 110, 147 and 184**.

Automap sets NRPN = parameter index, up to `MAX_NPRN_ID` (299). For an automapped module:
- parameter 36 (the 37th) gets NRPN 36, with no control, and the same goes for 73, 110, 147 and 184;
- parameters from 221 on have no control at all.

Their packed-NRPN feedback hits no map entry and is dropped (trap 20), so they can't be seen or turned
on the E1.

**Control updates.** The plugin also sends a control update (`F0 00 21 45 14 07 <id> {json} F7`) to
control id NRPN + 2. For NRPN 36, 73, … that id is a page's label group. For NRPN 223-258 and 272-291
it is one of the preset's own controls: the module-grid buttons (225-254), the recent-module buttons
(255-258), the row/column faders (259, 260), or the settings pads (274-293). The update sets that
control's name and makes it visible.

**Evidence.**
- New test `Orestes-One E1 preset: automap only gives NRPNs the preset has a control for` (`KNOWN_BUG`):
  automapping a 40-parameter module gives parameter 36 NRPN 36.
- The shipped factory library avoids these NRPNs everywhere: none of its 72 modules with more than 36
  parameters uses 36, 73, 110, 147, 184 or anything above 220. The layout is known; only automap ignores
  it.

What a control update does to a group or a settings control isn't in the reference corpus, which
doesn't cover the controller's SysEx implementation. That part needs a check on the hardware.

**Failure scenario.** A user automaps a module with 40 parameters. Its 37th parameter is missing from
page 1 and page 2 starts with the 38th. The user can't tell where the 37th went.

**Suggested fix.** In the plugin, let automap skip the NRPNs the preset doesn't show. Slot `i` would
get the `i`-th showable NRPN: `i + i / 36`, stopping after 216 parameters. The plugin defines the
contract and sends both messages, so the fix belongs there. A plugin-side guard in
`sendE1ControlUpdate()` against ids above 222 would stop the overwriting as well.

**Fix (stage 6).** As suggested, in both modules: automap gives parameter `i` NRPN `i + i / 36`, and none
from parameter 216 (`AUTOMAP_PAGE_CONTROLS`, `AUTOMAP_MAX_PARAMS` in `RSBATechModules.hpp`). The test above
is now a `TEST`. The guard in `sendE1ControlUpdate()` was not added.

### E2. Every setting starts off on a slot with no saved settings

**Where.** The `toggleX` functions (`main.lua` from line 1146), the defaults (lines 63-71) and
`loadSettingsOnE1()` (lines 1211-1246).

**Problem.** When a preset loads, step 7 of §3.1 calls every Lua function named by a control value,
passing the value the parameter map holds. On a fresh load that is the bottom of the range: `offValue`
0 for the settings pads. So all nine `toggleX(…, 0)` run before `onReady` and set every setting to
`false`.

`onReady` then calls `loadSettingsOnE1()`. `recall()` restores saved values when `data.json` exists. When
it doesn't, `recall()` leaves the table empty (§28), so everything stays off. The defaults of `true`
in lines 63-71 never take effect.

**Evidence.** In the harness with no `data.json`, the settings page writes 0 to all nine settings
parameters (312-320). Without the initial pass it writes 127 to all of them.

The slot reviewed here has a `data.json`, mostly `false`. That is consistent with this behaviour, but it
may also be the user's choice.

**Failure scenario.** A user installs the preset and touches pots 1, 2 and 3 to go to page 1. Nothing
happens, and double-tap reset does nothing either. It all works only after they turn each setting on
and press SAVE TO E1.

**Suggested fix.** Have the toggles ignore calls before `onReady`: a `local ready = false`, set to
`true` at the end of `onReady`, with `if not ready then return end` at the start of each toggle. Or
set the pads' map values from the restored settings in `onReady` with `parameterMap.updateValue`.
Confirm with a `main-tests.lua` case (E9).

### E3. Control 121 sends `nrpn` instead of `virtual`

**Where.** `preset.json`, control 121: page 4, knob 9, parameter 119, message type `nrpn`. The other 215
parameter controls are `virtual`.

**Problem.**
- **No feedback.** The plugin's feedback for NRPN 119 is written to `(PT_VIRTUAL, 119)` (`main.lua`
  line 219). That entry doesn't exist (trap 20), so the knob never follows Rack.
- **Each turn is sent twice.** The firmware sends a real NRPN on port 1, and `parameterMap.onChange`
  also sends the packed SysEx. The plugin takes both, through `midiNPRN()` and `parseE1SysEx()`.
- **No double-tap reset.** `doResetVCVRackControl()` only resets type-0 (`virtual`) messages (line 518),
  so double-tap reset skips this knob.

**Evidence.**
- `preset.json`.
- In the harness, the one parameter write with no map entry during `resetControls()` is parameter 119.

**Suggested fix.** Change control 121's message type to `virtual` in the preset editor. It looks like a
slip in the editor.

### E4. Quotes and escapes in names break the preset's Lua commands

This is phase 3's R3 seen from the E1 side.

**Where.** The plugin builds `changeE1Module("<name>", …)`, `changePageLabel("<label>", n)` and
`mappedMI("<name>", y, x)` without escaping ([OrestesOne.cpp:100-153](../../src/OrestesOne.cpp#L100-L153)).

**Evidence.** In the harness:

| The plugin sends | Result |
| --- | --- |
| `changePageLabel("Env "A"", 1)` | `')' expected near 'A'` |
| `changePageLabel("dir\x", 2)` | `hexadecimal digit expected` |
| `changePageLabel("C:\temp", 1)` | Compiles, but the label contains a tab |

A command that doesn't compile is dropped by the E1, with an error in its log. A dropped
`changeE1Module` skips `window.stop()`, so the screen doesn't freeze. It also skips `resetControls()`,
so the previous module's names stay on any control the new module doesn't map. A dropped
`endChangeE1Module` can't happen, because it has no arguments.

**Suggested fix.** Phase 3's R3: escape `\` and `"` in the plugin, and drop control characters. The
preset can't defend against it.

### E5. The "SAVE TO E1" pad sends CC parameter 325

**Where.** `preset.json`, control 293: message type `cc7`, parameter 325, device 1. The save itself runs
from `parameterMap.onChange` (`main.lua` line 234), which matches `parameter == 291`, that is, control
id 293 − 2.

**Problem.** The other settings pads use type `none`. A `cc7` message is a real control change, so each
press sends a CC on port 1, channel 1, to Rack. 325 isn't a valid CC number (0-127), and what goes on
the wire is unverified. A CC that the firmware masks to 7 bits would be CC 69, which an Orestes-One CC
mapping would pick up.

Also, `SETTINGS_SAVE_TO_E1_CONTROLLER_ID` (325, line 44) is never used. The save relies on the id
arithmetic.

**Suggested fix.** Make the pad `none` (parameter 325) with `"function": "saveSettings"`, and do the save
there instead of in `parameterMap.onChange`.

### E6. `midi.onSysex` reads past the end of a short message

**Where.** `main.lua` lines 206-221. The handler reads bytes 2-9 with `peek()` and doesn't check
`getLength()`.

**Problem.** `peek()` past the end raises `peek: index is outside of the SysexBlock` (§8.1). Any SysEx
with the `00 7F 7F 00` header that is shorter than 9 bytes, or any SysEx shorter than 4 bytes, raises a
Lua error from a device on any port or interface. The error is logged and the message is lost. Nothing
worse happens. The plugin always sends 10 bytes.

**Evidence.** Harness: a 6-byte `F0 00 7F 7F 00 F7` raises, while 10-byte messages, including NRPN 299,
are handled.

**Suggested fix.** Start the handler with `if sysexBlock:getLength() < 10 then return end`.

### E7. The next-page hint is off by one

**Where.** `showNextPageHint()`, `main.lua` line 584: `if ((pageNum * 37) < maxControllerId)`.

**Problem.** Page n+1 starts at NRPN 37n, so the test should be `<=`.

**Evidence.** In the harness, the hint on page 1 is hidden for `maxNprnId` 37 (one control mapped on
page 2) and shown for 38.

**Suggested fix.** `if (pageNum * 37 <= maxControllerId)`.

### E8. Minor issues

**Globals.** Some variables are global, though only the functions need to be. Created in functions:
`sysexBlock` (line 245), `out` (line 528), `newPageRow` and `newPageCol` (lines 902, 915). Created in
the main chunk: `validCombos`, `potStatus`, `doubleTouchWindow`, `onePotDoubleTouchWindow`,
`lastPotTouched` and `firstTime`. Found from the bytecode (`luac -l -l`). They don't collide with
anything today. Make them `local`.

**SysEx goes out on every interface.** `midi.sendSysex(PORT_1, …)` names no interface, so each command
goes out on every interface on port 1 (trap 23): USB device, USB host and DIN. Name the interface
the plugin is on, or send through the device (`devices.get(1)`) so the port setting in
`overrides.json` applies.

**`window.stop()` is held across callbacks.** `changeE1Module()` stops the display (line 307) and
`endChangeE1Module()` resumes it, which is a separate command from the plugin. The reference says never
to leave the display stopped across a callback boundary (§26.6). The timer resumes it after one second
if the end command doesn't arrive, which limits the damage.

**`timer.onTick` ignores `ticks`** (line 119). After a stall the countdowns run slow. That is harmless
for these timeouts, but it differs from §20.3.

**Comment and name drift.**
- The comment on line 240 says byte 4 is `0x01 Control update`, while the code sends `0x00`, which is
  correct.
- The preset is named "v2.1.5" while `E1_PRESET_VERSION` is 2.1.6.

**Unused code.** `firstTime`, `loadingMML` (set, never read), `prepareModuleGrid()`,
`SETTINGS_SAVE_TO_E1_CONTROLLER_ID`, and the dead "more than 6 modules" branch in
`mapGridToPageButtons()`. `createModuleGridPage()` already limits each row to 6.

**Port not checked.** `midi.onSysex` doesn't look at `midiInput`, so it takes the plugin's header from any
port and interface.

**Version control (resolved).** When this review started the preset wasn't in this repository; it
lived only on app.electra.one. `electra-one/` has since been committed with this report, which gives the
preset a history, makes reviews like this repeatable, and lets a change to the protocol touch both
sides in one commit. What remains is to keep it in step: copy it from the controller and commit it at
each preset release.

### E9. No tests on the controller

The folder has no `main-tests.lua`. The controller runs one on every push, and the reference corpus has
a test library for it (`electra-one-lua-tests-agent-reference.md`). Suggested first cases, each a few
lines:

1. Load with no saved settings, then check all nine settings are on (E2).
2. A packed-NRPN SysEx for NRPN 0 and 16383 moves control 2. NRPN 119 moves control 121 (E3).
3. Turning control 2 sends `00 7F 7F 00 00 00 <msb> <lsb>`.
4. `o1Version("2.1.10-abc")` hides the warning, and `o1Version("2.2.0")` shows it.
5. `changeE1Module(…, 37)` followed by `endChangeE1Module()` shows the page-1 hint (E7).
6. A short SysEx doesn't raise (E6).

Per `electra-one/CLAUDE.md`, the agent writes these cases, and only the person who has confirmed the
behaviour on the instrument marks one `approved`.

## Effect on the fix order (phase 6 summary)

- **E1** goes with the protocol fixes (R3 and others), because the plugin defines the contract.
- **E2, E3, E5, E6 and E7** are small preset edits that can ship together in one preset revision. A
  patch-level preset change doesn't need a new `E1_PRESET_VERSION` major.minor. E3 and E5 are field
  changes in the editor.
- **E9** should come first, so those edits have something to run against.

## Reproducing

```sh
RACK_DIR=~/Projects/Rack-SDK make test     # includes tests/e1_preset_cases.hpp (E1)
luac -p -l -l electra-one/main.lua | grep SETTABUP   # global writes (E8)
```

The Lua harness for this review (API stand-ins generated from `preset.json`, plus the scenarios behind
E2-E7) was kept outside the repository, because `electra-one/` was not yet committed when it was written.

`make test` at the end of phase 7: 86 passed, 0 failed, 39 known bugs (one new: E1).
