-- Preset compatibility check
-- assert(
--     controller.isRequired(MODEL_MK2, "4.0.0"),
--     "Version 4.0.0 or higher is required"
-- )

--
-- ** Global variables
--
local SEMVER_PATTERN <const> = "^(%d)%.(%d+)%.%d+"
local E1_PRESET_VERSION <const> = "2.1.10"
local e1MajorVersion, e1MinorVersion = string.match(E1_PRESET_VERSION, SEMVER_PATTERN)
-- Mapped Parameters - related
local maxControllerId -- Sent from VCVRack, this is the highest mapped controller id used for current displayed mapping.

-- Module Select - related
local VCVRackModuleList = {}
local pagePosition = {startCol = 1, startRow = 1}
local PAGE_INCREMENT <const> = 5
local numGridRows = 0
local maxGridCols = 0
local moduleGrid = {} -- table of all mapped VCVRack patch module rows, each row is a sub-table of mapped modules in that row
local currentModuleGrid = {} -- table of current select module grid page control id vs mapped module name, rack Y & X positions
local lastSelectedModulePos = {} -- y, x coords of last selected module
local recentModules = {} -- List of 6 most - recently selected VCvrack modules, by module display name, rack Y & X positions
local pageLabels = {} -- List of page labels for current loaded control mapping
local FIRST_CONTROL_ID <const> = 2
local LAST_CONTROL_ID <const> = 222
local SELECT_MODULE_1ST_CONTROLLER_ID <const> = 225
local RECENT_MODULE_1ST_CONTROLLER_ID <const> = 255
local SELECT_MODULE_ROW_CONTROLLER_ID <const> = 259
local SELECT_MODULE_COL_CONTROLLER_ID <const> = 260

local SETTINGS_DOUBLE_TAP_CONTROLLER_ID <const> = 312
local SETTINGS_PAGE_NAV_CONTROLLER_ID <const> = 313
local SETTINGS_RACK_CONTROLLER_ID <const> = 314
local SETTINGS_APPLY_CONTROLLER_ID <const> = 315
local SETTINGS_SELECT_MODULES_CONTROLLER_ID <const> = 316
local SETTINGS_PREV_CONTROLLER_ID <const> = 317
local SETTINGS_NEXT_CONTROLLER_ID <const> = 318
local SETTINGS_RESET_CONTROLLER_ID <const> = 319
local SETTINGS_RELOAD_MML_CONTROLLER_ID <const> = 320

local E1_WARNING_GROUP_ID <const> = 272 -- on page 1
local MODULE_GRID_WARNING_GROUP_ID <const> = 273 -- on page 12
local MODULE_GRID_TITLE_GROUP_ID <const> = 223 -- on page 12
local FIRST_NEXT_PAGE_GROUP_ID <const> = 262 -- on pages 1-5
local FIRST_PREV_PAGE_GROUP_ID <const> = 267 -- on pages 2-6
local SETTINGS_PAGE_TITLE_GROUP_ID <const> = 290 -- on page 11

-- The VCVRack device (device 1): every SysEx to Orestes-One goes through it, on
-- the port and interfaces set for it, rather than on every interface of port 1
local vcvRack = devices.get(1)
local START_WINDOW_STOP_COUNTDOWN <const> = 10 -- one second

local windowStopCountdown = 0 -- automatic backup restore window rendering
local orestesOneVersion = ""
local START_POLLING_ORESTES_ONE <const> = 50 -- poll every 5 seconds
local pollingOrestesOneCountdown = 0
local isO1Compatible = false
local ignoreEndMML = false -- If true, ignores the endMML() external call (preventing displaying the re-loaded module grid info)

-- User - configurable settings
local settingDoubleTapEnabled = true
local settingPageNavEnabled = true
local settingRackEnabled = true
local settingApplyEnabled = true
local settingSelectModulesEnabled = true
local settingPrevEnabled = true
local settingNextEnabled = true
local settingResetEnabled = true
local settingReloadMMLEnabled = true
-- False until onReady has run: the toggles ignore the calls the firmware
-- makes while loading the preset, which would turn every setting off
local ready = false


-- Development
local debug = 0 -- set to 1 to turn on logging

-- Pot Touch Action Configuration --------------------------------------------

-- Timewindow for second Touch. Hint:too fast DoubleTouches are not recognized
local doubleTouchWindowSize <const> = 5 -- Time = doubleTouchWindowSize * 100ms

-- Valid Pot Combinations
local validCombos = {
  2096, -- 5,6,12
  7,  -- 1,2,3
  14, -- 2,3,4
  28, -- 3,4,5
  56, -- 4,5,6
  67, -- 1,2,7
  133, -- 1,3,8
  193, -- 1,7,8
  448, -- 7,8,9
  896, -- 8,9,10
  1792, -- 9,10,11
  3584, -- 11,12,13
  322,  -- 7,2,9
  644,  -- 8,3,10
  1288, -- 10,4,11
  2576, -- 11,5,12
  195,  -- 1,2,7,8
  390,  -- 2,3,8,9
  780,  -- 3,4,9,10
  1560, -- 4,5,10,11
  3120  -- 5,6,11,12
}

-- Status Variables Pot Touch Action
local potStatus = 0
local doubleTouchWindow = 0
local onePotDoubleTouchWindow = 0
local lastPotTouched = -1

-- enable Timer Events and set Timer Period to 100ms
timer.setPeriod (100)
timer.enable ()

