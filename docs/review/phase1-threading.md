# Code review, phase 1: threading and audio-thread safety

Reviewed: `src/OrestesOne.cpp`, `src/Pylades.cpp`, `src/OrestesOneWidget.cpp`, `src/PyladesWidget.cpp`,
`src/osc/`, at commit `4ffadbe` (branch `v2.1.10`). The bundled oscpack sources were read only where the
plugin depends on how they behave.

Nothing in `src/` was changed. This document reports findings and suggests fixes; it does not apply them.

## Summary

| # | Finding | Module | Effect | Evidence |
|---|---|---|---|---|
| T1 | Engine thread reads the UI's widget tree (`APP->scene`) | Both | Crash | Code path traced |
| T4 | OSC receiver socket deleted while its listener thread is still using it | Pylades | Crash | Reproduced (ThreadSanitizer) |
| T5 | OSC sender socket replaced on the UI thread while the engine thread sends | Pylades | Crash | Reproduced (ThreadSanitizer) |
| T7 | Mapping library (`midiMap`) read on the engine thread while the UI changes it | Both | Crash | Code path traced |
| T8 | Unmap/learn on the UI thread resets a param the engine thread is using | Both | Crash | Code path traced |
| T3 | Learn mode writes strings on the engine thread that the UI and autosave read | Both | Crash (rare) | Code path traced |
| T6 | Restarting the OSC receiver can permanently stop it receiving | Pylades | Feature stops working | Code path traced |
| T2 | Blocking and bursty work on the engine thread | Both | Audio dropouts; stack overflow risk | Code path traced |
| T9 | Command flags shared between threads as plain `bool` | Both | Rare lost command | Code path traced |
| T10 | Module change on the UI thread shares the engine thread's SysEx buffer | Orestes-One | Garbled message to the E1 | Code path traced (found in stage 5) |
| T11 | Slot settings changed from the menus while `process()` reads them | Both | Crash (rare) | Code path traced (found in stage 6) |

"Crash" means a data race on a pointer, container or `std::string`, which can corrupt memory. Most of these
need an unlucky overlap in timing, so they show up as rare, hard-to-reproduce crashes rather than every
time. Release 2.1.7's fix (the receive queue) was a crash of this kind.

Suggested order of work: T4 and T5 (reproduced, small fixes), then T1 and T7 (crash risk during
ordinary use), then T8, T3, T6, T2, T9.

## Rack's threading rules (what the findings rely on)

