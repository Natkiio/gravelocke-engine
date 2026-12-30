# Gravelocke 0.01

**The goal: an editor good enough to make a small game from start to finish, and export it for someone else to play.**

The editor comes first. What the real game is about gets decided later. Until then the graveyard is our test level: each
step adds its feature there, so we always know that it works in a game and not just on its own.

0.01 is finished when someone can open the exported graveyard, start from its menu, find a key, open a locked door, save
anywhere, quit, load that save and find everything as they left it.

For the short version, see [OVERVIEW.md](OVERVIEW.md). The reasons are in [RESEARCH.md](RESEARCH.md).

## What we already have

A node tree and editor with undo, still models from Blender, textures, colours, fog, lights and particles, the PS1 look,
Lua scripts that reload while you play, and walking that can't go through solid models.

## What 0.01 adds

| Feature | What you get | What waits until later |
| --- | --- | --- |
| **Export** | One button makes a Mac app with your game in it. No Blood, Blender or Homebrew needed to play it. | Windows |
| **Sound** | A Sound node, near or everywhere, that can loop. Separate volumes for effects, music and background. | Echo, a sound editor |
| **Triggers** | An Area node: an invisible box that tells a script when something goes in or out | Other shapes |
| **Collision** | An invisible Wall node, doors that block you, and a way to ask "what am I looking at?" | Falling and tumbling objects |
| **Menus** | Picture and Button nodes that work with mouse, keyboard and controller. Title, pause, settings and ending screens. | A layout system |
| **Saving** | Save anywhere and load it back, as in Skyrim or Fallout: New Vegas. Quick save, several saves, and autosaves. | Saves shared between computers |
| **Controls** | Named actions such as `interact`, for keyboard and controller | A screen for changing the keys |
| **Movement over time** | `slide_to` and `turn_to` for doors, lifts and drawers | Animated characters, a timeline |

### How it will look in Lua

These are drafts. We can change them until each step is built.

```lua
-- A locked door
function interact(self, player)
  if not save.has_key then
    message("It's locked.")
    return
  end
  self.is_open = true
  self:find("Creak"):play()
  self:turn_to(100, 1.5)             -- degrees, seconds
end
```

```lua
-- An Area where something happens
function entered(self, who)
  if who.name == "Player" then find("Bell"):play() end
end
```

Nothing here is about saving, because a door shouldn't have to know about it. The engine remembers how far the door has
turned and that `is_open` is true.

### How saving works

You can save at any moment. A save has:
- which scene you're in, and the `save` table, which is for facts about the whole game, such as `save.has_key`
- every node that has changed: where it is, which way it faces, whether it's hidden, and anything else you set on it
- nodes that were removed or copied while playing
- the same for scenes you've left, so a door you opened is still open when you go back
- a small picture, the date and how long you've played, for the load screen

| Kind | When |
| --- | --- |
| Quick save | F5. F9 loads it. |
| Saves you name or number | From the pause menu, as many as you like |
| Autosave | When you go to another scene. The last three are kept. |

What a save can't hold is Lua code that's half way through. So something that is still moving, like a door swinging, is
saved at the end of its movement, and `after(5, ...)` timers are lost. Scripts that need a timer to last can count down a number on
the node instead. If a script needs to do something special after loading, it can have a `loaded` function.

For this to work, every node needs a number that never changes, kept in the scene file. If you change a level later, old
saves still load: nodes that are new or gone are skipped.

## The build order

Each step ends with something you can try in the graveyard. A step isn't done until its test passes and you've played it.

### 1. Prove we can export
The riskiest part, so it goes first. Today the program uses copies of SDL and LuaJIT that Homebrew installed, and those
need macOS 27.
- Build our own SDL and LuaJIT for older versions of macOS, and put them inside the app.
- Start straight in the game, without the editor, when the app has a game inside it.
- Find out whether LuaJIT runs in a signed app, or needs its slower mode.

**Done when:** the graveyard, as an app, opens on a Mac that has none of our tools. We can probably test this in a virtual
Mac (a second, clean macOS running in a window) with an older macOS. If that doesn't work out, we need to borrow a Mac.