-- Time Callback to handle Time-based Actions
function timer.onTick (ticks)
  if (doubleTouchWindow > 0) then 
    doubleTouchWindow = math.max(0, doubleTouchWindow - ticks)
  end
  if (onePotDoubleTouchWindow > 0) then 
    onePotDoubleTouchWindow = math.max(0, onePotDoubleTouchWindow - ticks)
  end
  
  if (windowStopCountdown > 0) then
    windowStopCountdown = math.max(0, windowStopCountdown - ticks)
    if (windowStopCountdown == 0) then
      -- Automatically resume window rendering, in case something else has got stuck
      log("Resuming window rendering")
      window.resume()
    end  
  end

  if (pollingOrestesOneCountdown > 0 and orestesOneVersion == "") then
    pollingOrestesOneCountdown = math.max(0, pollingOrestesOneCountdown - ticks)
    if (pollingOrestesOneCountdown == 0) then
      -- Poll orestes one to see if it alive and find out what its version is
      sendVCVRackPollVersion()
      -- Then start countdown to next Orestes One poll
      pollingOrestesOneCountdown = START_POLLING_ORESTES_ONE
    end
  end
  
end

function preset.onReady()

    log("VCV Rack 2 preset initialisation")
    -- Initialise E1 with current mapped parameters
    events.subscribe(PAGES | POTS)
    pagePosition = {startCol = 1, startRow = 1}
    resetAllControls()
    
    -- Load previously - saved preset settings
    loadSettingsOnE1()

    -- Set up E-1 Preset Page function mappings
    preset.userFunctions = {
      pot6 = {
          call = onResetControls,
          name = "Reset",
          close = true
      },
      pot7 = {
          call = sendVCVRackPrev,
          name = "Prev Module",
          close = false
      },
      pot8 = {
          call = sendVCVRackNext,
          name = "Next Module",
          close = false
      },
      pot9 = {
          call = sendVCVRackApplyRackMapping,
          name = "Rack",
          close = true
      },
      pot10 = { 
          call = sendVCVRackApply,
          name = "Apply",
          close = true
      },
    }

    -- Print internal preset version on Settings page
    local settingsPageTitle = groups.get(SETTINGS_PAGE_TITLE_GROUP_ID)
    settingsPageTitle:setLabel("SETTINGS  v" .. E1_PRESET_VERSION)
    
    -- Start polling for a Orestes-One module
    pages.display(1)
    showE1Warning("Searching for compatible Orestes-One...", GREEN, true)
    pollingOrestesOneCountdown = START_POLLING_ORESTES_ONE
    orestesOneVersion = ""
    sendVCVRackPollVersion()

    ready = true
end

--
-- Handle incoming MIDI on the Data port from Orestes-One
-- Forward to mapped E1 parameter
--
function midi.onSysex(midiInput, sysexBlock)

  -- Only Orestes-One's port: the port set for the VCVRack device
  if (midiInput.port ~= vcvRack:getPort()) then return end

  -- A packed NPRN message is 10 bytes; reading past the end raises
  if (sysexBlock:getLength() < 10) then return end

  -- Check for Orestes-One custom MIDI manufacturer id
  if (sysexBlock:peek(2) ~= 0x00 or sysexBlock:peek(3) ~= 0x7F or sysexBlock:peek(4) ~= 0x7F) then return end
        
  -- Ignore if not a Packed NPRN message
  if (sysexBlock:peek(5) ~= 0) then return end

  local parameter = (sysexBlock:peek(6) << 7) + (sysexBlock:peek(7) & 0x7F)
  local value = (sysexBlock:peek(8) << 7) + (sysexBlock:peek(9) & 0x7F)

  -- Send to parameter map
  parameterMap.set(1, PT_VIRTUAL, parameter, value)

end

--
-- Send outbound packed NPRN to Orestes One if E1 control has been changed
--
function parameterMap.onChange(valueObjects, origin, midiValue) 

  -- If change has come from E1, emit Midi message to Orestes-One in VCVRack
  if (origin ~= INTERNAL) then return end

  local control = valueObjects[1]:getControl()
  local parameter = control:getId() - 2
  
  if (parameter > LAST_CONTROL_ID) then return end
  
  -- Build Packed NPRN MIDI message
  --    * [1-3]       0x00 0x7F 0x7F Placeholder MIDI Manufacturer Id
  --    * [4]         0x00 Control update
  --    * [5]         NPRN id MSB (0-127)
  --    * [6]         NPRN id LSB (0-127)
  --    * [7]         Value MSB (0-127)
  --    * [8]         Value LSB (0-127)
  local sysexBlock = {}
  table.insert(sysexBlock, 0x00)
  table.insert(sysexBlock, 0x7F)
  table.insert(sysexBlock, 0x7F)
  table.insert(sysexBlock, 0x00)
  table.insert(sysexBlock, parameter >> 7)
  table.insert(sysexBlock, parameter & 0x7F)
  table.insert(sysexBlock, midiValue >> 7)
  table.insert(sysexBlock, midiValue & 0x7F)
  
  vcvRack:sendSysex(sysexBlock)

end


--
-- Event Callbacks
--

function events.onPotTouchChange(potId, controlId, touched)
  --log("potId: " .. potId .. ", controlId: " .. controlId .. ", touched: " .. (touched and "yes" or "no"))
  -- The "onPotTouchChange" function introduced in v4.0.0c returns 1 - based potIds, so we convert to 0 - based potIds for compatability with
  -- previous code.
  executePotTouchActions(potId - 1, controlId, touched)
end

function events.onPageChange(newPageId, oldPageId)
  -- Reset single / multi touch pot status now we have just switched page
  potStatus = 0
  doubleTouchWindow = 0
  onePotDoubleTouchWindow = 0
  lastPotTouched = -1

  -- If switching to module select page, set focus to 3rd active control set, so row and col faders are immediately usable
  if(newPageId == 12 and oldPageId ~= 12) then
    if (settingReloadMMLEnabled == true) then
      -- Kick off sequence to get module list from Orestes-One VCVrack plugin and display module grid
      clearModuleGrid()
      sendVCVRackMList()
      setModuleGridTitle("MODULE SELECT GRID")
    else
      -- Skip reloading module list, which allows user to select next module faster on VCVRack patches with lots of modules
      log("Skipping re-loading modules list because RE-LOAD LIST setting is disabled")
      displayMappedModules()
      setModuleGridTitle("MODULE SELECT GRID - SKIPPING RE-LOADING LIST")
    end  
  elseif (newPageId <= 6) then showNextPageHint()
  elseif (newPageId == 11 and oldPageId ~= 11) then 
    initSettingsPage()
  end  

