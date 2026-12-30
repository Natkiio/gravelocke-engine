-- What scripts can use. Every `ask` is answered by Gravelocke, in script.blood.
local ask = coroutine.yield
local nodes, envs = {}, {}
local Node = {}

local function node(id)
  if not id or id == 0 then return nil end
  if not nodes[id] then nodes[id] = setmetatable({ id = id }, Node) end
  return nodes[id]
end

-- These live in the engine. Anything else you set on a node is kept in Lua.
local built_in = {}
for word in ([[name x y z pitch turn roll width height depth size visible color light_color text model
  texture script energy range view fog_start fog_end clouds ps2 flicker sun tiles clear two_sided upright amount area tall rise drift grain glow
  follow fade solid across down]]):gmatch("%S+") do built_in[word] = true end

local methods = {}

function methods:find(name) return node(ask("find", self.id, name)) end
function methods:parent() return node(ask("parent", self.id)) end
function methods:children()
  local out = {}
  for id in ask("children", self.id):gmatch("%d+") do out[#out + 1] = node(tonumber(id)) end
  return out
end
-- Moves without going through solid models. Gives true when it's standing on something.
function methods:move(x, y, z, radius, height)
  return ask("move", self.id, x or 0, y or 0, z or 0, radius or 0.3, height or 1.6) == 1
end
function methods:remove() ask("remove", self.id) end
function methods:copy() return node(ask("copy", self.id)) end
function methods:distance(other) return ask("distance", self.id, other.id) end
function methods:look_at(other) ask("look_at", self.id, other.id) end
-- The way it faces along the ground, then the way to its right.
function methods:ahead()
  local a = math.rad(self.turn)
  return -math.sin(a), -math.cos(a), math.cos(a), -math.sin(a)
end

function Node.__index(n, key)
  if methods[key] then return methods[key] end
  if built_in[key] then
    local kind, value = ask("get", n.id, key)
    if kind == 2 then return value ~= 0 end
    return value
  end
  local env = rawget(n, "_env")
  return env and rawget(env, key)
end
function Node.__newindex(n, key, value)
  if built_in[key] then ask("set", n.id, key, value) else rawset(n, key, value) end
end
function Node.__tostring(n) return "node " .. n.name end

function find(name) return node(ask("find", 0, name)) end
function key(name) return ask("key", name) == 1 end
function pressed(name) return ask("pressed", name) == 1 end
function print(...)
  local out = {}
  for i = 1, select("#", ...) do out[i] = tostring((select(i, ...))) end
  ask("print", table.concat(out, "  "))
end
function open_scene(name) ask("scene", name) end
function quit() ask("quit") end
function clamp(x, low, high) return math.max(low, math.min(high, x)) end
function lerp(a, b, t) return a + (b - a) * t end
mouse = { x = 0, y = 0 }
time = 0

local waiting = {}
-- Runs a function once, after some seconds.
function after(seconds, what) waiting[#waiting + 1] = { at = time + seconds, what = what } end

local function try(where, f, ...)
  local good, why = pcall(f, ...)
  if not good then ask("error", where, tostring(why)) end
  return good
end

local live = {}

-- Gives a node its script. Each node gets its own copy of the script's variables.
local function attach(id, name, code)
  local n = node(id)
  local env = setmetatable({}, { __index = _G })
  local f, why = loadstring(code, "@" .. name)
  if not f then ask("error", name, why) return end
  setfenv(f, env)
  rawset(n, "_env", env)
  if not try(name, f) then return end
  local me = { node = n, env = env, name = name }
  for i = #live, 1, -1 do if live[i].node == n then table.remove(live, i) me.is_ready = true end end
  live[#live + 1] = me
end

while true do
  local what, a, b, c = ask("next")
  if what == "attach" then
    attach(a, b, c)
  elseif what == "gone" then
    for i = #live, 1, -1 do if live[i].node.id == a then table.remove(live, i) end end
    nodes[a] = nil
  elseif what == "update" then
    time, mouse.x, mouse.y = time + a, b, c
    for _, me in ipairs({ unpack(live) }) do
      if not me.is_ready then
        me.is_ready = true
        if rawget(me.env, "ready") then try(me.name, me.env.ready, me.node) end
      end
    end
    for _, me in ipairs({ unpack(live) }) do
      if rawget(me.env, "update") and not me.is_broken then
        -- One mistake is enough: a broken script stops until it's saved again.
        me.is_broken = not try(me.name, me.env.update, me.node, a)
      end
    end
    for i = #waiting, 1, -1 do
      if time >= waiting[i].at then try("after", table.remove(waiting, i).what) end
    end
  end
end
