-- The PulseAudio compatibility server creates a PipeWire capture stream.
-- Keep the normal WirePlumber link pending until the user makes a decision.
local name = "astrea-microphone"
local state = State (name)
local policy = state:load ()
local metadata = ImplMetadata (name)
local approved = {}
local pending = {}
local streams = {}
local request
local timer

local function publish_policy ()
  metadata:set (0, "policy", "Spa:String", policy.discord or "ask")
end

local function save_policy (decision)
  policy.discord = decision
  state:save (policy)
  publish_policy ()
end

local function finish (decision)
  local group = pending
  pending = {}
  if timer then
    timer:destroy ()
    timer = nil
  end
  local id = request
  request = nil
  metadata:set (0, "request", nil, nil)
  metadata:set (0, "decision." .. id, nil, nil)
  if decision == "always" or decision == "deny" or decision == "off" then
    save_policy (decision)
  end
  for serial, capture in pairs (group) do
    if decision == "once" or decision == "always" or decision == "off" then
      approved[serial] = true
      capture.source:call ("push-event", "rescan-for-linking", nil, nil)
    else
      streams[serial] = nil
      capture.node:request_destroy ()
    end
  end
end

metadata:connect ("changed", function (_, subject, key, _, value)
  if subject ~= 0 then return end
  if key == "set-policy"
      and (value == "ask" or value == "always" or value == "deny" or value == "off") then
    if request and value ~= "ask" then finish (value)
    else save_policy (value) end
    if value == "deny" then
      for _, node in pairs (streams) do node:request_destroy () end
    end
    metadata:set (0, "set-policy", nil, nil)
    return
  end
  if not request or key ~= "decision." .. request then return end
  if value == "once" or value == "always" or value == "deny" or value == "dismiss" then
    finish (value)
  end
end)
metadata:activate (Features.ALL, function (_, err)
  if err then
    Log.warning ("Could not publish Astrea microphone requests: " .. tostring (err))
  else
    publish_policy ()
  end
end)

SimpleEventHook {
  name = "astrea/authorize-microphone",
  before = { "linking/prepare-link", "linking/link-target" },
  interests = { EventInterest { Constraint { "event.type", "=", "select-target" } } },
  execute = function (event)
    local node = event:get_subject ():get_associated_proxy ("node")
    if not node then return end
    local props = node.properties
    local binary = props["application.process.binary"]
    if props["media.class"] ~= "Stream/Input/Audio"
        or (binary ~= "Discord" and binary ~= "discord") then return end
    local serial = props["object.serial"]
    if serial then streams[serial] = node end
    if policy.discord == "off" or policy.discord == "always"
        or (policy.discord ~= "deny" and approved[serial]) then return end

    event:stop_processing ()
    if policy.discord == "deny" or not serial then
      node:request_destroy ()
      return
    end

    pending[serial] = { node = node, source = event:get_source () }
    if request then return end
    request = serial
    metadata:set (0, "request", "Spa:String", request)
    timer = Core.timeout_add (20000, function ()
      timer = nil
      finish ("dismiss")
      return false
    end)
  end,
}:register ()

SimpleEventHook {
  name = "astrea/forget-microphone-stream",
  interests = { EventInterest { Constraint { "event.type", "=", "node-removed" } } },
  execute = function (event)
    local serial = event:get_subject ().properties["object.serial"]
    if not serial then return end
    streams[serial] = nil
    approved[serial] = nil
    pending[serial] = nil
    if request and next (pending) == nil then finish ("dismiss") end
  end,
}:register ()