end
-- 
-- ** Functions called from VCVRack
--

-- Start of changing displayed VCVRack module controls
-- VCVRack will then send a E1 sysex updateControl command for every mapped knob,
-- followed by a final endChangeE1Module lua function call.
function changeE1Module(moduleName, moduleY, moduleX, maxId)
  log("changeE1Module " .. moduleName)
  windowStopCountdown = START_WINDOW_STOP_COUNTDOWN
  window.stop() -- resumed in the endChangeE1Module function call
  resetControls(true)
  changePageModuleLabels(moduleName)
  if (moduleY ~= 0 and moduleX ~= 0) then
    -- not changing to a rack mapping
    info.setText(findModuleGridRowColPositions(moduleY, moduleX))
  end  
  maxControllerId = maxId;
end

-- Change control page name
function changePageLabel(label, pageId) 
  if (pageId < 1 or pageId > 6) then return end
  local page = pages.get(pageId)
  page:setName(label)
end

-- Final tidy up after new control mappings have been synced
function endChangeE1Module()
  hideUnmappedControls()
  window.resume()
  showNextPageHint()
  -- Only on the control pages: Settings (11) and Select Module (12) keep their control set
  if (pages.getActive():getId() <= 6) then pages.setActiveControlSet(1) end
  windowStopCountdown = 0
end

-- Start of Mapped Module List
function startMML()
  VCVRackModuleList = initVCVRackModuleList()
end

-- Mapped Module List Item
-- y & x are the module rack Y and x position coordinates
function mappedMI(moduleDisplayName, y, x)
  --log("mappedMI ".. moduleDisplayName.. ", y " .. y .. ", " .. x)
  addModuleToVCVRackModuleList(VCVRackModuleList, moduleDisplayName, y, x)
end

-- End of Mapped Module List, now display module grid
function endMML()
  if (ignoreEndMML) then 
    log ("Ignoring endMML call")
    return
  end

  displayMappedModules()
end

function resetAllControls()
  windowStopCountdown = START_WINDOW_STOP_COUNTDOWN
  window.stop()
  resetControls(false)
  window.resume()
  windowStopCountdown = 0
end


function o1Version(version)
  log("Orestes One version " .. version)
  -- Check Orestes One compatability against E1 preset 
  if (isO1CompatibleWithE1(version)) then
    log("Hurrah! OrestesOne is connected and will work with this E1 Preset")
    isO1Compatible = true
    showE1Warning("", GREEN, false)
    orestesOneVersion = version
    -- Stop version polling
    pollingOrestesOneCountdown = 0
    onResetControls({}, 1)
  
    -- We now know we have a live compatible Oresteds-One to talk to
    -- Ask it for its current loaded parameter mappings
    sendVCVRackResendMIDIFeedback()
  else
    isO1Compatible = false
    print("WARN: Connected Orestes-One v " .. version .. " is not compatible with this E1 preset version " .. E1_PRESET_VERSION .. ", keep searching ...")
    -- Show warning on page 1
    showE1Warning("Incompatible Orestes-One v" .. version .. "!", RED, true)
    -- Keep looking for a compatible Orestes-One somewhere out in MIDI-land ....
    pollingOrestesOneCountdown = START_POLLING_ORESTES_ONE
  end
end
--
-- ** Local action button handlers
--
function showE1Warning(msg, color, visible)
  local warningGroup = groups.get(E1_WARNING_GROUP_ID)
  warningGroup:setLabel(msg)
  warningGroup:setColor(color)
  warningGroup:setVisible(visible)
end

function showModuleGridWarning(msg, color, visible)
  local warningGroup = groups.get(MODULE_GRID_WARNING_GROUP_ID)
  warningGroup:setLabel(msg)
  warningGroup:setColor(color)
  warningGroup:setVisible(visible)
end

function setModuleGridTitle(msg)
  local titleGroup = groups.get(MODULE_GRID_TITLE_GROUP_ID)
  titleGroup:setLabel(msg)
end

function onResetControls(valueObject, value)
  if(value == 0) then return end
  windowStopCountdown = START_WINDOW_STOP_COUNTDOWN
  window.stop()
  resetControls(true)
  pagePosition = {startCol = 1, startRow = 1}
  info.setText("")
  windowStopCountdown = 0
  window.resume()
end

function sendVCVRackNext(valueObject, value) 
  if(value == 0) then return end
  vcvRack:sendSysex({0x00, 0x7f, 0x7f, 0x01, 0x01} )
end

function sendVCVRackPrev(valueObject, value) 
  if(value == 0) then return end
  vcvRack:sendSysex({0x00, 0x7f, 0x7f, 0x01, 0x02} )
end

function sendVCVRackApply() 
  vcvRack:sendSysex({0x00, 0x7f, 0x7f, 0x01, 0x07} )
end

function sendVCVRackMList()
 print("Send VCVRackMlist")
 ignoreEndMML = false
 vcvRack:sendSysex({0x00, 0x7f, 0x7f, 0x01, 0x04} )
end

function sendVCVRackResendMIDIFeedback()
  -- log("Sending re-send MIDI feedback command")
  vcvRack:sendSysex({0x00, 0x7f, 0x7f, 0x01, 0x06} )
end

function sendVCVRackApplyRackMapping()
  -- log("Sending Apply Rack Mapping command")
  vcvRack:sendSysex({0x00, 0x7f, 0x7f, 0x01, 0x08} )
end

function sendVCVRackPollVersion()
  vcvRack:sendSysex({0x00, 0x7f, 0x7f, 0x01, 0x09} )
end

