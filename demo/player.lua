-- Walk with W A S D, run with Shift, jump with Space, and look around with the mouse.
-- This goes on a Body that has a Camera inside it.

function start(me)
  me.speed = 2.5
  me.jump = 4.5
  me.camera = find("Camera")
  me.eyes = me.camera.position.y
  me.walked = 0
end

function update(me, seconds)
  -- The whole Body turns left and right, but only the Camera looks up and down.
  local across, down = mouse()
  me.turn.y = me.turn.y - across * 0.15
  me.camera.turn.x = math.max(-85, math.min(85, me.camera.turn.x - down * 0.15))

  -- Which way do the keys point?
  local ahead, side = 0, 0
  if held("W") then ahead = ahead + 1 end
  if held("S") then ahead = ahead - 1 end
  if held("D") then side = side + 1 end
  if held("A") then side = side - 1 end

  -- Two keys at once shouldn't be faster than one.
  local long = math.sqrt(ahead * ahead + side * side)
  local speed = 0
  if long > 0 then speed = me.speed / long end
  if held("Left Shift") then speed = speed * 2 end

  -- Set how fast the Body goes. The engine moves it, and stops it at walls.
  local angle = math.rad(me.turn.y)
  me.velocity.x = (side * math.cos(angle) - ahead * math.sin(angle)) * speed
  me.velocity.z = -(side * math.sin(angle) + ahead * math.cos(angle)) * speed

  if pressed("Space") and me.on_ground then me.velocity.y = me.jump end

  -- The head goes up and down a little with every step.
  if me.on_ground then
    me.walked = me.walked + speed * long * seconds
    me.camera.position.y = me.eyes + math.sin(me.walked * 5) * 0.04
  end
end
