-- Runs once, when the game starts.
function ready(self)
end

-- Runs every frame. dt is the time since the last one, in seconds.
function update(self, dt)
  self.turn = self.turn + 90 * dt
end
