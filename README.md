# Gravelocke

A small engine and editor for PS1 and PS2 style 3D games. Everything in a game is a node.
The engine is written in Blood, and games are written in Lua.

    ./gravelocke                 opens the graveyard demo
    ./gravelocke ~/my-game       opens a game, or starts a new one in that folder

It needs an Apple silicon Mac with [Blood](https://github.com/anomalyco/blood) 0.0.28 and Apple's command line tools
(`xcode-select --install`). Blender is only needed for bringing in its files.

    tools/build_libs.sh                                                  once, takes about a minute
    ~/.blood/bin/blood build gravelocke.main -o gravelocke               build it
    tools/export.sh demos/graveyard "Graveyard"                          make a Mac app of a game

Exported games go in the `export` folder. They work on macOS 14.4 and newer, and players need nothing else.
To test it: `~/.blood/bin/blood test`.

![The editor](docs/pictures/editor.png)

Where it's going: [the overview](docs/OVERVIEW.md), [the plan for 0.01](docs/PLAN.md) and [the research behind it](docs/RESEARCH.md).

## A project

| Folder | What goes in it |
| --- | --- |
| `scenes` | Scenes. `main.scene` opens first. |
| `models` | `.obj` models |
| `textures` | `.png` pictures. 64 by 64 looks right for a PS1. |
| `scripts` | `.lua` scripts |

Put a `.blend`, `.glb`, `.gltf` or `.fbx` file anywhere in the project and Gravelocke brings it in with
Blender. Save it again in Blender, and it changes in Gravelocke too. This is only for still models so far.
A brought-in file replaces the model in `models` that has the same name.

## Nodes

| Node | What it does |
| --- | --- |
| Node | Holds other nodes, so they move together |
| Model | A 3D thing. Turn on `solid` to bump into it. |
| Light | A lamp, or a sun if you turn on `sun` |
| Camera | What the player sees through. The first visible one is used. |
| World | Fog, light and sky. Turn on `ps2` for a sharper, steadier picture. |
| Particles | Fire, smoke, snow, dust |
| Sprite | A flat picture that always faces you |
| Label | Words on the screen |

## Scripts

    speed = 90

    function ready(self)            -- once, at the start
      self.door = find("Door")
    end

    function update(self, dt)       -- every frame; dt is in seconds
      self.turn = self.turn + speed * dt
      if pressed("e") and self:distance(self.door) < 2 then
        self.door:remove()
      end
    end

Save a script while the game is running and it changes straight away. Mistakes show in red, with the line.

On every node: `name x y z pitch turn roll width height depth size visible color script`, and anything
in the inspector by its name, with `_` for spaces: `energy`, `fog_end`, `two_sided`. Also `model` and
`texture` on models, `text` on labels, and `light_color` on the World.

| Node | |
| --- | --- |
| `self:move(x, y, z, radius, height)` | Moves without going through solid things. True if it's standing on something. |
| `self:find(name)`, `self:children()`, `self:parent()` | Other nodes |
| `self:copy()`, `self:remove()` | |
| `self:distance(other)`, `self:look_at(other)` | |
| `self:ahead()` | Which way is forward, then which way is right: `x, z, x, z` |

| Anywhere | |
| --- | --- |
| `find(name)` | A node, or nil |
| `key("w")`, `pressed("space")`, `key("mouse")` | Held down, or pressed just now |
| `mouse.x`, `mouse.y` | How far the mouse moved |
| `after(2, function() ... end)` | Later, in seconds |
| `open_scene("crypt")`, `quit()`, `print(...)`, `time` | |
| `clamp(x, low, high)`, `lerp(a, b, t)` | |

## Where things are

`node` scenes · `editor`, `panels`, `ui` the editor · `render` what gets drawn · `physics` collisions ·
`script` and `data/gravelocke.lua` Lua · `assets`, `model` files · `native` the window, graphics card and Lua, in C
