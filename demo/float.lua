-- Turns slowly, and floats up and down.

function start(me)
  me.middle = me.position.y
  me.time = 0
end

function update(me, seconds)
  me.time = me.time + seconds
  me.turn.y = me.turn.y + 40 * seconds
  me.position.y = me.middle + math.sin(me.time * 1.5) * 0.2
end
