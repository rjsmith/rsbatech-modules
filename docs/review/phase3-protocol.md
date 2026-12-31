# Code review, phase 3: controller protocols

Reviewed: the messages the modules exchange with their controllers, at commit `5376ba8` (branch
`v2.1.10`):

- **Orestes-One ↔ Electra One:** inbound NRPN (as CC sequences and as packed SysEx) and E1 command SysEx
  (`midiProcessMessage()`, `parseE1SysEx()`, `floatFromSysEx()`, `midiNPRN()`); outbound packed NRPN,
  control-update SysEx and Execute-Lua SysEx (`E1MidiOutput`).
- **Pylades ↔ TouchOSC:** inbound OSC (`processOscMessage()`); outbound OSC (`OscOutput`); and the
  TouchOSC layout's script in `touchosc/Pylades v2.1.3.tosc`, decompressed for this review, to check that
  both ends agree on addresses, argument order and types, and value ranges.
- **Version handshake** in both modules.

**Electra One side: plugin only.** The E1 preset is not in this repository. This review checks only what
the plugin sends and accepts. The checks to make in the preset are listed at the end.

The two modules differ here more than in phases 1 and 2, because the transports differ. Each finding says
which module it applies to.

Nothing in `src/` was changed. This document reports findings and suggests fixes; it does not apply them.

## Summary

| # | Module | Finding | Effect | Evidence |
| --- | --- | --- | --- | --- |
| R5 | Pylades | The NRPN in an incoming `/fader` message is not range-checked | **Memory corruption from the network**; crash | Reproduced (test) |
| R6 | Pylades | Incoming OSC arguments are read without checking their count or type | Crash | Reproduced (test) |
| R1 | Orestes-One | A short packed-NRPN or reset SysEx throws on the engine thread | Crash | Reproduced (test) |
| R2 | Orestes-One | A bad module position in a select SysEx throws or reads past the message | Crash | Reproduced (test) |
| R3 | Orestes-One | Names and page labels are put into Lua commands without escaping | Broken commands; Lua injection on the E1 | Reproduced (test) |
| R4 | Orestes-One | Every control update to the E1 leaks its JSON | Memory leak on the engine thread | Reproduced (test) |
| R7 | Pylades | The TouchOSC layout scales faders to 0–16535; the plugin uses 0–16384 | Fader and parameter out of step by about 0.9% | Code path traced |
| R8 | Both | Minor protocol issues | Minor | Code path traced |

"Reproduced (test)" means a `KNOWN_BUG` test in `tests/protocol_orestes.hpp` or
`tests/protocol_pylades.hpp` shows it. Tests that crash run in a forked child process.

Suggested order of work: R5 and R6 together (any host that can reach the Pylades receive port can crash
Rack or write to its memory), then R1 and R2 (one length check each), R4 (two lines), R3, R7.

## How the protocols work today

