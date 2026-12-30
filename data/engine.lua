-- What scripts can use. Each script also gets everything in Lua's own math, string and table.
--
--   start(me)            you write this: it runs once, when the game starts
--   update(me, seconds)  you write this: it runs every time round the game loop
--   find("Lantern")      another node, by its name
--   held("W")            true while a key is down
--   pressed("E")         true once, when a key goes down
--   mouse()              how far the mouse moved: across, then down
--   print("Hello")       shows a message at the bottom of the editor
--
-- A node has: name, position, turn, size (each with x, y and z), color (with r, g and b), brightness and reach.

math.randomseed(...)

local setfenv, error, type, tostring, select, setmetatable, concat = setfenv, error, type, tostring, select, setmetatable, table.concat
local nodes, scripts, has_started, said = {}, {}, false, nil

-- The order that the numbers come in. It must match Scene.numbers in play.blood.
local groups = { { "position", "x", "y", "z" }, { "turn", "x", "y", "z" }, { "size", "x", "y", "z" }, { "color", "r", "g", "b" } }
local singles = { "brightness", "reach" }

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
  end
end

function engine.load(i, script)
  -- Every script gets its own space, so two scripts can use the same names without mixing them up.
  local own = setmetatable({}, { __index = _G })
  setfenv(script, own)
  script()
  scripts[#scripts + 1] = { me = nodes[i], own = own }
end

local numbers = {}

local function check(node, what, x)
  if type(x) ~= "number" or x ~= x or x > 1e9 or x < -1e9 then error(node.name .. "'s " .. what .. " should be a number, but it's " .. tostring(x), 0) end
  return x
end

function engine.run(seconds)
  said = nil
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
  end
  return numbers, said
end

-- Scripts don't need these, and some of them could read files or break the engine.
for _, name in ipairs({ "dofile", "loadfile", "load", "loadstring", "setfenv", "getfenv", "newproxy", "collectgarbage", "gcinfo" }) do _G[name] = nil end

return engine
