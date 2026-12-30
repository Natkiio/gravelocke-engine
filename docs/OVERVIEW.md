# Gravelocke at a glance

**A simpler Godot for making PS1 and PS2 style 3D games.** You build with nodes in an editor, bring in models from
Blender, write the rules in Lua, press Play, and export a game that other people can play.

| The editor | The same scene, playing |
| --- | --- |
| ![The editor](pictures/editor.png) | ![The game](pictures/game.png) |

## How the pieces fit

```mermaid
flowchart LR
    B[Blender models] --> P[Your project folder]
    T[Textures and sounds] --> P
    L[Lua scripts] --> P
    P --> E[Editor]
    E -->|saves scenes| P
    E -->|Play| G[Game]
    P -->|Export| A[Mac app for players]
    G --> S[(Saved games)]
    A --> S
```

The editor and the game share the same engine, so what you see when you press Play is what players get.

| Written in | What it does |
| --- | --- |
| **Blood** | The engine and the editor |
| **Lua** | Your games |
| **C** | A thin layer for the window, the graphics card and Lua |

## Where we are

| | Works now | Coming in 0.01 |
| --- | --- | --- |
| **Building** | Node tree, inspector, move, turn, resize, undo | Box edges you can drag, a screen view for menus, a start screen |
| **Files** | Still models from Blender, textures, scenes | Sounds |
| **Look** | PS1 look, fog, lights, fire, snow, smoke | A few small fixes |
| **Scripts** | Lua that reloads while you play | Triggers, "use this", doors that move |
| **Collision** | Walking that solid models stop | Invisible walls, moving things that block you |
| **Sound** | | Near and far sounds, music, volumes |
| **Menus** | Words on the screen | Buttons, pictures, title, pause, settings |
| **Saving** | | Save anywhere, quick save, autosave |
| **Controls** | Keyboard and mouse | Controllers, named actions |
| **Sharing** | Export as a Mac app, with a script | A button for it, an icon |

## The road to 0.01

- [x] 1. Prove we can export
- [ ] 2. Steady time and controls
- [ ] 3. Collision, triggers and interacting
- [ ] 4. Sound
- [ ] 5. Menus
- [ ] 6. Saving anywhere
- [ ] 7. Make the editor pleasant
- [ ] 8. Export button and release

**After that:** animated characters, enemies that find their way, and the first real game.

The details, and how we'll know each step is done, are in [PLAN.md](PLAN.md).
