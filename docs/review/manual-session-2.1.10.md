# 2.1.10 manual session

The one manual session before the `v2.1.10` tag ([work-order.md](work-order.md), "Manual tests").
Everything else is checked by `make test`, the sanitizers, CI and the E1's own tests. Results are
recorded under each test as they are done.

## Set-up

- [x] Plugin built from 5dc6316 and installed into `Rack2/plugins-mac-arm64` (2026-12-24 16:00). Rack
  unpacks it at the next start.
- [x] E1 on bank 2 slot 6, preset "VCV Rack 2 v2.1.10" pushed 2026-12-24 (6 of 6 tests passed).
- [x] TouchOSC has `touchosc/Pylades v2.1.10.tosc` loaded.
- [x] Rack restarted after the install.

## Tests

### 1. Factory library in a fresh user folder (done)

**Method:**
- Quit Rack. Make an empty folder, for example `~/rack-fresh/plugins-mac-arm64/`, and copy
  `dist/RSBATechModules-2.1.10-mac-arm64.vcvplugin` into it.
- Start Rack on that folder:
  `"/Applications/VCV Rack 2 Pro.app/Contents/MacOS/Rack" -u ~/rack-fresh`
  (Rack Pro may ask you to log in again in a new folder.)
- Add Orestes-One. Open "Manage library mappings": the factory library's plugins are listed.
- `~/rack-fresh/log.txt` has no WARN about the library.
- Quit Rack and start it normally for the rest of the session.

**Results, 2026-12-24:** works. The factory library's plugins are listed. The log shows
`loadFactoryLibrary` loading `factory-midimap-library.json` and saving it as the default library, with no
warnings.

### 2. E1: values move both ways (done)

**Results, 2026-12-24:** turning an E1 knob moves the Rack parameter, and moving it in Rack moves the
knob. Orestes-One connects and the warning goes. Settings page title "SETTINGS v2.1.10 -> O1 V2.1.10".

### 3. TouchOSC with Pylades (R7) (done)

**Method:**
- TouchOSC shows v2.1.10 and connects to Pylades.
- Map a module and check values move both ways.
- Move a fader to the top and the bottom: the Rack parameter reaches its maximum and minimum. Set the
  parameter to its maximum in Rack: the fader goes to the top.

**Results, 2026-12-24:** works. TouchOSC shows v2.1.10 and connects, values move both ways, and the
fader's ends reach the parameter's minimum and maximum in both directions.

### 4. The learn hotkey doesn't duplicate the module (U1) (done)

**Method:** hover over Orestes-One and press Ctrl/Cmd+Shift+D. "Clear first" learn starts and no copy
of the module appears. Repeat on Pylades.

**Results, 2026-12-24:** works on both modules: learn starts and no copy appears.

### 5. A saved mapping survives a restart (done)

**Method:** map a module, save its mapping to the library, quit and restart Rack, select the module
again: the mapping is there.

**Results, 2026-12-24:** works on both modules: the mapping is still there after the restart.

### 6. Remapped L1 modules (done)

**Method:** select two of AudibleInstruments Tides, VultModules Spank, SurgeXTRack SurgeXTFXFlanger or
4msCompany Tapo. Each parameter that used to share a control (Tides 1 and 4, Spank 4 and 5, Flanger 0
and 6, Tapo 0 and 1) now moves on its own control.

**Results, 2026-12-24:** works. Tides (parameters 1 and 4) and Spank (4 and 5) each have their own
controls.

### 7. Settings start on, on a slot with no saved settings (E2) (done)

**Method:** put the preset in an empty E1 slot (no `data.json`), load it, open the Settings page: all
nine settings are on. Touching pots 1, 2 and 3 goes to page 1.

**Results, 2026-12-24:** works, on bank 3 slot 11.
- First attempt not counted: the slot was filled by a Send from the Electra One editor, whose project
  still held preset 2.1.6, so it showed the old bug (all nine off). The Send also wrote 2.1.6 into
  `electra-one/`, which was restored from git.
- A push of 2.1.10 to that slot also wrote this folder's `data.json` (slot 6's saved settings), so a
  second push wrote an empty `{}` `data.json`, which `recall()` reads as nothing saved. The log showed an
  empty settings table, and `main-tests.lua` case 1 passed with nothing saved (all nine expected on).
- Settings page: all nine on. Pots 1, 2 and 3 go to page 1.
- Before publishing: the editor's project for the preset still holds 2.1.6.

### 8. Page 4, knob 9 follows Rack (E3) (done)

**Method:** learn one parameter onto page 4, knob 9 (NRPN 119). Move it in Rack: the knob follows. Turn
the knob: the parameter moves once per step, not twice. Double-tap the knob: the parameter resets.

**Results, 2026-12-24:** works. The knob follows Rack, and a double-tap resets the parameter.

### 9. SAVE TO E1 sends nothing to Rack (E5) (done)

