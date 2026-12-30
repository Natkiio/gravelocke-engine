# Gravelocke at a glance

**A simpler Godot for making PS1 and PS2 style 3D games.** You build with nodes in an editor, bring in models from
Blender, write the rules in Lua, press Play, and export a game that other people can play.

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

We're rebuilding from nothing, and these work:

- A 3D view with the PS1 look, and a camera that flies
- Nodes inside nodes, lights, and scenes saved as plain text
- Lua scripts, and a Play button
- An editor laid out like Godot, with a file manager and a code editor
- Bodies that walk, jump and are stopped by solid things, and Areas that notice them
- Handles for moving, turning and resizing things in the 3D view
- Your own textures, from PNG files
- Models from Blender: save a `.blend` file in the project, and it changes in the editor each time you save it


## The road to 0.01

- [ ] 1. Prove we can export
- [ ] 2. Steady time and controls
- [ ] 3. Collision, triggers and interacting
- [ ] 4. Sound
- [ ] 5. Menus
- [ ] 6. Saving anywhere
- [ ] 7. Make the editor pleasant
- [ ] 8. Export button and release

**After that:** animated characters, enemies that find their way, and the first real game.

The details, and how we'll know each step is done, are in [PLAN.md](PLAN.md).