-- Called from any select module button on the Select Module Grid page
function selectModule(valueObject, value)
  if (value == 0) then return end
 
  local control = valueObject:getControl()
  local controlId = control:getId()
  --log("Select module " .. currentModuleGrid[controlId].name .. ", y " .. currentModuleGrid[controlId].y .. ", x = " .. currentModuleGrid[controlId].x)
  if (currentModuleGrid[controlId] ~= nil) then
    ignoreEndMML = true
    doSelectModuleToVCVRack(currentModuleGrid[controlId].name, currentModuleGrid[controlId].y, currentModuleGrid[controlId].x, currentModuleGrid[controlId].row, currentModuleGrid[controlId].col)
  end
end

-- Called from any recent selected module button on the Select Module page
function selectRecentModule(valueObject, value)
  if (value == 0) then return end

  local control = valueObject:getControl()
  local recentModulesIdx = control:getId() - RECENT_MODULE_1ST_CONTROLLER_ID + 1
  --log("Selected recent module " .. recentModulesIdx .. ", " .. recentModules[recentModulesIdx].name)
  if (recentModules[recentModulesIdx] ~= nil) then
    ignoreEndMML = true
    doSelectModuleToVCVRack(recentModules[recentModulesIdx].name, recentModules[recentModulesIdx].y, recentModules[recentModulesIdx].x, recentModules[recentModulesIdx].row, recentModules[recentModulesIdx].col)
  end
end

function doSelectModuleToVCVRack(moduleName, moduleY, moduleX, row, col) 

  local selectModuleSysEx = {0x00, 0x7f, 0x7f, 0x01, 0x03}
  local ySysExBytes = sysex_encode(moduleY)
  local xSysExBytes = sysex_encode(moduleX)
  lastSelectedModulePos = {y = moduleY, x = moduleX}

  for k,v in ipairs(ySysExBytes) do
    table.insert(selectModuleSysEx, v)
  end
  for k,v in ipairs(xSysExBytes) do
    table.insert(selectModuleSysEx, v)
  end
  
  -- Get E1 page ready for newly selected module
  -- NB: This line causes E1 4.0.0a to hang if invoked during a MML load process
  pages.display(1) 

  -- Send Command to VCVRack to change selected module
  vcvRack:sendSysex(selectModuleSysEx)

  addToRecentModulesList(moduleName, moduleY, moduleX, row, col)

  info.setText("r="..row..",c="..col)

end

-- Send a command to VCVRack to reset mapped control to its default value
function doResetVCVRackControl(controlId)
    if (controlId == 0) then return; end

    -- Get MIDI CC number mapped to this E1 control
    local ctrl = controls.get(controlId)
    local val = ctrl:getValue()
    local msg = val:getMessage()
    if (msg == nil or msg:getType() ~= 0) then return end
    local paramNumber = msg:getParameterNumber()
    -- Send a Reset Parameter Command to VCVRack
    local resetParameterSysEx = {0x00, 0x7f, 0x7f, 0x01, 0x05, paramNumber >> 7 , paramNumber & 0x7f}
    vcvRack:sendSysex(resetParameterSysEx)
end

-- Encode float number as length byte + ascii string bytes
function sysex_encode(ord)
  local s = string.format("%g", ord)
  local out = {}
  local slen = #s
  table.insert(out, slen)
  for i = 1, #s do
    table.insert(out, string.byte(s, i))
  end
  return out
end

-- Version check
-- returns true if compatible, else false
function isO1CompatibleWithE1(o1Version)
  -- 1. Check o1Version string is a semantic version string (we only care about major . minor. patch)
  local o1Semver = string.find(o1Version, SEMVER_PATTERN)
  if (o1Semver == nil) then return false end
  local o1MajorVersion, o1MinorVersion = string.match(o1Version, SEMVER_PATTERN)
  return o1MajorVersion == e1MajorVersion and o1MinorVersion == e1MinorVersion
end

--
-- ** Page functions
--

-- Change current module label on all parameter pages
function changePageModuleLabels(moduleName)
  for i = 1 , 186 , 37 do
    groups.get(i):setLabel(moduleName)
    groups.get(i):setVisible(true)
  end
end

function resetPageModuleLabels()
  for i = 1 , 186 , 37 do
    groups.get(i):setLabel("")
    groups.get(i):setVisible(false)
  end
end

-- 
-- Work out if the Next Page & Prev Page groups should be shown on current control page
--
function showNextPageHint()

  local currentPage = pages.getActive()
  local pageNum = currentPage:getId() -- 1-12

  -- The page hints are on the control pages 1-6 only
  if (pageNum > 6) then return end
  
  if (pageNum < 6) then
    -- Next page group
    local nextPageGroupId = FIRST_NEXT_PAGE_GROUP_ID + (pageNum - 1)

    if (maxControllerId == 0) then
      groups.get(nextPageGroupId):setVisible(false)
      return
    end

    -- Compare maxControllerId with pageId to determine if there are more pages with mapped controls
    if ((pageNum * 37) <= maxControllerId) then
      groups.get(nextPageGroupId):setVisible(true)
    else
      groups.get(nextPageGroupId):setVisible(false)
    end  
  end  

  if (pageNum > 1) then
    local prevPageGroupId = FIRST_PREV_PAGE_GROUP_ID + (pageNum - 2)

    if (maxControllerId == 0) then
      groups.get(prevPageGroupId):setVisible(false)
      return
    end

    -- Prev page group
    groups.get(prevPageGroupId):setVisible(true) 

  end  

end

function resetControls(alsoSetVisible)

  for i = FIRST_CONTROL_ID - 1, LAST_CONTROL_ID do
      if i == 1 or i == 38 or i == 75 or i == 112 or i == 149 or i == 186 then goto continue end
       
      -- Reset fader
      local fader = controls.get(i)
      fader:setName("")
      if alsoSetVisible then fader:setVisible(true) else fader:setVisible(false) end
      local valueObjects = fader:getValues()

      for v, valueObject in ipairs(valueObjects) do
          valueObject:overrideValue("")
      end  

      parameterMap.set(1, PT_VIRTUAL, i - 2, 0) 
      
      ::continue::
  end

  resetPageModuleLabels()
  for i = FIRST_NEXT_PAGE_GROUP_ID, FIRST_NEXT_PAGE_GROUP_ID + 4 do
    groups.get(i):setVisible(false)
  end
  for i = FIRST_PREV_PAGE_GROUP_ID, FIRST_PREV_PAGE_GROUP_ID + 4 do
    groups.get(i):setVisible(false)
  end

  maxControllerId = 0

  for i = 1, 6 do
    local page = pages.get(i)
    page:setName("Page " .. tostring(i))
  end

