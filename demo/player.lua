-- Walk with W A S D, run with Shift, and look around with the mouse.

function start(me)
  me.speed = 2.5
  me.eyes = me.position.y
  me.walked = 0
end

function update(me, seconds)
  -- Look around. Stop just before straight up and down.
  local across, down = mouse()
  me.turn.y = me.turn.y - across * 0.15
  me.turn.x = math.max(-85, math.min(85, me.turn.x - down * 0.15))

  -- Which way do the keys point?
  local ahead, side = 0, 0
  if held("W") then ahead = ahead + 1 end
  if held("S") then ahead = ahead - 1 end
  if held("D") then side = side + 1 end
  if held("A") then side = side - 1 end

  -- Two keys at once shouldn't be faster than one.
  local long = math.sqrt(ahead * ahead + side * side)
  if long == 0 then return end

  local step = me.speed * seconds / long
  if held("Left Shift") then step = step * 2 end

  -- Walk the way we're facing.
  local angle = math.rad(me.turn.y)
  me.position.x = me.position.x + (side * math.cos(angle) - ahead * math.sin(angle)) * step
  me.position.z = me.position.z - (side * math.sin(angle) + ahead * math.cos(angle)) * step

  -- The head goes up and down a little with every step.
  me.walked = me.walked + step * long
  me.position.y = me.eyes + math.sin(me.walked * 5) * 0.04
end
