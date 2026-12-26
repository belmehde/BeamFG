-- Fix14. Only settings/lifecycle events write controls.
-- The FG request and display preference have independent caches and files.
local M = {}
local channel = "/settings/optifg31/optifg31.json"
local marker = "/settings/optifg31/optifg31.meter"
local shutdown = "/settings/optifg31/optifg31.exit"
local last, lastMeter, exiting, fgActive
local pos, pivot, flags, point, failed

local function publish(available, selected)
  local mode = available and "fsr3" or "off"
  local value = available and selected and "true" or "false"
  local data = '{"BeamNGFrameGenerationEnabled":' .. value ..
    ',"BeamNGFrameGenerationMultiplier":2,"GraphicAntialiasType":"' .. mode .. '"}\n'
  if data == last then return end
  local ok, saved = pcall(writeFile, channel, data)
  if ok and saved then last = data else
    last = nil
    log("E","FrameGenNG","Failed to write the frame generation request")
  end
end

local function setMeter(show)
  if show == lastMeter then return end
  if show then
    local ok, saved = pcall(writeFile, marker, "1\n")
    if not ok or not saved then
      lastMeter = nil
      log("E","FrameGenNG","Unable to enable the frame counter")
      return
    end
  elseif FS:fileExists(marker) then
    FS:removeFile(marker)
    if FS:fileExists(marker) then
      lastMeter = nil
      log("E","FrameGenNG","Unable to hide the frame counter")
      return
    end
  end
  lastMeter = show
end

local function get(key)
  if not settings or not settings.getValue then return nil end
  local ok, value = pcall(settings.getValue, key)
  if ok then return value end
end
local function on(key)
  local value = get(key)
  return value == 2 or value == "2"
end

-- Keep the in-game ImGui submission that accompanied Fix11's three-bind
-- capture. A degenerate quad has indices but zero area, so it covers no
-- pixels. No inputs, background, settings, visible label or widget masks.
-- This pass follows FG only. The native counter has its own display toggle.
local function submit(im)
  local list = im.GetWindowDrawList()
  im.ImDrawList_AddRectFilled(list, point, point, 0xffffffff, 0, 0)
end

local function keepPass(im)
  if not pos then
    pos, pivot, point = im.ImVec2(12,12), im.ImVec2(0,0), im.ImVec2(24,24)
    flags = (im.WindowFlags_NoTitleBar or 1) + (im.WindowFlags_NoResize or 2)
      + (im.WindowFlags_NoMove or 4) + (im.WindowFlags_NoScrollbar or 8)
      + (im.WindowFlags_AlwaysAutoResize or 64) + (im.WindowFlags_NoSavedSettings or 256)
      + (im.WindowFlags_NoInputs or 197120) + (im.WindowFlags_NoFocusOnAppearing or 4096)
      + (im.WindowFlags_NoBackground or 128)
  end
  im.SetNextWindowPos(pos, im.Cond_Always or 1, pivot)
  local opened = im.Begin("##FrameGenNGOptiFPS", nil, flags)
  local ok = true
  if opened then ok = pcall(submit, im) end
  im.End()
  return ok
end

function M.onUpdate()
  if not fgActive or exiting or failed or not ui_imgui then return end
  local ok, drawn = pcall(keepPass, ui_imgui)
  if not ok or not drawn then failed = true end
end

local function sync()
  if exiting then return end
  local available = get("GraphicAntialiasType") == "fsr3"
  fgActive = available and on("FrameGenNGOptiFG")
  publish(available, fgActive)
  setMeter(on("FrameGenNGOptiFPS"))
end

function M.onExtensionLoaded()
  last, lastMeter, exiting = nil, nil, false
  pos, pivot, point, flags, failed = nil, nil, nil, nil, false
  if FS:fileExists(shutdown) then FS:removeFile(shutdown) end
  sync()
end
function M.onSettingsChanged() sync() end
function M.onExtensionUnloaded()
  exiting = true
  publish(false,false)
  setMeter(false)
end
function M.onPreExit()
  exiting = true
  publish(false,false)
  writeFile(shutdown, "1\n")
  setMeter(false)
end
return M