end

function hideUnmappedControls()

  -- Hide all controls that do not have a name
  for i = FIRST_CONTROL_ID - 1, LAST_CONTROL_ID do
      if i == 1 or i == 38 or i == 75 or i == 112 or i == 149 or i == 186 then goto continue end
      local fader = controls.get(i)
      if fader:getName() == "" then
        fader:setVisible(false)
      end

      ::continue::
      
  end
end

--
-- ** Functions handling mapped module list and module selection
--

-- Helper functions to parse VCVRack modules list data into LUA tables
function initVCVRackModuleList()
  return {}
end
function addModuleToVCVRackModuleList(VCVRackModuleList, moduleDisplayName, y, x)
  local VCVModuleMapItem = {}
    
  VCVModuleMapItem.name = moduleDisplayName
  VCVModuleMapItem.y = y -- module widget rack vertical position
  VCVModuleMapItem.x = x -- module widget rack horizontal position
  
  table.insert(VCVRackModuleList, VCVModuleMapItem) 
  
end

-- Function to build a grid structure of mapped modules and display on 6x6 button grid
function displayMappedModules()
  windowStopCountdown = START_WINDOW_STOP_COUNTDOWN
  window.stop()
  showModuleGridWarning("", GREEN, false)
  resetModuleSelectGrid()
  setModuleSelectGridInRowColOrder(VCVRackModuleList)
  displayRecentModules()
  window.resume()
  windowStopCountdown = 0
  -- Activate 3rd control set so row and col knobs can be immediately used to scroll around the grid
  pages.setActiveControlSet(3)
end

function resetModuleSelectGrid() 

  for i=SELECT_MODULE_1ST_CONTROLLER_ID,SELECT_MODULE_1ST_CONTROLLER_ID + 29 do
    local ctrl = controls.get(i)
    ctrl:setColor(BLUE)
    ctrl:setVisible(false)
    ctrl:setName("")
  end
  
end

function setModuleSelectGridInRowColOrder(moduleList)

   local moduleGridPage = createModuleGridPage(moduleList)

   mapGridToPageButtons(moduleGridPage, SELECT_MODULE_1ST_CONTROLLER_ID)

end

-- Build page table of rack rows, each row is a table of the mapped modules on that row
-- Assumed that the modules list in moduleList is sorted in top-down , left to right
function createModuleGridPage(moduleList)

  moduleGrid = {}
  local currentModuleGridRowIdx = 0
  local currentModuleGridColIdx = 0
  local currentGridY = 0.0
  local currentModuleGridRow = {}
  numGridRows = 0
  maxGridCols = 0
  -- Check pagePosition has sane values
  if (pagePosition.startRow < 1) then pagePosition.startRow = 1 end
  if (pagePosition.startCol < 1) then pagePosition.startCol = 1 end


  -- First build full grid containing all modules
  for index,tbl in ipairs(moduleList) do
    
    if (tbl["y"] > currentGridY) then
      -- We have found a new row, first add previous row to grid if it has any modules then start new one
      if (currentModuleGridColIdx > 0) then
        moduleGrid[currentModuleGridRowIdx] = currentModuleGridRow
      end  
      
      -- Prepare for new row
      currentModuleGridRowIdx = currentModuleGridRowIdx + 1
      currentModuleGridRow = {}
      currentModuleGridColIdx = 1
      currentGridY = tbl.y
      numGridRows = numGridRows + 1
    end
    
    -- Process next module
    local module = {}
    module.name = tbl["name"]
    module.y = tbl["y"]
    module.x = tbl["x"]
    module.row = currentModuleGridRowIdx
    module.col = currentModuleGridColIdx
    currentModuleGridRow[currentModuleGridColIdx] = module
    maxGridCols = math.max(maxGridCols, currentModuleGridColIdx)
    currentModuleGridColIdx = currentModuleGridColIdx + 1
  end
  moduleGrid[currentModuleGridRowIdx] = currentModuleGridRow
   
  -- Ensure pagePosition is within bounds of grid (e.g. in case rack has removed modules since last redraw)
  pagePosition.startRow = math.min(pagePosition.startRow, numGridRows)
  pagePosition.startCol = math.min(pagePosition.startCol, maxGridCols)
   
  -- Now select 6(col) x 5 (row) grid page, starting from pagePosition
   local moduleGridPage = {}
   local pageRowIdx = 1
   for rowIdx, row in ipairs(moduleGrid) do
     if (rowIdx >= pagePosition.startRow and rowIdx < pagePosition.startRow + 5) then
      
       -- Include this row in the moduleGridPage
       local moduleGridRow = {}
       local pageColIdx = 1
       for colIdx, moduleCol in ipairs(row) do
          if (colIdx >= pagePosition.startCol and colIdx < pagePosition.startCol + 6) then
            -- Include this col in the moduleGridPage row
            moduleGridRow[pageColIdx] = moduleCol
            pageColIdx = pageColIdx + 1
          end
       end
       moduleGridPage[pageRowIdx] = moduleGridRow  
       pageRowIdx = pageRowIdx + 1
     end
   end
  
  return moduleGridPage
end