**Orestes-One.** Messages arrive on the MIDI input selected in the module and are handled in `process()`
on the engine thread ([OrestesOne.cpp:587-590](../../src/OrestesOne.cpp#L587-L590)):

| Direction | Message | Bytes |
| --- | --- | --- |
| E1 → plugin | NRPN as CCs | CC 99, 98, 6, 38, (101), 100; the value is committed on CC 100 |
| E1 → plugin | Packed NRPN | `F0 00 7F 7F 00 <nprn hi> <nprn lo> <value hi> <value lo> F7` |
| E1 → plugin | Command | `F0 00 7F 7F 01 <cmd> [data] F7`: 01 next, 02 prev, 03 select (two length-prefixed number strings, y then x), 04 list modules, 05 reset parameter (NRPN hi, lo), 06 resend, 07 apply module, 08 apply rack mapping, 09 version poll |
| plugin → E1 | Packed NRPN | Same layout as above |
| plugin → E1 | Control update | `F0 00 21 45 14 07 <ctrl lo> <ctrl hi> <JSON> F7` (E1 control id = NRPN + 2) |
| plugin → E1 | Execute Lua | `F0 00 21 45 08 0D <Lua command> F7`: `changeE1Module`, `changePageLabel`, `endChangeE1Module`, `startMML`, `mappedMI`, `endMML`, `o1Version` |

**Pylades.** `OscReceiver` listens on UDP on **every network interface** (`IpEndpointName::ANY_ADDRESS`,
[OscReceiver.hpp:36](../../src/osc/OscReceiver.hpp#L36)), on port 8881 by default, while receiving is on.
It queues messages for `process()`, which handles them on the engine thread
([Pylades.cpp:594](../../src/Pylades.cpp#L594)):

| Direction | Address | Arguments |
| --- | --- | --- |
| TouchOSC → plugin | `/fader` | int NRPN, int value |
| TouchOSC → plugin | `/pylades/select` | float y, float x |
| TouchOSC → plugin | `/pylades/resetparam` | int NRPN |
| TouchOSC → plugin | `/pylades/next`, `/prev`, `/listmodules`, `/resend`, `/apply/modulemapping`, `/apply/rackmapping`, `/version` | none |
| plugin → TouchOSC | `/fader` | int NRPN, int value |
| plugin → TouchOSC | `/fader/info` | int NRPN, string display value, string name |
| plugin → TouchOSC | `/module/changing` | string key, string name, float y, float x, int max NRPN, 6 × string page label |
| plugin → TouchOSC | `/module/end`, `/module/startmml`, `/module/endmml` | none |
| plugin → TouchOSC | `/module/mappedmodule` | string key, string name, float y, float x |
| plugin → TouchOSC | `/pylades/version` | string version |

## What is already correct

- **Orestes-One inbound NRPN range:** both NRPN paths ignore NRPNs above 299 (`nprn > MAX_NPRN_ID`) before
  indexing `valuesNprn` (test "NRPN above 299 is ignored"). SysEx from other manufacturers is ignored.
- **Orestes-One outbound bytes are 7-bit:** control updates use `JSON_ENSURE_ASCII`, and Lua commands pass
  through `stripUnicode()`, which removes bytes ≥ 128 (tests "a control update is 7-bit SysEx…" and "Lua
  commands for module change and module list are 7-bit SysEx"). Packed NRPN values come from
  `ScaledMapParam::getValue()`, which clamps to 0–16383, so their bytes are 7-bit too.
- **Pylades and the TouchOSC layout agree** on every address, argument order and argument type in the
  table above, including the 11 arguments of `/module/changing`. Apart from R7, the two ends match.
- **Version handshake.** Both modules send `plugin->version` unchanged. The TouchOSC layout compares
  major.minor with `^(%d)%.(%d+)%.%d+`, which accepts both release versions (`2.1.10`) and the CI build
  versions (`2.1.10-<git rev>`, set by `.github/workflows/build-plugin.yml`). Layout `2.1.3` and plugin
  `2.1.10` are compatible, as intended.
- **Module positions round-trip.** Pylades sends and receives them as 32-bit floats. Orestes-One sends them
  with `%g` (6 significant digits) and parses them back with `std::stof`. Rack 2 positions are 1500 + 15 ×
  HP and 38000 + 380 × row, well inside 6 digits, so `modulePos.equals(mw->box.pos)` in the widget finds
  the module (test "module select carries the module position as y then x strings").
- Outbound Pylades strings are length-delimited OSC strings, so names need no escaping, and TouchOSC
  accepts UTF-8.

## Findings

### R5. Pylades: the NRPN in an incoming `/fader` message is not range-checked

**Where.** `processOscMessage()`, [Pylades.cpp:875-892](../../src/Pylades.cpp#L875-L892).

**Problem.** The NRPN comes straight from the message and is used as an index into `valuesNprn[300]` and
`valuesNprnTs[300]`, for both reading and writing: `valuesNprn[nprn] = value; valuesNprnTs[nprn] = ts;`.
Any 32-bit value is accepted, negative ones included. Orestes-One makes the same assignment only after
`if (nprn > MAX_NPRN_ID) return false;`. Pylades has no such check.

The receiver listens on every network interface, so the sender can be any host that can reach the port,
not only the TouchOSC device. It chooses both the offset (the NRPN) and the value written. This is a write
to an address of the sender's choosing, relative to the module object, on the engine thread.

**Evidence.** Test "/fader with an NRPN outside 0-299 is ignored":
- NRPN 300 returns "changed" and overwrites the memory after the array (`valuesNprnTs[0]` in the current
  layout).
- NRPNs ±2²⁸ crash with SIGBUS.

**Failure scenario.**
- A TouchOSC layout edited to add a control with id 300 or more corrupts the module, and the crash comes
  later, somewhere else.
- Any host on the same network can crash Rack, or corrupt its memory on purpose, by sending one UDP packet
  while Pylades is receiving.

**Suggested fix.** In the `/fader` branch, return `false` unless `0 <= nprn && nprn <= MAX_NPRN_ID`, as
Orestes-One does. This also covers the learn branch, which uses the same index.

### R6. Pylades: incoming OSC arguments are read without checking their count or type

**Where.** `processOscMessage()` ([Pylades.cpp:876-877, 905-906, 916](../../src/Pylades.cpp#L876-L916))
calls `getArgAsInt()` and `getArgAsFloat()`. Those accessors
([OscMessage.hpp:81-83](../../src/osc/OscMessage.hpp#L81-L83)) index `args[index]` without a bounds
check, then cast to `OscArgInt32*` or `OscArgFloat*` without checking `getArgType()`.

**Problem.**
- A message with too few arguments reads past the end of the argument list.
- An argument of the wrong type is read as the other type. A float `1.0` sent as the `/fader` NRPN is read
  as the int `0x3F800000` (1 065 353 216), which then goes through R5.
- `OscReceiver` drops argument types it does not support (anything other than int32, float and string),
  so a message with, for example, a blob or a double first shifts the remaining arguments into the wrong
  positions.

**Evidence.** Test "a message with missing or wrong-typed arguments does not crash":
- `/fader`, `/pylades/select` and `/pylades/resetparam` with no arguments crash with SIGSEGV.
- `/fader` with two floats crashes with SIGBUS.

**Failure scenario.**
- A TouchOSC layout edit that sends the fader value as a float (TouchOSC's default type) crashes Rack on
  the first fader move.
- Any host on the network can crash Rack with one empty `/fader` packet.

**Suggested fix.** At the top of each branch, check `msg.getNumArgs()` and `msg.getArgType(i)`, and
discard messages that don't match (with a rate-limited `WARN`). Because the accessors are shared code
from Oscelot, the check belongs in `processOscMessage()`. Alternatively, give the accessors checked
variants, such as `bool getInt(size_t i, int32_t& out)`.

### R1. Orestes-One: a short packed-NRPN or reset SysEx throws on the engine thread

**Where.** `parseE1SysEx()`, [OrestesOne.cpp:925-1035](../../src/OrestesOne.cpp#L925-L1035).

**Problem.** The function checks only `msg.getSize() < 7`. Two message types then read further:
- Packed NRPN (type `00`) reads bytes 7 and 8 ([:936](../../src/OrestesOne.cpp#L936)).
- Reset parameter (command `05`) reads byte 7 ([:996](../../src/OrestesOne.cpp#L996)).

`bytes.at()` throws `std::out_of_range` when a byte is missing. Nothing catches the exception on the
engine thread, so `std::terminate` ends Rack.

**Evidence.** Test "a short packed NRPN or reset SysEx does not crash": `F0 00 7F 7F 00 01 05 F7` and
`F0 00 7F 7F 01 05 F7` both abort with `std::out_of_range`.

**Failure scenario.** The E1 preset sends complete messages, so this needs another sender on the same MIDI
input, a preset bug, or a SysEx message truncated by a MIDI driver. When it happens, Rack quits without
saving the patch.

**Suggested fix.** Check the exact length for each message type: 10 bytes for a packed NRPN, 9 for reset,
before reading. Also check that the last byte is `F7`.

### R2. Orestes-One: a bad module position in a select SysEx throws or reads past the message

**Where.** `floatFromSysEx()`, [OrestesOne.cpp:1037-1052](../../src/OrestesOne.cpp#L1037-L1052), called
for command `03` ([:978-984](../../src/OrestesOne.cpp#L978-L984)).

**Problem.**
- The length byte is trusted. The function reads that many bytes without checking the end of the message,
  so a short message reads past the end of the vector: undefined behaviour.
- `std::stof()` throws `std::invalid_argument` on an empty or non-numeric string, and
  `std::out_of_range` on a number too large for a float. Nothing catches either exception, so Rack ends.

**Evidence.** Test "a module select with a bad position does not crash": empty strings and `"ab"` both
abort with `std::invalid_argument`. The read past the end does not crash reliably, so the test does not
show it. It is visible in the code.

**Failure scenario.** As for R1.

**Suggested fix.** Pass the end iterator to `floatFromSysEx()` and stop at it. Parse with `strtof()` and
check `endptr`, or catch the exception. On any failure, ignore the select command.

### R3. Orestes-One: names and page labels are put into Lua commands without escaping

**Where.** `changeE1Module()`, `changePageLabel` and `mappedModuleInfo()`
([OrestesOne.cpp:100, 108, 151](../../src/OrestesOne.cpp#L98-L155)) build commands such as
`string::f("changePageLabel(\"%s\", %d)", label, page)`.

**Problem.** The text goes into a Lua `"..."` string literal as it is. `stripUnicode()` removes only bytes
≥ 128, so these characters pass through:
- `"`: ends the string early. The rest of the text runs as Lua.
- `\` at the end: escapes the closing quote.
- A line break: Lua strings in `"..."` can't contain one.

The text comes from:
- **Module names** (`getFullName()`): plugin brand and module name, chosen by third-party plugin authors.
- **Page labels:** typed by the user, and also loaded from libraries and patches.

Truncation (`substr(0, 15/50/100)`) can also cut off a closing escape, once escaping is added.

**Evidence.** Test "quotes, backslashes and line breaks in names are escaped in Lua commands" lists the
broken commands, for example `changePageLabel("Say "hi"", 1)` and `mappedMI("dir\", 1, 2)`.

**Failure scenario.**
- A page label with a quote in it, such as `Mod "A"`, makes the E1 reject the command. The page keeps its
  old label, and the module change sequence may be left half done on the E1. This depends on how the
  preset handles a failed command.
- A shared mapping library with a crafted page label, such as `"..os.exit()..--`, runs that Lua on the
  user's E1.

**Suggested fix.** Escape before formatting:
- `\` → `\\`
- `"` → `\"`
- control characters → `\n` or drop them

Do this after truncating, and truncate at a character boundary so that an escape is never cut in half.
Use one helper for all three commands, plus `o1Version()` for consistency.

### R4. Orestes-One: every control update to the E1 leaks its JSON

**Where.** `sendE1ControlUpdate()`, [OrestesOne.cpp:51-91](../../src/OrestesOne.cpp#L51-L91).

**Problem.** The function never frees the string returned by `json_dumps()`, and never calls
`json_decref(rootJ)`, so the whole JSON tree leaks: 13 allocations per call. It is called from
`sendE1Feedback()` each time a mapped parameter's value changes, at the feedback rate, on the engine
thread.

**Evidence.** Test "a control update frees its JSON" counts jansson allocations: 1300 still live after 100
calls.

**Failure scenario.** A patch with many mapped parameters, each moved often or modulated, grows Rack's
memory steadily for as long as the patch runs. The leak is small per message but has no limit.

**Suggested fix.** After the bytes are copied, call `free(json)` (jansson's default free; or the
`json_free_t` set with `json_set_alloc_funcs`) and `json_decref(rootJ)`.

### R7. Pylades: the TouchOSC layout scales faders to 0–16535; the plugin uses 0–16384

**Where.** In the layout script, the `/fader` handler (`faderValue / 16535`) and the `fader` notify
handler (`math.floor(value[2] * 16535)`). In the plugin, `rackParam[id].setLimits(0, 16384, -1)`
([Pylades.cpp:303, 441](../../src/Pylades.cpp#L303)).

**Problem.** 16535 looks like a typo for 16383 (14-bit full scale). The plugin uses 16384; Orestes-One
uses 16383.
- **TouchOSC → Rack:** a fader at position *x* sets the parameter to about 1.009 *x*. The top 0.9% of the
  fader's travel does nothing, because values above 16384 are clamped.
- **Rack → TouchOSC:** a parameter at maximum shows the fader at 99.1%.

**Evidence.** Code path traced. No test, because the layout is TouchOSC Lua, outside the C++ tests.

**Failure scenario.** A parameter can't be set precisely from TouchOSC, for example a centred pan. Its
displayed position differs slightly from Rack's, so touching a fader moves the parameter a little.

**Suggested fix.**
1. Pick one full-scale value for both sides, 16383 as in Orestes-One, and use it in the plugin's
   `setLimits()` and in both places in the layout.
2. Save the layout as a new `.tosc` version.

The protocol does not change, so no minor-version bump is needed. Users must update both the plugin and the
layout, though: a new layout with the old plugin (or the other way round) has the same skew in the other
direction.

### R8. Minor protocol issues

- **Orestes-One, incomplete CC NRPN.** `midiNPRN()` resets `nprnMsg` only when a new CC 99 arrives while
  another sequence is still pending. A sequence that omits CC 98, 6 or 38 commits the previous sequence's
  bytes. The E1 always sends the full sequence.
- **Orestes-One, any system message goes to `parseE1SysEx()`.** `midiProcessMessage()` sends every status
  `0xF` message there, including clock and active sensing. These are rejected by the length check, so
  this is harmless, but it is one reason the length checks in R1 matter.
- **Orestes-One, manufacturer id `00 7F 7F`.** The E1-to-plugin SysEx uses an unregistered three-byte id as
  a placeholder ([OrestesOne.cpp:929](../../src/OrestesOne.cpp#L929); "Placeholder MIDI Manufacturer Id" in the comments). Another device that
  happens to use it would be decoded as E1 commands. A non-commercial id (`7D`) is the documented choice
  for private use. Changing it needs a matching E1 preset change and a minor-version bump.
- **Pylades, `setPackedNPRNValue(…, force = true)`** sends even when `sending` is off. Turning sending off
  resets the socket and `sendBundle()` returns early without one, so this has no effect at present.

## Checks for the Electra One preset (not done)

The preset is on app.electra.one. When it is reviewed, check:

1. That every SysEx it sends has the exact lengths `parseE1SysEx()` expects (R1, R2), and that the select
   command sends the y then x strings with a correct length byte.
2. How its Lua functions behave when a command fails to parse (R3). Does the module change sequence
   recover?
3. That its version check accepts `2.1.10-<git rev>` (CI builds), like the TouchOSC layout does.
4. Whether its 14-bit values use 0–16383, the same as the plugin (compare R7).

## Reproducing

```sh
RACK_DIR=~/Projects/Rack-SDK make test
RACK_DIR=~/Projects/Rack-SDK make -C tests run FILTER=protocol   # only this phase's tests
```

The protocol tests are in `tests/protocol_orestes.hpp` and `tests/protocol_pylades.hpp`.
`tests/test_orestes_persistence.cpp` and `tests/test_pylades_persistence.cpp` include them after the
module `.cpp` files, because each module can be compiled into the test runner only once.

- Inbound messages are passed to `midiProcessMessage()` or `processOscMessage()`, as `process()` does.
- Outbound MIDI is captured by a stand-in `midi::OutputDevice`.
- No MIDI port or network socket is opened.

At `5376ba8` plus these tests: 72 passed, 28 known bugs (6 of them from this phase), 0 failed.
