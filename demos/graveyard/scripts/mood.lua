-- Thick fog and snow outside. Clear, dark air inside the church.
function ready(self)
  self.player = find("Player")
  self.snow = find("Snow")
  self.outside = { color = self.color, start = self.fog_start, finish = self.fog_end }
  local hint = find("Hint")
  after(7, function() hint.visible = false end)
end

function update(self, dt)
  local p = self.player
  local is_inside = math.abs(p.x) < 5 and p.z < -104.5 and p.z > -130
  -- Looking back out through the door, you still see the fog.
  local dark = is_inside and math.cos(math.rad(p.turn)) > 0.1
  self.snow.visible = not is_inside
  self.fog_start = lerp(self.fog_start, dark and 10 or self.outside.start, dt * 4)
  self.fog_end = lerp(self.fog_end, (dark and 45) or (is_inside and 34) or self.outside.finish, dt * 4)
  self.color = dark and 0x101018 or self.outside.color
end