-- Map grid to module select grid buttons
function mapGridToPageButtons(moduleGridPage, firstControlId)

  local selectGridIdx = 0
  local selectGridRowIdx = 0
  currentModuleGrid = {}

  for rowIdx, row in ipairs(moduleGridPage) do
    selectGridRowIdx = selectGridRowIdx + 1
    -- log("rowIdx " .. rowIdx .. ", selectGridRowIdx " .. selectGridRowIdx)
    if (selectGridRowIdx > 5) then
      break
    end
    
    for colIdx, col in ipairs(row) do
      local modulePos = {}
      modulePos.x = col.x
      modulePos.y = col.y
      local ctrlId = firstControlId + selectGridIdx
      -- log("col " .. colIdx .. ", selectGridIdx " .. selectGridIdx .. ", ctrl id" .. ctrlId)
      if (ctrlId < firstControlId + 30) then
        local btnCtrl = controls.get(ctrlId)
        if (modulePos.y == lastSelectedModulePos.y and modulePos.x == lastSelectedModulePos.x) then
          -- This is the currently - selected module
          btnCtrl:setColor(WHITE)
        else  
          btnCtrl:setColor(BLUE)
        end  
        btnCtrl:setVisible(true)
        btnCtrl:setName(col.name)
        currentModuleGrid[ctrlId] = { name = col.name, y = col.y, x = col.x, row = col.row, col = col.col }
      end
      
      selectGridIdx = selectGridIdx + 1
    end
    selectGridIdx = 0 + (6 * selectGridRowIdx)
  end
  -- log("completed mapGridToPageButtons")
  info.setText("r=" .. pagePosition.startRow .. "/" .. numGridRows .. ",c=" .. pagePosition.startCol .. "/" .. maxGridCols)
end

-- Find a module located at moduleY, moduleX VCVrack co-ords in moduleGrid table.
-- Return mapped grid row and col string if match found, else empty string
function findModuleGridRowColPositions(moduleY, moduleX)
  if #moduleGrid == 0 then return "" end
  for rowIdx, row in ipairs(moduleGrid) do
    for colIdx, col in ipairs(row) do
      if (col.y == moduleY and col.x == moduleX) then
        return "r="..col.row.."/"..#moduleGrid..",c="..col.col.."/"..#row end
    end
  end
  return ""
end

function displayRecentModules()

  -- Reset recent module buttons
   for i=RECENT_MODULE_1ST_CONTROLLER_ID,RECENT_MODULE_1ST_CONTROLLER_ID + 3 do
    local ctrl = controls.get(i)
    ctrl:setColor(RED)
    ctrl:setVisible(false)
    ctrl:setName("")
  end

  for i=1,#recentModules do
    local ctrl = controls.get(RECENT_MODULE_1ST_CONTROLLER_ID - 1 + i)
    ctrl:setVisible(true)
    ctrl:setName(recentModules[i].name)
    if (lastSelectedModulePos.y == recentModules[i].y and lastSelectedModulePos.x == recentModules[i].x) then
      ctrl:setColor(WHITE)
    else
      ctrl:setColor(BLUE)
    end    
  end

end