Taken from the Rack 2 SDK headers and from Rack's source:
[`src/engine/Engine.cpp`](https://github.com/VCVRack/Rack/blob/v2/src/engine/Engine.cpp),
[`src/app/Scene.cpp`](https://github.com/VCVRack/Rack/blob/v2/src/app/Scene.cpp),
[`src/patch.cpp`](https://github.com/VCVRack/Rack/blob/v2/src/patch.cpp).

- `process()` runs on engine worker threads, under the engine's **shared** lock (`Engine::stepBlock`).
  With more than one engine thread, different modules run on different threads at the same time.
- The UI thread runs widget `step()`/`draw()`, menu actions, file dialogs and **periodic autosave**
  (`Scene::step` → `patch->saveAutosave()` → `Engine::toJson()` → each module's `dataToJson()`).
- `Engine::toJson()` and `moduleToJson()` take only the **shared** lock, so **`dataToJson()` can run at the
  same time as `process()`**. (The header comment on `moduleToJson` says otherwise; the code does not take
  the block mutex.)
- `moduleFromJson()`, `resetModule()` (→ `onReset`) and `removeModule()` take the **exclusive** lock, so
  `dataFromJson()` and `onReset()` never overlap `process()`.
- `updateParamHandle()` takes the exclusive lock. Calling it from `process()` would deadlock;
  `updateParamHandle_NoLock()` is for code that already holds the lock.

## What is already correct

- `dataFromJson()` and `onReset()` use `clearMaps_NoLock()` / `updateParamHandle_NoLock()`. They run under
  the exclusive lock, so that is right.
- Changing module mappings (E1/TouchOSC prev, next, select, apply) only sets a flag on the engine thread;
  the work, including the locking `updateParamHandle()`, happens on the UI thread in the widget's `step()`
  ([OrestesOneWidget.cpp:310-323](../../src/OrestesOneWidget.cpp#L310-L323)). That keeps the exclusive lock
  out of `process()`.
- MIDI input goes through `midi::InputQueue`, which Rack synchronises.
- The OSC receive queue (`dsp::RingBuffer`) is a correct single-producer, single-consumer queue in normal
  running: the listener thread pushes, `process()` shifts. T4 and T6 describe the cases where that breaks.
- The comment "Assume can re-use a single OscBundle, maybe not thread safe ?" on `OscOutput::b`
  ([Pylades.cpp:206](../../src/Pylades.cpp#L206)) is not a problem: `b` is never used to send anything.

## Findings

### T1. Engine thread reads the UI's widget tree (`APP->scene`)

**Where**

| Code | Called from `process()` via |
|---|---|
| [OrestesOne.cpp:837](../../src/OrestesOne.cpp#L837) `sendE1MappedModulesList()` copies and sorts `APP->scene->rack->getModuleContainer()->children` | `processE1Commands()`, when the E1 asks for the module list |
| [Pylades.cpp:975](../../src/Pylades.cpp#L975) same, in `processOscCommands()` | when TouchOSC asks for the module list |
| [OrestesOne.cpp:559](../../src/OrestesOne.cpp#L559) `sendE1Feedback()` calls `APP->scene->rack->getModule()` | `processMappings()`, on **every parameter change** sent to the E1 |
| [Pylades.cpp:566](../../src/Pylades.cpp#L566) same, in `sendOSCFeedback()` | `processMappings()`, on every change sent to TouchOSC |
| [OrestesOne.cpp:767](../../src/OrestesOne.cpp#L767), [Pylades.cpp:814](../../src/Pylades.cpp#L814) `getModule()` + `paramHandles[id].indicate(mw)` | `processMappings()`, in "locate" mode |

**Problem.** The module container is a `std::list<Widget*>` owned by the UI thread. The UI thread adds,
removes and moves module widgets while `process()` walks or copies that list. `getModule()` also walks it.
A module added or deleted while the controller is sending feedback, or while the E1 is listing modules, can
leave the engine thread following a freed list node or a freed widget. The `dynamic_cast<ModuleWidget*>`
result at [OrestesOne.cpp:849](../../src/OrestesOne.cpp#L849) is also used without a null check.

**Failure scenario.** Turn a mapped E1 knob (feedback for every change) while deleting or duplicating a
module in the rack. Or press the E1's module-list button while dragging modules.

**Suggested fix.**
- Feedback: `sendE1Feedback()`/`sendOSCFeedback()` only need the `Module*`, which the engine already keeps
  in `paramHandles[id].module` (the code at the top of `processMappings()` uses it). Drop the scene lookup.
- Module list: build it on the UI thread. Handle the list request in the widget's `step()`, the way
  prev/next/select already are, and send from there (or hand the finished list to the engine thread).
- Locate mode: set a flag and call `indicate()` from the widget's `step()`.

**Fix (stage 6).** As suggested. `sendFeedback()` uses `paramHandles[id].module`. The widget's `step()` calls
`MappingModule::stepUi()`, which builds and sends the module list (`CMD_LIST_MODULES`) and calls
`indicate()` for the slots `process()` pushed on `locateQueue`.

### T2. Blocking and bursty work on the engine thread

**Where**
- `OscSender::sendBundle()` / `sendMessage()` put a 320 KB `char` buffer on the stack
  ([OscSender.hpp:71](../../src/osc/OscSender.hpp#L71), [:83](../../src/osc/OscSender.hpp#L83)) and make a
  `sendto()` system call. Pylades calls them from `process()` for every value and label update. Every value
  message also allocates (`OscMessage` arguments are `new`ed; `std::string`s, `std::vector`s).
- Orestes-One builds feedback text with `std::stringstream` and `string::f` and sends SysEx from `process()`
  ([OrestesOne.cpp:553](../../src/OrestesOne.cpp#L553)).
- "Resend feedback" ([OrestesOne.cpp:603](../../src/OrestesOne.cpp#L603) and
  [Pylades.cpp:609](../../src/Pylades.cpp#L609)) marks every mapping as changed, so the next
  `processMappings()` call sends feedback for **all** mapped parameters (up to 300) inside one engine block.
  With "resend periodically" on, that happens every half second.
- `INFO("Connecting to Electra One...")` logs from `process()`
  ([OrestesOne.cpp:820](../../src/OrestesOne.cpp#L820)). Only on connection, so minor.

**Problem.** System calls, allocation and bursts of hundreds of formatted messages inside `process()` can
overrun the audio deadline and cause dropouts, worse with small block sizes. The 320 KB stack buffer uses
most of a 512 KB stack, which is the macOS default for secondary threads such as Rack's engine workers; the
audio driver's own thread size is set by the driver. One deeper call chain from there would overflow it.

**Suggested fix.** Move sending off the engine thread: `process()` pushes small fixed-size records onto a
lock-free queue, and a sender thread formats and sends them. Size the buffer for the largest real message
(the module list) and keep it as a member, not on the stack. Spread a full resend over several blocks.

### T3. Learn mode writes strings on the engine thread

**Where.** When a controller value arrives during learn mode, `process()` calls `commitLearn()`, which sets
`textLabel[id] = ""`, and `refreshParamHandleText()`, which sets `paramHandles[id].text`:
[OrestesOne.cpp:950](../../src/OrestesOne.cpp#L950) → `commitLearn()` [:1232](../../src/OrestesOne.cpp#L1232),
[:1386-1391](../../src/OrestesOne.cpp#L1386-L1391); Pylades
[Pylades.cpp:884-886](../../src/Pylades.cpp#L884-L886).

**Problem.** Those `std::string`s are read on the UI thread: the module display, parameter context menus and
**autosave's `dataToJson()`**, which can run at the same time as `process()` (see Rack's rules above).
Writing and reading a `std::string` at the same time can crash.

**Failure scenario.** Map parameters by turning controller knobs while autosave runs, or while the module's
display or a parameter menu is open.

**Suggested fix.** On the engine thread, record only the learned NRPN/controller and the slot index (a flag
or small queue). Do the string updates on the UI thread, in the widget's `step()`.

**Fix (stage 6).** `onControllerValue()` stores the NRPN in the atomic `learnNprnRequest`; `stepUi()` takes it
and calls `learnNprn()` on the UI thread.

### T4. OSC receiver socket deleted while its listener thread is still using it

**Where.** [OscReceiver.hpp](../../src/osc/OscReceiver.hpp): `start()` launches a **detached** listener
thread (line 57) that loops `while (listenSocket) listenSocket->Run();` (line 62). `stop()` (line 71)
resets `listenSocket`, whose deleter calls `socket->Break()` and then deletes the socket (line 41).
`receiverPower()` calls `start()`/`stop()` from the UI thread when the receive button is toggled
([PyladesWidget.cpp:365-366](../../src/PyladesWidget.cpp#L365-L366)), and `~PyladesModule` destroys the
receiver.

**Problem.**
1. oscpack's `Break()` only sets a flag. It does not wake the listener, which stays blocked in `select()`
   inside `Run()`. oscpack has `AsynchronousBreak()` for stopping `Run()` from another thread.
2. The socket is deleted at once, with the listener thread still inside `Run()` on that socket. When the
   next packet arrives, the thread wakes up inside a deleted object.
3. The thread is detached, so nothing waits for it. It reads `listenSocket` while the UI thread resets it.
4. When the module is deleted, the receiver (including its queue) is destroyed while the listener thread can
   still push into the queue.
5. After a restart, the old listener can still be running next to the new one. Two threads then push into a
   queue that only supports one producer.

**Evidence.** `make tsan` (stress tests in `tests/stress_osc_threading.cpp`) reports data races on
`unique_ptr<UdpListeningReceiveSocket>::reset` vs the listener, on `SocketReceiveMultiplexer::Break()`, on
the multiplexer's listener vector during destruction, and on `OscMessage` objects in the queue being
destroyed (main thread) while the listener thread writes them.

**Failure scenario.** Toggle Pylades' receive button, or delete the Pylades module, while TouchOSC is
sending.

**Suggested fix.** Keep the thread as a member and do not detach it. In `stop()`: call
`AsynchronousBreak()`, `join()` the thread, and only then delete the socket. `~OscReceiver` already calls
`stop()`, so module deletion is covered once `stop()` joins.

### T5. OSC sender socket replaced on the UI thread while the engine thread sends

**Where.** `senderPower()` calls `oscSender.start()`/`stop()` from the UI thread when the send button is
toggled ([PyladesWidget.cpp:370-371](../../src/PyladesWidget.cpp#L370-L371)). Both reset `sendSocket`
([OscSender.hpp:42, 50, 56](../../src/osc/OscSender.hpp#L42)). Meanwhile `process()` checks
`moduleRef.sending` and calls `sendBundle()`, which reads `sendSocket` and calls `Send()` on it.
`sending` is a plain `bool` ([Pylades.cpp:323](../../src/Pylades.cpp#L323)), and `senderPower()` changes it
before stopping the socket.

**Problem.** The engine thread can be inside `Send()` on a socket the UI thread has just deleted.

**Evidence.** `make tsan` reports races on `unique_ptr<UdpTransmitSocket>::operator bool` and in
`UdpSocket::Send` between the sending thread and the thread calling `stop()`/`start()`.

**Failure scenario.** Toggle the send button, or change the target IP/port, while mapped parameters are
moving.

**Suggested fix.** Give socket ownership to a single thread. Either the sender thread from T2 owns it and
receives start/stop requests through its queue, or the UI sets an atomic request flag and `process()`
performs the start/stop. Restarting from `dataFromJson()` is already safe (exclusive lock).

### T6. Restarting the OSC receiver can permanently stop it receiving

**Where.** `OscReceiver::start()` calls `queue.clear()` on the UI thread
([OscReceiver.hpp:32](../../src/osc/OscReceiver.hpp#L32)). `clear()` sets the queue's read index
(`start = end`), but the read index belongs to the consumer, `process()`.

**Problem.** If `process()` has just checked that the queue is not empty and then advances `start` after
`clear()` has run, `start` ends up greater than `end`. From then on `empty()` is always true and `full()`
is always true (the unsigned `end - start` wraps). Every new message is dropped and nothing is read again,
until the next restart, which may hit the same race. ThreadSanitizer cannot detect this, because the
indices are atomics; it is a logic race.

**Failure scenario.** Toggle receive off and on while TouchOSC is sending; afterwards Pylades ignores
TouchOSC.

**Suggested fix.** Don't clear from the UI thread. Let the consumer drain stale messages: for example set an
atomic "flush" flag that `process()` acts on, or clear the queue only after the listener thread has been
joined (T4) and while `process()` is known not to be reading.

### T7. Mapping library read on the engine thread while the UI changes it

**Where.** When the E1 asks for the module list, `process()` → `sendE1MappedModulesList()` →
`expMemTest()` → `findModuleInMidiMap()` calls `midiMap.find()`
([OrestesOne.cpp:1683-1687](../../src/OrestesOne.cpp#L1683-L1687)). `midiMap` is a
`std::map<…, MemModule*>` that the UI thread changes in `expMemSave()` (around line 1424), `expMemDelete()`
(1439), `expMemPluginDelete()` (1460), `resetMap()` (546) and the library loader (2173).

**Problem.** Searching a `std::map` while another thread inserts or erases can follow a freed node.

**Failure scenario.** Save or delete a module mapping, or load a mapping library, while the E1 is listing
modules.

**Pylades** has the same pattern: `processOscCommands()` calls `expMemTest()` on the engine thread
([Pylades.cpp:990](../../src/Pylades.cpp#L990), `findModuleInMidiMap()` at
[:1557](../../src/Pylades.cpp#L1557)).

**Suggested fix.** Fixing T1 (building the module list on the UI thread) removes the engine-side reader in
both modules.

**Fix (stage 6).** The module list is built in `MappingModule::stepUi()`, on the UI thread (see T1).

### T8. Unmap/learn on the UI thread resets a param the engine thread is using

**Where.** `clearMap()` ([OrestesOne.cpp:1148-1158](../../src/OrestesOne.cpp#L1148-L1158)), called from
the UI (context menus), first runs `nprns[id].reset()` and `midiParam[id].reset()`, which sets
`midiParam[id].paramQuantity = NULL`, and only then calls the locking `updateParamHandle()`. `learnParam()`
does the same reset before its lock. Pylades is the same.

**Problem.** `processMappings()` assigns `midiParam[id].paramQuantity` and then calls `process()` and
`getValue()`, which dereference `paramQuantity`
([ScaledMapParam.hpp](../../src/digital/ScaledMapParam.hpp), `getValue()` has no null check). If the UI
thread's reset lands between those steps, the engine thread dereferences a null pointer.

**Failure scenario.** Unmap or re-learn a slot from the menu while that slot's controller is moving. The
window is small.

**Suggested fix.** Split the work by thread. The UI thread requests the clear (atomic flag or small
queue). `process()` resets `nprns[id]` and `midiParam[id]` and acknowledges. The UI thread then calls
`updateParamHandle()`, which must stay off the engine thread because it takes the exclusive lock.

**Fix (stage 6).** Simpler than the suggestion: `unmapSlot()` unmaps the slot first, with the locking
`updateParamHandle()`. Once it returns, `process()` sees the slot as unmapped and skips it, so the UI
thread resets it and then maps it again. The module stress tests in `tests/stress_module_cases.hpp` found
that `process()` still read the adapter of an unmapped slot and reset it in `resendFeedback()`; it now
checks the slot's module first, and `mapLen` is atomic.

### T9. Command flags shared between threads as plain `bool`

**Where.** `e1ProcessNext/Prev/Select/Apply` ([OrestesOne.cpp:364-367](../../src/OrestesOne.cpp#L364-L367))
and the `oscProcess*` flags ([Pylades.cpp:326-343](../../src/Pylades.cpp#L326-L343)) are set on the engine
thread and read and cleared on the UI thread. `e1SelectedModulePos` (a `Vec`) is written with them.
`receiving` and `sending` are toggled on the UI thread and read in `process()`.

**Problem.** Formally a data race. In practice a request can be lost if the UI clears a flag just as the
engine sets it again, and `e1SelectedModulePos` can be read half-updated. Low impact.

**Suggested fix.** Make the flags `std::atomic<bool>` and use `exchange(false)` to read-and-clear. Publish
`e1SelectedModulePos` before setting its flag.

**Fix (stage 6).** The commands are bits in one `std::atomic<uint32_t>` (`MappingModule::requestCommand()`,
`takeCommand()`). The selected module's position is two atomics, written before the `CMD_SELECT` bit.

### T10. Module change on the UI thread shares the engine thread's SysEx buffer

Found while doing stage 5 of the work order, and fixed there.

**Where.** `expMemApply()` and `expMemApplyRackMapping()` run on the UI thread (the widget's prev, next and
apply buttons, and its menus). They call `changeE1Module()` on `midiCtrlOutput`. `process()` uses the same
`E1MidiOutput` for control updates, the module list and the end of a module change. All of them built their
SysEx in one member `midi::Message m`.

**Problem.** If a module change overlaps a control update, both threads write `m.bytes` at once, so the E1
can get a mixed-up message. The `std::vector` can also be reallocated under the other thread.

**Fix (stage 5).** `E1Link` builds `beginModuleChange()` in its own `uiMessage` buffer. Rack's MIDI output
driver queues messages and sends them from its own thread, so the two threads' calls to `sendMessage()`
are safe.

## Reproducing

```sh
RACK_DIR=~/Projects/Rack-SDK make -C tests tsan
```

This builds the unit tests plus `tests/stress_osc_threading.cpp` with ThreadSanitizer, into `tests/build/tsan`.
At `4ffadbe` it reports 16 data races (T4, T5) and exits non-zero. All three stress tests run to completion.
Since stage 5 of the work order (T4, T5 fixed) it reports nothing and all tests pass.
The module-level findings (T1, T3, T7, T8) are in code the unit tests cannot reach without changing `src/`;
the failure scenarios above are the manual way to provoke them in Rack. As timing bugs, they will not
reproduce reliably.

## Noticed outside this phase

For the controller-protocol phase: `parseE1SysEx()` checks only `msg.getSize() < 7`
([OrestesOne.cpp:926](../../src/OrestesOne.cpp#L926)), then reads `bytes.at(7)` and `bytes.at(8)`
([:936](../../src/OrestesOne.cpp#L936), [:996](../../src/OrestesOne.cpp#L996)). A short SysEx message throws
`std::out_of_range` on the engine thread, which terminates Rack. The select command reads two floats from
offset 6 with no length check at all ([:981-983](../../src/OrestesOne.cpp#L981-L983)).

### T11. Slot settings changed from the menus while `process()` reads them

Found while doing stage 6 of the work order. The label part is fixed in stage 7 (see the end of this section).

**Where.** The slot menus (`MapModuleBase.hpp`, the module widgets) set a mapped slot's `textLabel`,
`midiOptions`, `nprns[id].nprnMode` and NRPN, and its `rackParam` limits and slew, on the UI thread.
`processMappings()` and the feedback functions read them in `process()`.

**Problem.** Most are ints and floats, where a race gives at worst one wrong value. `textLabel` is a
`std::string` that the feedback copies while the menu can assign it, which can read freed memory.

**Failure scenario.** Rename a mapped slot's label from the menu while its control is moving.

**Suggested fix.** Unmap the slot around a change, as `clearMap()` does, or hand the change to `process()`
through a queue.

**Stage 7.** Fixed for the label, the one that can crash: `setSlotLabel()` changes it while the slot is
unmapped (`unmapSlot()`, then `remapSlot()`). Applying a library entry or the rack mapping, and learning a
control, also wrote a slot's NRPN, label and settings after mapping it: they now write them first and map the
slot last (`mapSlot()`). The module stress tests now apply library entries and edit labels, and
ThreadSanitizer reports nothing.

Left as they are: the menu sliders and options (slew, limits, NRPN mode, MIDI options) still write ints and
floats of a mapped slot while `process()` reads them. In practice a race there gives at worst one wrong
value, not a crash, but it is still a data race by the C++ rules.
