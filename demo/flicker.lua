-- Makes a light flicker like a flame.

function start(me)
  me.usual = me.brightness
  me.time = 0
end

function update(me, seconds)
  me.time = me.time + seconds
  -- Three waves at different speeds never quite repeat, so it looks alive.
  local flame = math.sin(me.time * 7) + math.sin(me.time * 13) + math.sin(me.time * 29)
  me.brightness = me.usual * (1 + flame * 0.15)
end
