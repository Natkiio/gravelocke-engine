-- What scripts can use. Each script also gets everything in Lua's own math, string and table.
--
--   start(me)            you write this: it runs once, when the game starts
--   update(me, seconds)  you write this: it runs every time round the game loop
--   enter(me, body)      for an Area: runs when a Body walks in
--   leave(me, body)      for an Area: runs when it walks out again
--   find("Lantern")      another node, by its name
--   held("W")            true while a key is down
--   pressed("E")         true once, when a key goes down
--   mouse()              how far the mouse moved: across, then down
--   print("Hello")       shows a message at the bottom of the editor
--
-- Every node has: name, position, turn and size (each with x, y and z), and visible (true or false).
-- A Model also has: color (with r, g and b) and solid (true or false).
-- A Light also has: color, brightness and reach.
-- A Body also has: velocity (x, y and z, in metres a second), on_ground (true or false), height and width.
-- To move a Body, change its velocity. The engine moves it, stops it at walls, and makes it fall.

math.randomseed(...)

local setfenv, error, type, tostring, select, setmetatable, concat = setfenv, error, type, tostring, select, setmetatable, table.concat
local nodes, scripts, has_started, said = {}, {}, false, nil

-- The order that the numbers come in. It must match Scene.numbers in play.blood.
local groups = { { "position", "x", "y", "z" }, { "turn", "x", "y", "z" }, { "size", "x", "y", "z" }, { "color", "r", "g", "b" }, { "velocity", "x", "y", "z" } }
local singles = { "brightness", "reach", "height", "width" }
local flags = { "solid", "visible" }

function find(name)
  for i = 1, #nodes do
    if nodes[i].name == name then return nodes[i] end
  end
  error('there\'s no node called "' .. tostring(name) .. '"', 2)
end

function print(...)
  local words = {}
  for i = 1, select("#", ...) do words[i] = tostring((select(i, ...))) end
  said = concat(words, " ")
end

local engine = {}

function engine.node(name)
  nodes[#nodes + 1] = { name = name }
end

function engine.set(numbers)
  local i = 0
  local function take()
    i = i + 1
    return numbers[i]
  end
  for _, node in ipairs(nodes) do
    for _, g in ipairs(groups) do node[g[1]] = { [g[2]] = take(), [g[3]] = take(), [g[4]] = take() } end
    for _, name in ipairs(singles) do node[name] = take() end
    for _, name in ipairs(flags) do node[name] = take() ~= 0 end
    node.on_ground = false
  end
end

function engine.load(i, script)
  -- Every script gets its own space, so two scripts can use the same names without mixing them up.
  local own = setmetatable({}, { __index = _G })
  setfenv(script, own)
  script()
  scripts[#scripts + 1] = { me = nodes[i], own = own }
end

function engine.body(i, x, y, z, vx, vy, vz, on_ground)
  local p, v = nodes[i].position, nodes[i].velocity
  p.x, p.y, p.z = x, y, z
  v.x, v.y, v.z = vx, vy, vz
  nodes[i].on_ground = on_ground
end

function engine.touch(area, body, is_in)
  for i = 1, #scripts do
    local s = scripts[i]
    local run = s.me == nodes[area] and s.own[is_in and "enter" or "leave"]
    if run then run(s.me, nodes[body]) end
  end
end

local numbers = {}

local function check(node, what, x)
  if type(x) ~= "number" or x ~= x or x > 1e9 or x < -1e9 then error(node.name .. "'s " .. what .. " should be a number, but it's " .. tostring(x), 0) end
  return x
end

function engine.run(seconds)
  if not has_started then
    has_started = true
    for i = 1, #scripts do
      local s = scripts[i]
      if s.own.start then s.own.start(s.me) end
    end
  end
  for i = 1, #scripts do
    local s = scripts[i]
    if s.own.update then s.own.update(s.me, seconds) end
  end
  local n = 0
  for i = 1, #nodes do
    local node = nodes[i]
    for j = 1, #groups do
      local g = groups[j]
      local group = node[g[1]]
      if type(group) ~= "table" then error(node.name .. "'s " .. g[1] .. " has three parts, so change them one by one, like me." .. g[1] .. "." .. g[2], 0) end
      for k = 2, 4 do
        n = n + 1
        numbers[n] = check(node, g[1] .. "." .. g[k], group[g[k]])
      end
    end
    for j = 1, #singles do
      n = n + 1
      numbers[n] = check(node, singles[j], node[singles[j]])
    end
    for j = 1, #flags do
      n = n + 1
      numbers[n] = node[flags[j]] and 1 or 0
    end
  end
  local words = said
  said = nil
  return numbers, words
end

-- Scripts don't need these, and some of them could read files or break the engine.
for _, name in ipairs({ "dofile", "loadfile", "load", "loadstring", "setfenv", "getfenv", "newproxy", "collectgarbage", "gcinfo" }) do _G[name] = nil end

return engine
