## 2.1.10 Unreleased

- Show In / Out prefix text on each MIDI Widget
- Page names you enter, reset or undo in Rack appear on the Electra One and TouchOSC straight away
- [FIX] Removed unused MIDI CTRL In widget
- [FIX] A mapping for a parameter a module no longer has (for example after a plugin update) is skipped instead of crashing Rack
- [FIX] Damaged or hand-edited patches and mapping libraries no longer crash Rack: missing text fields, out-of-range NRPNs and entries with more than 300 parameters are handled
- [FIX] A rack mapping on NRPN 299 is now saved with the patch
- [FIX] Short or malformed messages from the Electra One or TouchOSC are ignored instead of crashing Rack, and Pylades ignores NRPNs outside 0-299
- [FIX] Saving a module mapping no longer also saves other modules' mapped parameters into it
- [FIX] Memory leaks when removing the module, saving a mapping with no parameters, and sending control updates to the Electra One
- [FIX] Initialize now turns Pylades' sending and receiving off (the IP address and ports are kept), and resets Orestes-One's "scroll to module" option
- [FIX] Ctrl/Cmd+Shift+D starts "Clear first" mapping without also duplicating the module
- [FIX] Removed widget log messages written every time a module is added or removed
- [FIX] Your own mapping library is no longer replaced by the factory library when a patch's library file is missing (for example a patch from another computer) or can't be read. Rack uses your default library instead, and never saves over a file it couldn't read
- [FIX] Choosing a file without mappings (such as a module preset) as the mapping library no longer empties the library
- [FIX] Mapping libraries are saved through a temporary file, so a crash or full disk while saving can't leave the library empty or cut off
- [FIX] Several Orestes-One or Pylades modules using the same mapping library now share it, so mappings saved from one are no longer lost when another saves
- [FIX] Undo and redo now work for deleting module or plugin mappings, importing mappings, and "automap all modules"
- [FIX] Undo and loading a module preset no longer read the mapping library while Rack's audio engine is paused, which could cause an audio dropout
- [FIX] Pylades now uses the same 14-bit full scale (0-16383) as Orestes-One
- [FIX] Quotes, backslashes and line breaks in module names and page labels no longer break the commands sent to the Electra One
- [FIX] Orestes-One: a module change from the Rack panel no longer garbles a control update sent to the Electra One at the same moment
- [FIX] Orestes-One now forgets the Electra One's last value for a control once it sends that control a new value, as Pylades does
- [FIX] Pylades: turning sending or receiving off and on, or removing the module, while TouchOSC is in use can no longer crash Rack or stop Pylades receiving
- [FIX] Pylades sends to TouchOSC from its own thread, so sending no longer takes time from Rack's audio engine, and looking up the host name no longer freezes Rack. The send light now shows only when Pylades can send
- [FIX] Orestes-One: after selecting a module with more than about 15 mapped parameters, some Electra One sliders stayed at 0 while showing the right value text, and jumped when touched
- [FIX] Moving a control while a module is being selected no longer changes the new module's parameter to a value near its minimum, and a control no longer jumps to the value it had for the previous module
- [FIX] Resending every mapped parameter to the controller is spread over several steps, to avoid audio dropouts
- [FIX] Pylades' host field takes host names up to 253 characters (it was 15), and scrolls to keep the cursor in view
- [FIX] Orestes-One ignores an incomplete NRPN sequence sent as MIDI CCs, and MIDI system messages other than SysEx
- [FIX] Automap puts a module's parameters only on the controls the Electra One and TouchOSC layouts have (36 a page on 6 pages): the 37th parameter is no longer lost between pages, and parameters after the 216th are left unmapped instead of landing on the controllers' own buttons
- [FIX] Learning a control, unmapping or re-learning a slot, and the controller's module list and locate mode no longer touch Rack's panels or the mapping library from the audio engine, which could crash Rack
- [FIX] A previous, next, select or apply request from the controller can no longer be lost when two arrive close together
- [FIX] Renaming a mapped slot, learning a control, and applying a library mapping or the rack mapping no longer change a slot while Rack's audio engine reads it, which could crash Rack
- [FIX] Slot and page label edits can be undone, and page labels are cut at 20 characters without splitting an accented or other non-ASCII character
- [FIX] The numeric keypad's Enter key now saves a page name or slot label, as Return does, and "Set control page names" shows each page's current name
- [FIX] "Manage library mappings" lists each plugin once, sorted by name, and in letter groups (0-9, A-C, ...) when the library has more than 20 plugins. It no longer leaks menu items each time it opens
- [FIX] A slot's items in another module's parameter menu no longer read freed memory if the Orestes-One or Pylades module is deleted while the menu is open
- [FIX] A patch saved with panel theme 2 shows the light panel instead of a blank one
- [FIX] Electra One preset v2.1.10: settings that were never saved start on instead of off, page 4 knob 9 follows Rack and is sent once, SAVE TO E1 no longer sends a MIDI CC to Rack, short SysEx messages are ignored, and the next-page hint shows when the next page has a single control
- [FIX] Electra One preset v2.1.10: messages to Rack go only to the VCVRack device's port and interfaces (they went to every interface on port 1, including DIN and USB host), messages from other ports are ignored, and a module change ending on the Settings or Select Module page no longer raises a Lua error
- [FIX] TouchOSC layout Pylades v2.1.10.tosc: faders use the 14-bit full scale (0-16383), matching Pylades
- TouchOSC layout Pylades v2.1.10.tosc: shows a page name changed in Rack straight away. It was saved with TouchOSC 1.5.6 (file format 6), so older TouchOSC versions may not open it
- [MAP] Mapped VostokInstruments v2.0.0
- [MAP] Mapped TeknoLogical v2.0.2
- [MAP] Mapped Venom Chaos Boxes v2.0.0
- [MAP] Mapped AmbientModules v2.3.1
- [MAP] Mapped PositiveSlope v2.1.0
- [MAP] Mapped Submit v2.8.3
- [MAP] Moved 34 Vult Modules mappings to the new Vult Modules Free plugin v2.0.17 (Basal, Trummor, Vessek, ...)
- [MAP] Fixed mappings that put two parameters on one controller knob: 4ms Tapo, Airwindows, Tides, MixMaster, Whistle While You Work, Surge XT Flanger and RingMod, Vlippoo Box +, Noxious Poly, Spank
- [MAP] Added the VCV Pro Compressor mapping to the VCV Pro mapping file
- [MAP] Updated Venom mappings to v2.14.5
- [MAP] Updated Venom Oscillations to v2.1.0 (Sofia's Daughter & Spice Factory)
- [MAP] Updated CV Funk mappings to v2.0.36
- [MAP] Updated Moffenzeef mappings to v2.3.0

## 2.1.9 22 Aug 2025

- [FIX] Clear/reset control page labels when starting a new module mapping
- [MAP] Mapped new CV Funk plugin modules v2.0.24
- [MAP] Mapped Venom Oscillators (Sofias Daughter) plugin v2.1.8
- [MAP] Mapped new Sapphire plugin modules v2.6.0
- [MAP] Mapped Synthesis Technology Bundle 2 (E352 & E370) v2.1.0

## 2.1.8 6 June 2025

- Removed the previous horizontal fader-based TouchOSC preset from the repository. The "Pylades vx.x.x.tosc" file is now the knob-based TouchOSC layout. 
  - I always intended to remove the horizontal fader - based layout, I think the knob layout with its vertical finger movements is more natural to use, especially when controlling 2+ parameters at the same time.
- Added custom module / rack mapping control page labels ("Set control page names" option)
  - Use the updated Pylades v2.1.3.tosc TouchOSC file to see the new dynamic control page labels.
  - The Electra One VCVRack preset has already been updated to support page names (v2.1.5)
- Ported [PackOne ScaledMapParam snapEnabled control improvement](https://github.com/stoermelder/vcvrack-packone/commit/3369bec1bf2eb6ba5878f382f76da704fb32829e)
- [MAP] Added control page names to MindMeld Mixers and AuxExpander module mappings
- [MAP] Mapped Cella plugin v2.9.0
- [MAP] Mapped MUS-X plugin v2.1.1
  - NB: Set the "Mod Matrix" module's "Latch buttons" context option = true


## 2.1.7 16 May 2025

- [FIX] Prevent crash by replacing OscReceiver queue with a lock-free threadsafe dsp::RingBuffer

## 2.1.6 11 May 2025

- [MAP] Mapped NANO modules v2.3.9 (OCTA)
- [MAP] Mapped Moffenzeef plugin v2.0.3
- [MAP] Mapped nullpath plugin v2.0.1
- [MAP] Mapped Sanguine Mutants v2.6.6  

## 2.1.5 2 Mar 2025

- [MAP] Mapped all 4MS plugin v2.0.11
- [MAP] Mapped CV Funk plugin modules v2.0.12
- [MAP] Mapped Bastl Pizza plugin modules v2.1.1

## 2.1.4 26 Jan 2025

- [FIX] Prevent crash if access save mapping context menu after deleting mapped module from the rack (and mappings not automatically removed)
- [MAP] Mapped Cytomic plugin v2.0.6
- [MAP] Mapped Jasmine & Olive Trees plugin v2.0.2
- [MAP] Mapped some NYSTHI modules - Simpliciter & Wormholizer v2.4.23

## 2.1.3 15 Jan 2025

- [MAP] Mapped UnfilteredVolume1 plugin modules v2.2.1

## 2.1.2 5 Jan 2025

- [FIX] Prevent non-ASCII module names (e.g. from Instruō) from being encoded and sent to E1 (which does not support unicode)
- [MAP] Fixed Audible Instruments Elements module mapping

## 2.1.1 29 Nov 2024

- [FIX] Downgraded OscMessage FATAL to WARN log, to prevent crashing VCVRack
- [MAP] Mapped new NANO plugin modules v2.3.8.2
- [MAP] Mapped new Befaco plugin modules v2.8.2
- [MAP] Mapped new Hetrick plugin modules v2.5.0

## 2.1.0 24 Nov 2024

- Refactored Pylades OSC message names and arguments, hence need to bump minor version of plugin
- [MAP] Added Venom plugin mappings
- [MAP] Added Hetrick plugin mappings

## 2.0.0-beta9 10 Nov 2024

- Added "Create empty mapping library" menu action
- Exported individual plugin mapping files into presets folder
- [FIX] Prevent crash reading a json file without a "plugin" top-level object property

## 2.0.0-beta8 2 Nov 2024

- Added custom parameter labels
- [FIX] Mitigate Electra One 3.7 beta firmware bug that only allows run lua sysex commands up to 80 bytes long
- [FIX] Prevented OSCSender spamming VCVRack log with "OscSender trying to send with empty socket" messages
- [FIX] Commented - out DEBUG statements
- [MAP] Mapped Sapphire modules
- [MAP] Mapped Squinktronix modules
- [DOC] Re-sized Wiki images

## 2.0.0-beta7 25 Oct 2024

- [MAP] Mapped Instruō modules
- [MAP] Mapped Synthesizer.com modules
- [FIX] Load default preset library or factory library when added to rack

## 2.0.0-beta6 19 Oct 2024

- Implemented the Pylades module for VCV Rack control from any TouchOSC device
- Added Pylades TouchOSC .tosc preset file
- Added factory module mappings for SurgeXT
- Added an optional "Scroll to selected module" rack navigation feature

## 2.0.0-beta5 29 Sep 2024

- Added module mappings for ProkModular premium plugin

## 2.0.0-beta4 21 Sep 2024

- Added more module mappings including the Vult free and premium plugins
- Reduced size of mapping library JSON text files by shortening JSON key strings and saving without pretty-printed spaces .. from 1.2Mb to 300Kb.

## 2.0.0-beta3 12 July 2024

- Added more module mappings to factory library (ChowDSP, Nonlinear Circuits, Valley)

## 2.0.0-alpha

- Control individual rack module parameters with rich value and control label feedback on the Electra-One screen
- Smooth 14-bit MIDI sysex controller changes
- Manual parameter mapping (from MIDI-CAT)
- Navigate between the mapped modules in the current VCVRack patch using Electra-One's touch screen
- Automap a single module
- Automap all modules in a rack in one go, optionally skipping or overwriting existing module mappings
- Mouse-free rack module selection and navigation using Electra One
- Special support designed for MindMeld PatchMaster modules in a rack, allowing switching between a single rack-level mapping and individual module mappings.
- Create and manage re-usable module-specific mappings stored in a module mapping library file
- Export and import module mappings, so they can be shared and curated by the user community (there are over 3000 modules to be mapped after all!)
- Factory - provided module mappings included