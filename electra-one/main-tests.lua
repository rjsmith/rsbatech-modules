-- Tests for the VCV Rack 2 (Orestes-One) preset.
-- Run by the controller after every push; nothing here is uploaded.
-- Cases run in file order on the same Lua state as main.lua.

-- A packed-NRPN SysEx as Orestes-One sends it:
-- F0 00 7F 7F 00 <nrpn msb> <nrpn lsb> <value msb> <value lsb> F7
local function packedNrpn(nrpn, value)
  local block = SysexBlock()
  block:writeBytes({ 0xF0, 0x00, 0x7F, 0x7F, 0x00,
                     nrpn >> 7, nrpn & 0x7F, value >> 7, value & 0x7F, 0xF7 })
  return block
end

-- The input a message from Orestes-One arrives on: USB device, port 1
local FROM_RACK = { interface = USB_DEV, port = PORT_1 }

local function hexBlock(text)
  local block = SysexBlock()
  block:writeHex(text)
  return block
end

local SETTINGS = {
  { key = "settingDoubleTapEnabled",     parameter = 312 },
  { key = "settingPageNavEnabled",       parameter = 313 },
  { key = "settingRackEnabled",          parameter = 314 },
  { key = "settingApplyEnabled",         parameter = 315 },
  { key = "settingSelectModulesEnabled", parameter = 316 },
  { key = "settingPrevEnabled",          parameter = 317 },
  { key = "settingNextEnabled",          parameter = 318 },
  { key = "settingResetEnabled",         parameter = 319 },
  { key = "settingReloadMMLEnabled",     parameter = 320 },
}

-- E2: each setting is what was saved, and on where nothing was saved.
-- Before the fix the load-time toggle calls turned every unsaved setting off.
-- On a slot whose data.json saves all nine this passes either way.
test.case("settings load as saved, and on when not saved", { approved = "2026-12-24" }, function()
  local saved = {}
  recall(saved)
  initSettingsPage()
  for _, s in ipairs(SETTINGS) do
    local expected = 127
    if saved[s.key] == false then expected = 0 end
    test.eq(parameterMap.get(1, PT_NONE, s.parameter), expected, s.key)
  end
end)

-- E3: feedback from Rack reaches control 2 at both ends of the range,
-- and control 121 (NRPN 119) has a virtual entry to receive it.
test.case("packed NRPN from Rack moves the control", { approved = "2026-12-24" }, function()
  test.clear()
  midi.onSysex(FROM_RACK, packedNrpn(0, 16383))
  test.eq(parameterMap.get(1, PT_VIRTUAL, 0), 16383, "NRPN 0 at 16383")
  midi.onSysex(FROM_RACK, packedNrpn(0, 0))
  test.eq(parameterMap.get(1, PT_VIRTUAL, 0), 0, "NRPN 0 at 0")
  midi.onSysex(FROM_RACK, packedNrpn(119, 8192))
  test.eq(parameterMap.get(1, PT_VIRTUAL, 119), 8192, "NRPN 119, control 121")
  test.tick()
  test.none(test.sent(), "feedback is not echoed back to Rack")
end)

test.case("turning control 2 sends a packed NRPN", { approved = "2026-12-24" }, function()
  test.turn(2, 0)
  test.clear()
  test.turn(2, 200)
  local sent = test.sent()
  test.count(sent, 1)
  test.eq(sent[1].type, SYSEX)
  local expected = { 0xF0, 0x00, 0x7F, 0x7F, 0x00, 0x00, 0x00, 0x01, 0x48, 0xF7 }
  test.eq(#sent[1].data, #expected, "length")
  for i = 1, #expected do
    test.eq(sent[1].data[i], expected[i], "byte " .. i)
  end
end)

-- Major.minor must match; patch and any suffix may differ.
test.case("the version check shows and hides the warning", { approved = "2026-12-24" }, function()
  local warning = groups.get(272)
  o1Version("2.2.0")
  test.eq(warning:isVisible(), true, "2.2.0 is incompatible")
  o1Version("2.1.10-abc")
  test.eq(warning:isVisible(), false, "2.1.10-abc is compatible")
end)

-- E7: page 2 starts at NRPN 37, so a mapping up to 37 has a page 2.
test.case("the next-page hint shows when page 2 has a control", { approved = "2026-12-24" }, function()
  pages.display(1)
  test.tick()
  test.eq(pages.getActive():getId(), 1, "on page 1")
  local hint = groups.get(262)
  changeE1Module("Test", 0, 0, 36)
  endChangeE1Module()
  test.eq(hint:isVisible(), false, "maxId 36: nothing on page 2")
  changeE1Module("Test", 0, 0, 37)
  endChangeE1Module()
  test.eq(hint:isVisible(), true, "maxId 37: one control on page 2")
end)

-- E6: the handler reads ten bytes; a shorter message is ignored.
test.case("a short SysEx is ignored", { approved = "2026-12-24" }, function()
  local ok, err = pcall(midi.onSysex, FROM_RACK, hexBlock("F0 00 7F 7F 00 F7"))
  test.ok(ok, err)
  ok, err = pcall(midi.onSysex, FROM_RACK, hexBlock("F0 F7"))
  test.ok(ok, err)
end)

-- E8: a message on another port is not Orestes-One's and is ignored.
test.case("SysEx on another port is ignored", function()
  midi.onSysex(FROM_RACK, packedNrpn(5, 100))
  test.eq(parameterMap.get(1, PT_VIRTUAL, 5), 100, "port 1 is taken")
  midi.onSysex({ interface = USB_DEV, port = PORT_2 }, packedNrpn(5, 200))
  test.eq(parameterMap.get(1, PT_VIRTUAL, 5), 100, "port 2 is ignored")
  midi.onSysex({ interface = MIDI_IO, port = PORT_1 }, packedNrpn(5, 300))
  test.eq(parameterMap.get(1, PT_VIRTUAL, 5), 300, "port 1 on DIN is taken")
end)

