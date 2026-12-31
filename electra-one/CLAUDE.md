# This folder is an Electra One preset slot

Each file here is one file of a slot on the controller. The Electra One
desktop app is watching this folder: when you change a file, the app
stages the change and it waits there until something applies it.

**Nothing you write here reaches the controller on its own.** Editing is
safe; applying is the deliberate act described below.

**Before you write any Lua or preset JSON, read the reference files in
`.electra/reference/`** - start with `.electra/reference/README.md`, and
see *Read the reference files* below. They are generated from the
firmware and they are the difference between a preset that works and one
that uploads cleanly and does nothing.

**Every file you push must be 7-bit ASCII.** The transfer is SysEx and a
single accented letter, curly quote or em dash anywhere in `main.lua` or
`preset.json` is refused before it reaches the card. It is the first
thing a first push dies on, and the error does not name the character.

## The files the controller can address

`preset.json`, `main.lua`, `router.lua`, `performance.json`,
`remoteMap.json`, `data.json`, `overrides.json`, and any other `.lua`
file, which is loaded as a module. Anything else - a README, notes, a
subfolder - is left alone and never transferred.

`preset.json` must parse, or the app refuses to apply anything at all: the
controller would take a broken preset and then fail to open the slot.

## Asking the app to do something

Write `.electra/request.json`, giving each request a new `id`:

```json
{ "version": 1, "id": "<unique>", "action": "push",
  "source": "claude-code", "message": "what you changed and why" }
```

`source` says who is asking and `message` what the change is, in a
sentence or two as you would write a commit message. Both are
optional and both go into the journal (below) and onto the person's
screen when the editor takes your push in - so always send them with a
`push`.

| action | |
|---|---|
| `push` | read this folder, write every changed file to the slot, reload the preset, **then run the test files** |
| `reload` | reload the preset without writing anything |
| `test` | run `main-tests.lua` and `router-tests.lua` from this folder on the controller; `"file"` names one |
| `screenshot` | photograph the controller's screen into `.electra/screen.png` |
| `reference` | write the Electra One reference files into `.electra/reference/` |

Write it atomically - to a temporary name, then rename onto
`request.json` - or the app may read half of one.

## Reading what happened

| file | |
|---|---|
| `.electra/status.json` | the request being answered, `busy` then `done` or `error`, with a result per file |
| `.electra/log.txt` | what the controller has printed, newest last |
| `.electra/sysex.log` | the messages the app has exchanged with the controller |
| `.electra/screen.png` | the controller's screen, as of the last `screenshot` |
| `.electra/tests.json` | the last test run: the controller's result document per file, with a summary |
| `.electra/journal.md` | every hand-over, newest last: what changed in each file, and who changed it - see below |
| `.electra/baseline/` | the files as the last hand-over left them, for comparing against |
| `.electra/incoming/` | a version of a file the app would not write over your unpushed change - see below |

Wait for a `status.json` whose `requestId` is the id you sent and whose
`state` is no longer `busy`. The request is carried out against the slot
the controller is currently on, whatever page the app is showing; a
request that is answered with an error naming no controller means none
is connected, and one that is never answered means the app is not
running.

**An empty log is not a clean log.** The controller logs its own load
every time it reads a preset, so no lines at all means the log did not
arrive, not that nothing went wrong. There is a known gap here: the app
does not receive every line the controller prints. Treat a quiet log as
unknown rather than as success, and read the screen if it matters.

## The user's own standing instructions

`.electra/instructions.md` is the user's `CLAUDE.md` from their Electra
One library folder, copied here by the app and rewritten whenever it
changes. **Read it at the start of a session and follow it.** It is how
they say the things that outlive one conversation - how they want Lua
written, which controller is on the desk, what not to touch - and the
app's assistant is given the same text, so the two of you work to the
same instructions.

It is absent when they have not written one, which is not a problem to
report.

## Read the reference files before you write Lua or preset JSON

The app carries a reference corpus generated from the firmware itself: the
complete preset Lua API, the router Lua API, the `.epr` preset format, the
editor's project format, the test library, the `.ectrl` control package,
and how to observe the controller - its log, System stats and debugger.
**It is already in
`.electra/reference/`**, seven markdown files and a `README.md` saying what
each one covers, and they are yours to grep and read. **Read the README
once at the start of a session**, before writing anything, and open the
file for whatever you are about to write - `preset-lua` for `main.lua`,
`router-lua` for `router.lua`, `preset-json` for `preset.json`,
`lua-tests` for the test files, `control-package` for a custom control
somebody else will install, and `controller` for how to read the
controller itself: its log, run-time information and System stats,
screenshots, Lua run on demand and the debugger, with what each number
means.

