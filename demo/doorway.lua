-- This goes on an Area. The lantern turns green while someone is in the doorway.

function start(me)
  me.lantern = find("Lantern")
  me.red = me.lantern.color.r
  me.green = me.lantern.color.g
  me.blue = me.lantern.color.b
end

function enter(me, body)
  me.lantern.color.r = 90
  me.lantern.color.g = 255
  me.lantern.color.b = 170
  print(body.name .. " walked into the doorway")
end

function leave(me, body)
  me.lantern.color.r = me.red
  me.lantern.color.g = me.green
  me.lantern.color.b = me.blue
end
