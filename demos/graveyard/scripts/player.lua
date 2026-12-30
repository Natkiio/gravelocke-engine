-- Look with the mouse and walk with W A S D. Hold Shift to run.
speed = 1.9
run_speed = 3.8

function ready(self)
  self.eyes = self:find("Eyes")
  self.eye_height = self.eyes.y
  self.fall = 0
  self.steps = 0
end

function update(self, dt)
  self.turn = self.turn - mouse.x * 0.12
  self.eyes.pitch = clamp(self.eyes.pitch - mouse.y * 0.12, -80, 80)

  local forward, side = 0, 0
  if key("w") or key("up") then forward = forward + 1 end
  if key("s") or key("down") then forward = forward - 1 end
  if key("d") then side = side + 1 end
  if key("a") then side = side - 1 end
  if key("left") then self.turn = self.turn + 100 * dt end
  if key("right") then self.turn = self.turn - 100 * dt end

  -- Walking diagonally is no faster than walking straight.
  local size = math.max(1, math.sqrt(forward * forward + side * side))
  local pace = (key("shift") and run_speed or speed) / size * dt
  local ahead_x, ahead_z, right_x, right_z = self:ahead()
  local x = (ahead_x * forward + right_x * side) * pace
  local z = (ahead_z * forward + right_z * side) * pace

  self.fall = self.fall - 12 * dt
  if self:move(x, self.fall * dt, z, 0.3, 1.5) then self.fall = 0 end

  -- The head dips a little with every step.
  if forward ~= 0 or side ~= 0 then self.steps = self.steps + pace * size * 4.2 end
  self.eyes.y = self.eye_height - math.abs(math.cos(self.steps)) * 0.035
end