### 2. Steady time and controls
- Run the game 60 times a second, whatever the screen does, so jumps and doors behave the same on every Mac.
- Named actions, controllers, pausing, and pausing when you switch to another app.
- Give every node a number that never changes. Saving needs this, and it's easier to add now than later.
- Refuse scene files from a newer version instead of half reading them.
- **In the editor:** a list of the game's actions and their keys.

**Done when:** you can walk the graveyard with a controller, and tests show the same walk at 30, 60 and 120 pictures a second.

### 3. Collision, triggers and interacting
- The Area and Wall nodes. `entered`, `left` and `interact`. A prompt when you look at something you can use.
- `slide_to` and `turn_to`. Doors that block you, and don't trap you.
- Test stairs, corners, slopes and tight gaps.
- **In the editor:** see and drag the edges of Area and Wall boxes, and a switch to show everything that's solid.

**Done when:** a crypt door opens when you use it, and an Area makes something happen.

### 4. Sound
- The Sound node, `play` and `stop`, louder when near, left and right, looping, and the three volumes.
- WAV and OGG files.
- **In the editor:** a Sounds tab where you click to listen, and a circle showing how far a sound reaches.

**Done when:** the graveyard has wind, footsteps, crackling torches and a church bell.

### 5. Menus
- The Picture and Button nodes, and choosing buttons without a mouse.
- Title, pause, settings (volumes, mouse speed, full screen) and ending. They're ordinary scenes, so you can restyle them.
- **In the editor:** a flat screen view, where you drag buttons, pictures and words into place.

**Done when:** you can go from title to game to pause and back, using only a controller.

### 6. Saving
- Saving and loading as described above, with quick save, several saves and autosaves.
- Save and Load screens in the pause menu, with pictures.
- A save that was cut off halfway never destroys the one before it.
- Saves go in the player's Library folder, not inside the app.
- **In the editor:** play from a save, so you don't have to walk to the same spot every time.

**Done when:** you can save half way through the graveyard, change lots of things, load, and everything is back as it was.
A test does the same with random changes.

### 7. Make the editor pleasant
By now we'll have used it for six steps and will know what annoys us.
- A start screen with your recent games and a button for a new one.
- The things on our list of annoyances, worst first.
- A short guide to making your first room, tested by following it.

**Done when:** you can start a new game and make a room with a door, a key, a sound and a menu, using only the guide.

### 8. Export button and release
- The button, an icon, a name, and a check for missing files before it exports.
- The licences for SDL, LuaJIT and the font.

**Done when:** the exported graveyard passes the test at the top of this page, on a Mac without our tools.

## Small fixes to the look

To fit in along the way. The research found these, and they were confirmed in the code.
- Smoke isn't drawn from back to front, so it can look wrong where it overlaps.
- Light is slightly wrong on models that are stretched more one way than another.
- The PS1 texture wobble is missing on smoke, fire and sprites.
- The lightest white is a little grey (248 instead of 255).

Being exact about PS1 memory limits, palettes and sorting glitches isn't worth it. You wouldn't see the difference.

## Not in 0.01

Animated characters, enemies that find their own way, falling objects, combat, Windows, scenes inside other scenes,
branching conversations, multiplayer, and our own model or code editor. The first two are the best candidates for 0.02, along with
the first real game.

## Risks

| Risk | What we do |
| --- | --- |
| Blood is new, and updates can break our code | Stay on 0.0.28 until 0.01 is out. Keep a copy of it. |
| Apple warns people about apps it hasn't checked | Free: the player allows it in System Settings. Paid: an Apple developer account, 99 US dollars a year. Decide at step 8. |
| We keep adding features and never finish | Anything not on this page goes on a list for 0.02 |
| Nice code, bad editor | You try every step before the next one starts |
| Saving anywhere breaks in odd ways | It gets the most tests of anything. Steps 2 to 5 are built with it in mind. |
| Someone else's project could contain a harmful script | Only open projects you trust. Scripts have limits, but we haven't proved they're safe. |
| The graphics code only works on a Mac | Accept it for 0.01. SDL has a tool that can help with Windows later. |

## Decisions

Made:
- The editor comes first, and the real game is decided later.
- Save anywhere, not only at save points.
- An M1 MacBook Pro with 16 GB of memory is the Mac everything has to run well on.

Still open:
- **How old a macOS to support.** Decided in step 1, when we know what works.
- **Apple's yearly fee.** Not needed until step 8.