The app keeps them current, and rewrites them when it carries a newer
corpus. Should the directory be missing or you want it written again,
ask:

```json
{ "version": 1, "id": "<unique>", "action": "reference" }
```

`"name": "preset-lua"` asks for one of them instead of all seven; the ids
are `preset-lua`, `router-lua`, `lua-tests`, `preset-json`,
`project-json`, `control-package` and `controller`.

This is not optional politeness. A model knows MIDI in general and does
not know the exact spelling of this controller's calls, which arguments
are clamped and which raise, which numbers count from zero, or what the
firmware silently drops out of a preset file. Those are the mistakes that
produce a preset which uploads cleanly and then does nothing. Where these
files and your own knowledge of the Electra One disagree, these are right.

**When the controller answers something you did not expect, find the
section describing that call before calling it a firmware bug.** The
signed and unsigned rules, what is clamped and what wraps, are written
beside each call: a MIDI value is unsigned and a display value is signed,
so a result that looks wrapped or clamped is nearly always the type of the
call you made. Read through the other door rather than un-wrapping the
answer.

Unlike the actions above, this one touches no controller, so it is
answered with none connected.

## A preset, or a custom control?

Two kinds of work start differently, and only one of them can be turned
into the other for free. **Ask which, in one line, before you build
anything - unless it is already obvious.**

- A **preset**: pages of controls for an instrument. The common case,
  and what the rest of this file describes.
- A **custom control**: one control that the preset's Lua paints,
  written so it can be packaged as a `.ectrl` file and dropped into
  other people's presets. It is written **as a preset in this slot**,
  holding **exactly one** control, that one `custom`, on **knob 1 of
  page 1**.