**Method:** watch the E1's port 1 in MIDI Monitor (or stoermelder MIDI-MON in Rack) and press SAVE TO
E1: nothing is sent. The setting is still saved (test 2's check covers that).

**Results, 2026-12-24:** works. Protokol showed nothing from the E1's port 1 when SAVE TO E1 was pressed.

### 10. Undo while audio plays (done)

**Method:** with audio playing, make a change that adds an undo step for the module (rename a slot,
or "automap all modules") and press Ctrl/Cmd+Z once: no dropout. Undoing it reloads the module's state
while the engine is locked (P8).

**First attempt, 2026-12-24 (not counted):** no dropout, but the change made was a mapping action, and
those add no undo step, so the undo did not reach the module. Noted by the maintainer: learning,
unmapping, applying a library mapping and saving a module's mapping add no entry to Rack's undo history.
Only slot and page renames, choosing the library, "automap all modules", deleting module or plugin
mappings and importing mappings do. No undo was removed in 2.1.10; whether to add it is a question for
later.

**Results, 2026-12-24:** works. A slot rename on Orestes-One, undone with one Ctrl/Cmd+Z while audio
played: the label went back, with no dropout.

### 11. Panels and menus (done)

**Method:** both modules in the light and dark themes look right, and every menu opens and reads right
(the stage 7 widget merge).

**Results, 2026-12-24:** works. Both themes and all menus look right on both modules.
- Noticed while testing: with a slot set to "Lower 50%", moving the Rack parameter past 50% makes the
  TouchOSC control show a value above 0.5, while turning the TouchOSC control only reaches 0.5. The
  position feedback is scaled into the slot's range and clamped (`ScaledMapParam::getValue()`), but the
  text is the parameter's own display string (`/fader/info`), so it shows the real value beyond the
  range. Inherited from MIDI-CAT and the same on the E1. Confirmed: the control's position is right (full
  travel maps to 0-50%, and it stays at the top when Rack goes past 50%); only the text is uncapped.
- The maintainer would like the text capped to the slot's range too. Nothing defined this case. It changes
  the shared feedback for both modules, so it is a change for after 2.1.10, not a release fault. To
  decide then: send the capped value's text, or the capped value with a marker that Rack is past the
  range (capping alone hides that the controller and Rack disagree).

### 12. Rename and undo (done)

**Method:** rename a slot and a page, then one Ctrl/Cmd+Z undoes each. A page label longer than 20
characters is cut at 20.

**Results, 2026-12-24:** works. A page rename is undone with one Ctrl/Cmd+Z, and a long label is cut at
20 characters. The slot rename and undo were done in test 10.

### 13. Pylades host field (done)

**Method:** type a host name longer than the field: the cursor stays in view, and a click places it.

**Results, 2026-12-24:** works. The cursor stays in view while typing a long host name, and a click places
it.

### 14. Library menu groups (done)

**Method:** with the factory library, "Manage library mappings" shows letter submenus (0-9, A-C, ...),
each plugin once.

**Results, 2026-12-24:** works. Letter submenus, each plugin once.

### 15. A parameter's menu with both modules in the rack (done)

**Method:** with an Orestes-One and a Pylades in the rack, right-click a parameter mapped by
Orestes-One, one mapped by Pylades and an unmapped one. A mapped parameter's menu has one section,
headed by the module that holds its mapping, with Re-map, slew, scaling (min and max) and "Go to mapping
module", and those items act on that module. An unmapped parameter has no section.

**First attempt, 2026-12-24 (wrong method):** the test asked for one parameter mapped from both modules.
Each mapping replaced the other, which is correct: Rack allows one mapping (`ParamHandle`) per parameter,
and the modules overwrite (`updateParamHandle(..., true)`). What stage 7 changed is the shared
parameter-menu code, which keeps the two modules' sections apart by module title.

**Second attempt, 2026-12-24 (wrong method):** the rewritten test expected a section from each module on
any parameter. The code adds a section only when that module holds the parameter's mapping, so a
parameter shows one section or none, as the maintainer pointed out.

**Results, 2026-12-24:** works. A mapped parameter's menu has one section, for the module that holds its
mapping, and an unmapped parameter has none.

## Afterwards

- [ ] Publish the E1 preset v2.1.10 on app.electra.one, after the plugin 2.1.10 is in the VCV library.
- [ ] CHANGELOG: the `## 2.1.10 Unreleased` heading becomes the release date.
- [ ] Tag `v2.1.10` and push, when asked.

## After 2.1.10

- Feedback text for a parameter moved past its slot's scaled range (test 11).
- Undo for learning, unmapping, applying a library mapping and saving a module's mapping (test 10).
- Send a renamed page label to the E1 and TouchOSC at once (and again on its undo); today it reaches them
  only when the module's mapping is loaded again (test 14). Link calls other than the module change and
  module list are made from the engine thread, so the UI would request it with a command bit.