function addToRecentModulesList(moduleDisplayName, moduleY, moduleX, row, col)

  
  -- If module is already in list, do nothing
  for i = 1,#recentModules do
    if (recentModules[i].y == moduleY and recentModules[i].x == moduleX) then
      return
    end
  end

  -- Pop newly selected module to start of list
  local mostRecentModule = {}
  mostRecentModule.name = moduleDisplayName
  mostRecentModule.y = moduleY
  mostRecentModule.x = moduleX 
  mostRecentModule.row = row
  mostRecentModule.col = col
  table.insert(recentModules, 1, mostRecentModule)

  -- Truncate list back to max number of recent modules
  if (#recentModules > 4) then
    table.remove(recentModules) -- removes last item in list
  end  

end 

function math.clamp(val, lower, upper)
    if lower > upper then lower, upper = upper, lower end
    return math.max(lower, math.min(upper, val))
end

-- Called from the Page 12 Module Grid "Row" fader
function changeModuleGridRow(valueObject, value) 
  -- ignore if current page is not the module grid page
  if (pages.getActive():getId() ~= 12) then return end

  -- Map the 7bit midi value 0 .. 127 to 1 .. numGridRows
  local newPageRow = math.clamp(math.floor(((numGridRows / 128 ) * (value + 1)) + 0.5), 1, numGridRows)
  if (newPageRow ~= pagePosition.startRow) then
    pagePosition.startRow = newPageRow
    displayMappedModules()
 end   
end

-- Called from the Page 12 Module Grid "Col" fader
function changeModuleGridCol(valueObject, value) 
  -- ignore if current page is not the module grid page
  if (pages.getActive():getId() ~= 12) then return end
  
  -- Map the 7bit midi value 0 .. 127 to 1 .. maxGridCols
  local newPageCol = math.clamp(math.floor(((maxGridCols / 128 ) * (value + 1)) + 0.5), 1, maxGridCols)
  if (newPageCol ~= pagePosition.startCol) then
    pagePosition.startCol = newPageCol
    displayMappedModules()
 end   
end

-- Clears all module select buttons in the module select and recent module list
function clearModuleGrid()
  -- ignore if current page is not the module grid page
  if (pages.getActive():getId() ~= 12) then return end

  resetModuleSelectGrid() 

  -- Reset recent module buttons
  for i=RECENT_MODULE_1ST_CONTROLLER_ID,RECENT_MODULE_1ST_CONTROLLER_ID + 3 do
    local ctrl = controls.get(i)
    ctrl:setColor(RED)
    ctrl:setVisible(false)
    ctrl:setName("")
  end

  showModuleGridWarning("Loading module information...", GREEN, true)

end

function showModuleGridRow(valueObject, value)
  return pagePosition.startRow
end

function showModuleGridCol(valueObject, value)
  return pagePosition.startCol
end

---------------------------------------------- 
-- PotTouchAction Functions
----------------------------------------------
function handleDoublePotTouch(controlId, potId) 

  local currentPage = pages.getActive()
  local currentPageId = currentPage:getId()

  -- Single pot double touch actions
  -- page: Controls
  if (currentPageId <= 11 ) then
    if (settingDoubleTapEnabled == true) then
      doResetVCVRackControl(controlId)
    else
      -- log("Skipping double tap")
    end    
  else
    -- page 12 module select single pot double-tap actions go here
  end  
end

-- Function to use Pot-Gestures to trigger Actions
-- NB: this function requires 0-based potIds.
function executePotTouchActions(potId, controlId, touched)

  -- log("potId " .. potId ..", controlId " .. controlId .. ", touched " .. (touched and "true" or "false"))

  local currentPage = pages.getActive()
  local currentPageId = currentPage:getId()

  -- Add check to prevent observed occassional reported error:
  -- "error running function 'onPotTouch': ctrlv2/slots/p030.lua:745: attempt to perform arithmetic on a function value"
  if type(potId) ~='number' then
    log("Warning - potId appears to be " .. type(potId))
    return
  end  
  if potId < 0 or potId > 11 then
    log("potId outside of expected range 0-11: " .. potId)
    return
  end  

  -- Calc Pot Status Value where Pot is represented by one bit and PotNr==Bit-Position
  local touchedPotId = 2 ^ potId
  if(touched)
    then
      -- set Bit on Position "PotNR" to 1
      potStatus = potStatus | touchedPotId
    else
      -- set Bit on Position "PotNR" to 0
      potStatus = potStatus & ( 4095  ~ touchedPotId )
  end

  if(touched and isOnePotTouched(potStatus))
  then
    if (potId == lastPotTouched) then
      if (onePotDoubleTouchWindow > 0) then
        -- Double tap on same pot in quick succession has happened
        lastPotTouched = -1
        onePotDoubleTouchWindow = 0
        potStatus = 0
        handleDoublePotTouch(controlId, potId)
        return
      end
    end

    lastPotTouched = potId
    onePotDoubleTouchWindow = doubleTouchWindowSize

    return
  end

  -- Handle multi pot touch
  if (touched and isValidCombo(potStatus))
  then
    -- Place Actions which need multi pot Single Touch here -----------------------
    if(potStatus == 7 and settingPageNavEnabled == true) then pages.display(1) end -- Pots 1,2,3 touched
    if(potStatus == 14 and settingPageNavEnabled == true) then pages.display(2) end -- Pots 2,3,4 touched
    if(potStatus == 28 and settingPageNavEnabled == true) then pages.display(3) end -- Pots 3,4,5 touched
    if(potStatus == 56 and settingPageNavEnabled == true) then pages.display(4) end -- Pots 4,5,6 touched
    if(potStatus == 2096 and settingApplyEnabled == true) then sendVCVRackApply() end -- Pots 5,6,12 touched
    if(potStatus == 67 and settingRackEnabled == true) then sendVCVRackApplyRackMapping() end -- Posts 1,2,7 touched
    
    -- page: Module Select
    if (currentPageId == 12) then
      if(potStatus == 448 and settingPageNavEnabled == true) then pages.display(1) end -- Pots 7,8,9 touched, toggle back to 1st page

    else 
      if(potStatus == 448 and settingSelectModulesEnabled == true) then pages.display(12) end -- Pots 7,8,9 touched
      if(potStatus == 896 and settingPrevEnabled == true) then sendVCVRackPrev() end  -- Pots 8,9,10 touched
      if(potStatus == 1792 and settingNextEnabled == true) then sendVCVRackNext() end -- Pots 9,10,11 touched
      if(potStatus == 3584 and settingResetEnabled == true) then onResetControls() end -- Pots 10,11,12 touched
    end

    -- End of SingleTouch Actions -------------------------------------
   
    -- Place Actions which need multi pot DoubleTouch here -----------------
   
    -- End of DoubleTouch Actions -------------------------------------
  end
end

-- Check if Pot Combination is specified in the ValidCombo Array in the Configuration Part
function isValidCombo(pressedCombo)
  for i, combo in ipairs(validCombos) do
    if (combo == pressedCombo)
    then
      return true
    end
  end
  return false
end

function isOnePotTouched(pressedCombo) 
  -- check if the bitmapped pressedCombo is an exact power of 2
  return (math.ceil(math.log(pressedCombo, 2)) == math.floor(math.log(pressedCombo, 2)))
end

function log(string)
  if(debug==1)
  then
    print(string)
  end
end

---------------------------------------------- 
-- Settings Functions
----------------------------------------------

function initSettingsPage() 

  local settingsPageTitle = groups.get(SETTINGS_PAGE_TITLE_GROUP_ID)
  settingsPageTitle:setLabel("SETTINGS  v" .. E1_PRESET_VERSION .. " -> O1 v" .. orestesOneVersion)

  if (settingDoubleTapEnabled) then
    parameterMap.set(1, PT_NONE,SETTINGS_DOUBLE_TAP_CONTROLLER_ID, 127 )
  else
    parameterMap.set(1, PT_NONE,SETTINGS_DOUBLE_TAP_CONTROLLER_ID, 0 )
  end  

  if (settingPageNavEnabled) then
    parameterMap.set(1, PT_NONE,SETTINGS_PAGE_NAV_CONTROLLER_ID, 127 )
  else
    parameterMap.set(1, PT_NONE,SETTINGS_PAGE_NAV_CONTROLLER_ID, 0 )
  end  

  if (settingRackEnabled) then
    parameterMap.set(1, PT_NONE,SETTINGS_RACK_CONTROLLER_ID, 127 )
  else
    parameterMap.set(1, PT_NONE,SETTINGS_RACK_CONTROLLER_ID, 0 )
  end  

  if (settingApplyEnabled) then
    parameterMap.set(1, PT_NONE,SETTINGS_APPLY_CONTROLLER_ID, 127 )
  else
    parameterMap.set(1, PT_NONE,SETTINGS_APPLY_CONTROLLER_ID, 0 )
  end  

  if (settingSelectModulesEnabled) then
    parameterMap.set(1, PT_NONE,SETTINGS_SELECT_MODULES_CONTROLLER_ID, 127 )
  else
    parameterMap.set(1, PT_NONE,SETTINGS_SELECT_MODULES_CONTROLLER_ID, 0 )
  end  

  if (settingPrevEnabled) then
    parameterMap.set(1, PT_NONE,SETTINGS_PREV_CONTROLLER_ID, 127 )
  else
    parameterMap.set(1, PT_NONE,SETTINGS_PREV_CONTROLLER_ID, 0 )
  end  

  if (settingNextEnabled) then
    parameterMap.set(1, PT_NONE,SETTINGS_NEXT_CONTROLLER_ID, 127 )
  else
    parameterMap.set(1, PT_NONE,SETTINGS_NEXT_CONTROLLER_ID, 0 )
  end  

  if (settingResetEnabled) then
    parameterMap.set(1, PT_NONE,SETTINGS_RESET_CONTROLLER_ID, 127 )
  else
    parameterMap.set(1, PT_NONE,SETTINGS_RESET_CONTROLLER_ID, 0 )
  end  

  if (settingReloadMMLEnabled) then
    parameterMap.set(1, PT_NONE,SETTINGS_RELOAD_MML_CONTROLLER_ID, 127 )
  else
    parameterMap.set(1, PT_NONE,SETTINGS_RELOAD_MML_CONTROLLER_ID, 0 )
  end  

end

function toggleDoubleTap(valueObject, value)
    if not ready then return end
    if (value == 0) then 
      settingDoubleTapEnabled = false
    else
      settingDoubleTapEnabled = true
    end
end
function togglePageNav(valueObject, value)
    if not ready then return end
    if (value == 0) then 
      settingPageNavEnabled = false
    else
      settingPageNavEnabled = true
    end
end
function toggleRack(valueObject, value)
    if not ready then return end
    if (value == 0) then 
      settingRackEnabled = false
    else
      settingRackEnabled = true
    end
end
function toggleApply(valueObject, value)
    if not ready then return end
    if (value == 0) then 
      settingApplyEnabled = false
    else
      settingApplyEnabled = true
    end
end
function toggleSelMod(valueObject, value)
    if not ready then return end
    if (value == 0) then 
      settingSelectModulesEnabled = false
    else
      settingSelectModulesEnabled = true
    end
end
function togglePrev(valueObject, value)
    if not ready then return end
    if (value == 0) then 
      settingPrevEnabled = false
    else
      settingPrevEnabled = true
    end
end
function toggleNext(valueObject, value)
    if not ready then return end
    if (value == 0) then 
      settingNextEnabled = false
    else
      settingNextEnabled = true
    end
end
function toggleReset(valueObject, value)
    if not ready then return end
    if (value == 0) then 
      settingResetEnabled = false
    else
      settingResetEnabled = true
    end
end
function toggleReloadMML(valueObject, value)
    if not ready then return end
    if (value == 0) then 
      settingReloadMMLEnabled = false
    else
      settingReloadMMLEnabled = true
    end
end

-- Locally persist settings
function loadSettingsOnE1()

  log("Loading saved settings")
  local saved = {}
  recall(saved)

  printTable(saved, 2)
  if (saved ~= nil and saved["settingDoubleTapEnabled"] ~= nil) then
    settingDoubleTapEnabled = saved["settingDoubleTapEnabled"]
  end
  if (saved ~= nil and saved["settingPageNavEnabled"] ~= nil) then
    settingPageNavEnabled = saved["settingPageNavEnabled"]
  end
  if (saved ~= nil and saved["settingRackEnabled"] ~= nil) then
    settingRackEnabled = saved["settingRackEnabled"]
  end
  if (saved ~= nil and saved["settingApplyEnabled"] ~= nil) then
    settingApplyEnabled = saved["settingApplyEnabled"]
  end
  if (saved ~= nil and saved["settingSelectModulesEnabled"] ~= nil) then
    settingSelectModulesEnabled = saved["settingSelectModulesEnabled"]
  end
  if (saved ~= nil and saved["settingPrevEnabled"] ~= nil) then
    settingPrevEnabled = saved["settingPrevEnabled"]
  end
  if (saved ~= nil and saved["settingNextEnabled"] ~= nil) then
    settingNextEnabled = saved["settingNextEnabled"]
  end
  if (saved ~= nil and saved["settingResetEnabled"] ~= nil) then
    settingResetEnabled = saved["settingResetEnabled"]
  end
  if (saved ~= nil and saved["settingReloadMMLEnabled"] ~= nil) then
    settingReloadMMLEnabled = saved["settingReloadMMLEnabled"]
  end

end

-- Settings page "SAVE TO E1" pad
function saveSettings(valueObject, value)
  if not ready or value == 0 then return end
  saveSettingsToE1()
end

-- Locally save settings
function saveSettingsToE1()

  log ("Saving settings")
  local saved = {}
  saved["settingDoubleTapEnabled"] = settingDoubleTapEnabled
  saved["settingPageNavEnabled"] = settingPageNavEnabled
  saved["settingRackEnabled"] = settingRackEnabled
  saved["settingApplyEnabled"] = settingApplyEnabled
  saved["settingSelectModulesEnabled"] = settingSelectModulesEnabled
  saved["settingPrevEnabled"] = settingPrevEnabled
  saved["settingNextEnabled"] = settingNextEnabled
  saved["settingResetEnabled"] = settingResetEnabled
  saved["settingReloadMMLEnabled"] = settingReloadMMLEnabled

  printTable(saved, 2)
  persist(saved)

end

function printTable(t, indent)
    indent = indent or 0
    local indentStr = string.rep("  ", indent)

    if type(t) ~= "table" then
        if type(t) == "boolean" then
            print(indentStr .. (t and "true" or "false"))
        else
            print(indentStr .. tostring(t))
        end
        return
    end

    print(indentStr .. "{")
    for key, value in pairs(t) do
        local formattedKey = tostring(key)
        if type(value) == "table" then
            print(indentStr .. "  " .. formattedKey .. " = ")
            printTable(value, indent + 1)
        else
            if type(value) == "boolean" then
                print(indentStr .. "  " .. formattedKey .. " = " .. (value and "true" or "false"))
            else
                print(indentStr .. "  " .. formattedKey .. " = " .. tostring(value))
            end
        end
    end
    print(indentStr .. "}")
end