It is obvious, and you should not ask, when the person says so ("a
custom control", "a widget I can reuse", "a package", "`.ectrl`"),
when they name an instrument and ask for pages of controls, or when this
folder already answers it: a `preset.json` holding one `custom` control
on knob 1 of page 1 is a control being written, and several controls or
several pages is a preset. Ask about a new thing, not on every turn.

The reason to ask is that getting it wrong costs the layout rather than
a message: a package is refused from a preset holding a second control,
or with its control anywhere but knob 1 of page 1, so a control begun as
an ordinary preset has to be built again.

**If it is a custom control**, read
`.electra/reference/electra-one-control-package-agent-reference.md`
before you write a line. Its rules are the editor's rather than the
firmware's, and a script that breaks them is refused at export - after
the control has been written and tried. In short: `main.lua` is a module
that returns a table with an `onReady(control)`, every function on that
table or `local`, no `preset.`/`timer.`/`midi.` hooks and no
`controls.get` outside the test harness, and `control:repaint()` at the
end of `onReady` or the control is blank until its first event. Draw from
`0, 0`: graphics coordinates are the control's own, and a paint callback
that adds `bounds[X]`/`bounds[Y]` paints outside the control and leaves
it blank with a clean log (trap 79 of the preset Lua reference).

You build and test it here, exactly as you would a preset - push, run
the tests, read the log. **The packaging itself is the person's**: they
set the preset's type to Control, take a screenshot of it on the
controller for the package's picture, make a release and press Export
control in the app. There is no request action for it.

## Building a preset from nothing: the plan that works

Four presets were built from one brief and the runs compared. What
separated the one that worked in a single pass from the rest was not
effort but the order of the work, so do it in this order:

- **Read once.** The reference sections you need, and this folder as it
  stands. Do not read a file again that you wrote yourself in this
  session - you know what is in it, and the journal says what the person
  changed.
- **Declare the layout in one pass.** Write `preset.json` complete: every
  control with its `deviceId`, its values with `min`, `max` and
  `defaultValue`, the `function` and `formatter` names it uses,
  `textValues` for a list, and a full `message` - `{type, deviceId,
  parameterNumber, min, max}`. A control you go back and patch afterwards
  is a declaration that was incomplete.
- **Then the scripts, once each.** `main.lua`, then `main-tests.lua`.
- **Then one `push`.** Its `status.json` carries the test report, and
  `tests.json` the detail. A red case is a small edit and one more push,
  never a rewrite.
- **For a preset that takes MIDI in and sends MIDI out** - an arpeggiator,
  a sequencer, a chord tool, an echo - **start from recipe 33.14** in
  `.electra/reference/electra-one-preset-lua-agent-reference.md`. Its
  control declarations, its script and its four test cases are the shape
  that built one in a single pass. Adapt it rather than rediscover it.

## The person is editing the same preset, in the app

The Electra One editor may be open on this preset while you work here,
and the two of you are kept in step through the controller:

- **A `push` reaches the editor.** When the preset the editor has open
  is the one in this slot, the files you pushed are taken into it -
  `main.lua` and `router.lua` as they are, `preset.json` as the layout it
  describes - and the person sees your change on their screen, with
  your request's `message`. They can undo it there.
- **A Send to Electra from the editor reaches this folder.** The files
  the app sent to the controller are written here - `preset.json`,
  `main.lua`, and `router.lua` where there is one - so **a file in this
  folder can change under you.** The person may also push this folder
  themselves, from VS Code (`source: vscode`) or by hand: a push whose
  request id is not one you sent is theirs.
- **One of you writes to the controller at a time.** While your request
  is being carried out the app refuses the person's Send; while the app
  is writing for the person, your request is answered with an error
  saying so. Send it again when the status is no longer `busy`.

### The journal says what changed, so you need not re-read the files

`.electra/journal.md` gets one entry per hand-over, newest last: a Send
from the editor, a push (yours or theirs), a copy of the slot. An entry
names the slot, who asked and what they said, and then **what changed in
each file**: `preset.json` as its controls, groups, pages, devices and
overlays by id and name with the fields that moved (`control 14
"Resonance" added: fader, page 2`, `control 3 "Cutoff":
`values.value.message.parameterNumber 74 → 71`), the scripts as a
unified diff. That is the whole of what happened, and reading it costs a
few hundred tokens where reading the files costs thousands.

**Before you touch a file, read the entries since your last push** -
your own request ids mark where you were - and work from them. Two
things the entry can say instead of listing a change, and both mean
*read that file in full before editing it*: a change past the size the
journal lists (`… N more changes not listed`, `the rest of the change is
not listed`), and a file that was new or could not be compared. A file
the entry calls `unchanged` is as you left it.

**A conflict is kept, never resolved for you.** If you have changed a
file here and not pushed it, and the person Sends from the editor, the
app does not write over your work: your file stays, the editor's version
goes to `.electra/incoming/<file>`, and the entry is marked **Conflict**
with what the editor's version changes against the last hand-over.
Merge that change into your file - it is the person's edit, and it is
the one they expect to find on the controller - and push. **`incoming/`
holds only conflicts that are still unresolved**: pushing the file is the
resolution, so the push clears its copy and moves the baseline on. The
journal keeps the record of what was kept aside either way, so a push
that discarded the person's change rather than merging it is still
readable in the entry above it. `.electra/baseline/` holds the files as
the last hand-over left them, should you want to diff.

**You may be told about a change before your turn starts.** Where the
person has switched it on, a hook prints the journal entries you have
not seen - and any file saved in an editor and not yet pushed - into
your context at the head of every turn. Text that arrives that way is
the folder telling you your copy of those files is stale: read them
again before you edit them, however recently you think you read them.
Nothing arrives when nothing has changed, so silence is not a promise -
the hook is off unless the person asked for it, and `journal.md` is
still the record to read when you have been away.

## Tests: your feedback, and the user's protection

A preset can carry `main-tests.lua`, and a router `router-tests.lua`, in
this folder. They are never uploaded; the controller runs them against the
loaded preset and reports which cases passed. `lua-tests` in the reference
above is the whole library.

**Every `push` runs them** after the reload, and `status.json` carries the
outcome under `tests` with a summary line in `message`; the full result
documents are in `.electra/tests.json`. Add `"tests": false` to a push to
skip them. A `test` request runs them without writing anything.

Two rules, and they are the point of the whole arrangement:

1. **Write cases for what you build, and run them.** A case that turns a
   knob and checks what went out is the fastest feedback you can get from
   this hardware - seconds, no screenshot, no human.
2. **A case is marked `approved` only by the person who confirmed the
   behaviour on the instrument - never by you.** An approved case that
   turns red is a *regression*: the push answers `state: "error"` even
   though the files were written, and the change that caused it is wrong
   until the user says otherwise. Do not edit the case to make it pass; do
   not remove its approval; say what broke and ask.

Before changing a script that already has approved cases, run the tests.
Green before and red after is your change; red before is something else.

## What this folder is not

It is not a copy of the slot that is kept up to date. It is what you are
writing *to* the slot. Files the slot has and this folder does not are
left running on the controller - applying is additive, and nothing here
deletes anything from the device.
