# Gravelocke: research and a small path to version 0.01

> Section 4 is about the first version of Gravelocke, which is kept under the tag `first-try`.

> **About this report.** Researched by Codex on 30 December 2026. Claude then checked it against the code and the sources:
> every claim about our code that was looked up held true, and 34 of its 39 links opened. Five would not open for
> an automated check (psx.wiki, psdevwiki.com and gameenginebook.com), so facts that rest only on those are unconfirmed.
>
> One thing it missed: Homebrew's SDL3 and LuaJIT on this Mac are built for macOS 27 or later, so copying them into an
> exported game is not enough. We have to build our own copies for older versions. See [PLAN.md](PLAN.md), step 1.

**Gravelocke should grow around one finished horror game.** Its existing node tree, editor, Lua scripting and renderer provide a useful foundation. The next priorities are sound, dependable interaction, persistent game state and exporting a standalone application.

I read the six requested files first, then checked the surrounding asset, collision, window, GPU, importer and test code. This report distinguishes code findings from recommendations. No files were changed; no subagents were used. This was a source review, without running the editor or build tests.

## 1. How an engine fits together

An engine supplies the repeated machinery behind a game. Its main parts typically include platform services, rendering, collision, animation, a game-world representation, resources and production tools. These are also the major subjects covered by Jason Gregory’s [*Game Engine Architecture*](https://www.gameenginebook.com/).

For Gravelocke, those parts fit together like this:

| Part | Responsibility | Existing foundation |
|---|---|---|
| Platform layer | Windows, input, timing, files and operating-system services | SDL3 and the native C layer |
| Game world | Objects, their properties and parent–child relationships | `Scene`, `Node`, eight node kinds |
| Gameplay | Rules such as movement, doors and puzzles | Lua callbacks and engine requests |
| Collision | Detecting contact and preventing movement through surfaces | Solid model triangles and `slide()` |
| Resources | Shared model, texture, sound and animation data | `Assets`, models and pictures |
| Rendering | Turning the world into an image | Blood prepares draws; SDL GPU executes Metal shaders |
| Tools and delivery | Editing, importing, debugging and packaging | Editor, inspector, undo, Blender conversion; packaging remains |

A **scene** describes an arrangement of objects. A **resource** is data those objects use: ten gravestones can share one model and texture while having different positions. Godot makes this distinction explicitly and caches loaded resources so repeated use shares data. Gravelocke already follows part of this design through `Assets`. [Godot resources](https://docs.godotengine.org/en/stable/tutorials/scripting/resources.html)

The **asset pipeline** is the route from authoring files to playable data. Gravelocke currently converts Blender-supported formats into OBJ models and PNG textures. Preserve that simple route, but separate source art from generated output, give assets unambiguous project-relative paths, and detect missing dependencies before export. Players should receive converted assets and never need Blender.

### The game loop

The **game loop** repeatedly collects input, advances the game and renders a picture. [*Game Programming Patterns*, original chapter source](https://github.com/munificent/game-programming-patterns/blob/master/book/game-loop.markdown)

Currently, `App.play()` calls `game.step()` once per displayed frame. `window.c` caps elapsed time at **0.05 seconds**. This limits individual jumps but discards elapsed time during long stalls.

Use a **fixed timestep**: advance movement and gameplay in equal intervals, initially **1/60 second**, while rendering independently. Accumulate elapsed time, run the necessary updates, and limit catch-up work. Otherwise, a slow update can demand more updates and create a “spiral of death.” Fixed steps improve consistency; they do not automatically guarantee identical results on every machine. [Glenn Fiedler, *Fix Your Timestep!*](https://gafferongames.com/post/fix_your_timestep/)

Consume a button press once, even when several updates run. Apply mouse movement once or distribute it deliberately. Pause and loss of window focus also need defined behaviour.

### Work order and failure patterns

For this project, build one complete playable slice, then extract reusable features from it. *Thumper* is a relevant two-person example: its postmortem credits experimentation, strong art direction and simplicity within a custom engine. [GDC postmortem](https://www.gdcvault.com/play/1024291/Seven-Years-in-Alpha-Thumper)

There is no verified statistical ranking of homemade-engine failures in the sources reviewed. The recurring risks worth planning around are:

- Building general-purpose machinery before proving the game.
- Improving graphics while content tools remain unreliable.
- Rewriting systems instead of stabilising them.
- Leaving packaging, saves and settings until the end.
- Accepting generated code because it compiles without testing the resulting play experience.

Overgeneralisation affects large teams too: the *Final Fantasy XIII* postmortem identifies trying to accommodate multiple projects in a new engine as a mistake. [Developer postmortem](https://media.gdcvault.com/GD_Mag_Archives/GDM_October_2010.pdf)

## 2. What to borrow from Godot

Godot’s useful idea is **composition**: combine small nodes into larger behaviours. A player, door or encounter can be a reusable scene. Gravelocke already has this tree structure; it does not need Godot’s entire class catalogue. [Nodes and scenes](https://docs.godotengine.org/en/stable/getting_started/step_by_step/nodes_and_scenes.html)

| Feature | Decision | Meaning and application |
|---|---|---|
| Basic 3D nodes | **Copy the roles** | Keep Node, Model, Camera, Light and World. These cover hierarchy, geometry, viewpoint, illumination and environment. |
| CharacterBody3D | **Simplify** | A body controlled by gameplay code rather than physical forces. Harden `self:move()` and provide one reusable first-person player scene. |
| StaticBody3D / CollisionShape3D | **Simplify** | Separate collision shape from appearance where needed. Existing solid models suffice initially; simple invisible boxes would improve authoring. |
| RigidBody3D | **Skip initially** | A body moved by simulated forces. Loose furniture and physically simulated doors add complexity without being necessary for the first game. |
| Scene instancing | **Copy, narrowly** | **Instancing** creates another live copy of a saved scene. Support reusable doors, pickups and player scenes. `copy()` duplicates an existing subtree but does not maintain a link to a reusable source scene. |
| Signals | **Simplify** | A **signal** announces an event to connected listeners. Add small Lua subscriptions for `entered`, `interacted` and `finished`, with automatic disconnection when nodes disappear. |
| Resources | **Simplify** | Keep shared asset data separate from live nodes. Begin with paths and small typed records; defer a universal custom-resource editor. |
| Input actions | **Copy** | Map names such as `interact` to keys or controller buttons. Gameplay should ask for an action rather than `"e"`. |
| Physics layers and masks | **Simplify** | A **layer** identifies what an object is; a **mask** selects what it detects. Begin with named categories such as world, player, interactable and trigger. |
| Area3D | **Simplify** | An **area** detects overlap without blocking movement. Box-shaped enter/exit triggers cover most encounters and scene exits. |
| AnimationPlayer | **Simplify** | An animation stores property values over time. Begin with position, rotation, visibility and completion events; Lua interpolation can cover 0.01 doors. |
| Audio players and buses | **Copy basic roles** | A player starts a sound; a **bus** groups sounds for volume and effects. Start with Master, Effects, Ambience and Music. |
| UI controls | **Simplify** | **UI**, the user interface, needs labels, images, buttons, selection focus and sliders. Existing Label nodes are useful but insufficient for menus. |
| Export templates | **Copy the separation** | Ship a player executable plus game data. Export should validate and package the project without requiring development tools. |

Godot’s collision distinctions support choosing a character controller over a full rigid-body simulation. Its areas supply entry/exit detection independently of blocking bodies. [Physics introduction](https://docs.godotengine.org/en/stable/tutorials/physics/physics_introduction.html), [Area3D](https://docs.godotengine.org/en/stable/classes/class_area3d.html)

Signals reduce dependencies between objects; reusable scenes should avoid assumptions about their surrounding scene. Prefer local references and explicit configuration over global name searches. [Signals](https://docs.godotengine.org/en/stable/getting_started/step_by_step/signals.html), [Scene organisation](https://docs.godotengine.org/en/stable/tutorials/best_practices/scene_organization.html)

Godot’s remaining systems provide useful boundaries: input mappings centralise controls; AnimationPlayer changes properties over time; buses route audio; Control nodes handle layout and focus; exports package runtime data. Copy these boundaries while keeping their implementations small. [Input actions](https://docs.godotengine.org/en/stable/tutorials/inputs/inputevent.html), [Animation](https://docs.godotengine.org/en/stable/tutorials/animation/introduction.html), [Audio buses](https://docs.godotengine.org/en/stable/tutorials/audio/audio_buses.html), [Control](https://docs.godotengine.org/en/stable/classes/class_control.html), [Exporting](https://docs.godotengine.org/en/stable/tutorials/export/exporting_projects.html)

## 3. What the PlayStation actually did

### Geometry, pixels and visibility

The PS1 split work between the **GTE**, Geometry Transformation Engine, which transformed vertices and calculated lighting, and the **GPU**, Graphics Processing Unit, which drew screen-space primitives.

A **vertex** is a polygon corner. GTE input vectors used signed 16-bit components. Its matrix calculations commonly used **fixed-point arithmetic**, representing fractions through scaled integers; matrix coefficients had 12 fractional bits. This does not mean every game’s world coordinates had one mandatory fractional format. The GTE also provided vertex lighting and **depth cueing**, blending colours towards a distant colour. [PSX-SPX GTE documentation](https://psx-spx.consoledev.net/geometrytransformationenginegte/)

The GPU received integer screen positions, without fractional-pixel vertex positions. This contributed to visible stepping as geometry moved. **Affine texturing** interpolated texture coordinates across the screen without correcting for perspective, causing characteristic warping. [GPU rendering reference](https://psx.wiki/hardware/gpu/rendering/)

There was no **depth buffer**, an image-sized store of the nearest surface distance. Games commonly used **ordering tables**, lists that grouped polygons by depth and submitted distant ones first. Intersecting polygons could still appear in the wrong order. Dividing large polygons into smaller pieces reduced both texture distortion and some sorting errors, at additional processing cost. [PSX-SPX depth ordering and perspective](https://psx-spx.consoledev.net/graphicsprocessingunitgpu/#gpu-depth-ordering)

### Textures, colour and memory

| Item | Real constraint |
|---|---|
| Main RAM | **2 MiB** for code and working game data |
| Video RAM | **1 MiB**, shared by displayed images, drawing targets, textures and palettes |
| Sound RAM | **512 KiB** |
| Texture page | Up to **256 × 256 texels**; a texel is one texture pixel |
| 4-bit textures | **16 palette entries**, 32 KiB per full page |
| 8-bit textures | **256 palette entries**, 64 KiB per full page |
| Direct-colour textures | **15 colour bits** stored in 16-bit words, 128 KiB per full page |
| Palette | A **CLUT**, colour lookup table, converts stored indices into colours |
| Rendered colour | **5 bits per RGB channel**, giving 32 levels each |

The memory totals come from the [PSX-SPX memory map](https://psx-spx.consoledev.net/memorymap/); texture layouts and palettes are detailed in the [VRAM reference](https://psx.wiki/hardware/gpu/vram/).

**Dithering** adds a small repeating pattern before reducing colour precision, disguising colour bands. The hardware used a **4 × 4** pattern, selectively enabled for supported primitive modes. Semi-transparency offered four equations: **B/2 + F/2**, **B + F**, **B − F**, and **B + F/4**, where B is the existing pixel and F the incoming pixel. Texture transparency also depended on command settings and a stored flag. [PSX-SPX GPU miscellaneous](https://psx-spx.consoledev.net/graphicsprocessingunitgpu/#gpu-misc)

Common low-resolution targets included **256 × 240** and **320 × 240**, often with cropped visible height. Higher and interlaced modes existed. Two 320 × 240 buffers at two bytes per pixel consume **307,200 bytes**, calculated before textures. The PS1 also had 24-bit display support, but ordinary polygon rendering produced 15-bit colour. [PSX-SPX framebuffer formats](https://psx-spx.consoledev.net/graphicsprocessingunitgpu/#gpu-video-memory-vram)

### Real games, animation and sound

There is no single trustworthy “typical triangle count.” Primitive size, textures, transparency, game logic and sorting all affect throughput.

Concrete developer figures are more useful:

- Naughty Dog’s preserved FAQ lists Crash at **532 triangles**, with animation recorded at **30 frames per second**. [Original FAQ preserved by Andy Gavin](https://all-things-andy-gavin.com/2011/08/)
- Jason Rubin’s account gives visible background budgets of **800 polygons** for Crash 1 and **1,300** for Crash 2/3. These are background budgets, not whole-frame triangle totals; polygons can include four-sided faces. [Making Crash, part 3](https://all-things-andy-gavin.com/2011/02/04/making-crash-bandicoot-part-3/)
- The production account describes collision needing to run at **30 fps**. Display refresh and game update rate are separate quantities. [Technical postmortem](https://all-things-andy-gavin.com/2011/03/28/crash-bandicoot-teaching-an-old-dog-new-bits-part-3/)

Animation was software-defined. Games could transform rigid body parts, deform geometry using bones, or store changing vertex positions. Crash used compressed per-frame vertex animation, allowing expressions and deformation beyond a simple jointed model. [Gavin’s explanation](https://all-things-andy-gavin.com/2012/01/06/parlez-vous-crash/)

The **SPU**, Sound Processing Unit, supplied **24 voices**, stereo output at **44.1 kHz**, looping samples, pitch control and hardware reverb. **ADPCM**, adaptive differential pulse-code modulation, compressed sample differences: a 16-byte SPU block represents 28 samples. Reverb used part of the limited sound RAM; disc audio provided additional input routes. [PSX-SPX SPU documentation](https://psx-spx.consoledev.net/soundprocessingunitspu/)

### What PS2 changed

PS2 introduced floating-point geometry processing and vector units, with **32 MiB main RAM**. Its Graphics Synthesizer supported perspective-correct textures, filtering, depth testing and more precise screen positions. It remained specialised hardware rather than a modern programmable shader system. [Architecture analysis, secondary source](https://www.copetti.org/writings/consoles/playstation-2/)

The graphics chip ran at **147.456 MHz** and had **4 MiB embedded video memory**. [PS2 developer reference](https://www.psdevwiki.com/ps2/Graphics_Synthesizer) Sony’s own combined-chip announcement confirms the **4 MB** embedded memory. [Sony announcement, preserved PDF](https://www.psdevwiki.com/ps2/images/5/5a/030421be.pdf)

SPU2 increased sound memory to **2 MiB** and voices to **48**. Actual image sizes varied: *Final Fantasy X* used **512 × 416**, while *Wrath of Cortex* used **640 × 448**, both interlaced. The latter’s Crash model is documented at **2,226 triangles**. These are examples, not console-wide budgets. I did not verify a representative whole-frame PS2 triangle count or frame-rate distribution. [Architecture analysis](https://www.copetti.org/writings/consoles/playstation-2/)

## 4. How Gravelocke compares

The current renderer already captures the strongest visible ingredients. Its behaviour is directly inspectable in [the shaders](https://github.com/Natkiio/gravelocke-engine/blob/first-try/native/shaders.h), [draw preparation](https://github.com/Natkiio/gravelocke-engine/blob/first-try/render.blood) and [GPU code](https://github.com/Natkiio/gravelocke-engine/blob/first-try/native/gpu.c).

| Current behaviour | Assessment and action |
|---|---|
| PS1 mode renders at 320 × 240 in Play | Good starting point. Keep the 4:3 presentation. |
| Projected corners snap to whole pixels | Good visual approximation. Exact GTE arithmetic would add little value. |
| Opaque textures use non-perspective interpolation | Correct central ingredient of PS1-style warping. |
| Lighting is calculated at vertices | Appropriate. Imported vertex colours are already supported; they are not missing. |
| Shader uses the documented dither matrix | Correct pattern. Application differs from hardware rules. |
| Colour reduces to 32 levels per channel | Appropriate, but the output tops out at 248/255; review the desired display mapping. |
| Nearest texture sampling in PS1 mode | Appropriate for the look. |
| Modern depth buffer | Historically different; retain it for reliable visibility. |
| Radial fog, calculated at vertices | Atmospheric, but an approximation of GTE depth cueing. |
| PS2 mode raises resolution and enables smoother textures | Useful style preset, not a PS2 simulation. |

Several details deserve correction or testing:

1. **Transparent textures remain perspective-correct in PS1 mode.** `blend_fs()` and `glow_fs()` use `in.uv`, while opaque surfaces use `bent_uv`. Make this deliberate or consistent.

2. **Smoke is not sorted back to front.** Transparent batches retain scene/particle generation order. Overlapping smoke can blend incorrectly. Sorting ordinary transparent cards is more useful than recreating PS1 ordering tables.

3. **Colour reduction occurs before transparent blending.** Consequently, the final blended image is not restricted to the same reduced colour set. A final colour-reduction pass would make the result more consistent, although hardware performed operations per primitive.

4. **Normals are transformed incorrectly for non-uniform scale.** A **normal** describes a surface’s facing direction. Multiplying it by the object’s ordinary transform can distort lighting when width, height and depth differ. Use the inverse-transpose transform, or explicitly constrain supported scaling.

5. **The “PS2 up to 480” comment is misleading.** PS1 also supported interlaced high-resolution output, and PS2 had other modes. Describe these as Gravelocke presets.

Worth adding for appearance: optional palette reduction during import, carefully subdivided large walls/floors, transparency sorting, and consistent colour treatment. Subdivision can initially happen in Blender.

Defer CLUT emulation, strict VRAM allocation, exact GTE rounding, primitive-size limits and ordering-table glitches. They would consume development time while often reducing visual reliability. Existing fog, vertex colour, low-resolution art and lighting deserve more attention first.

## 5. What a finished short horror game needs

These priorities assume exploration, keys, environmental storytelling and a small number of scripted encounters.

| Priority | Feature | Small sufficient version |
|---|---|---|
| **Must** | Saving and loading | One checkpoint; scene, player position, inventory and puzzle flags; recover safely from a failed write |
| **Must** | Menus | Start, continue, pause, restart and quit; proper mouse capture and focus handling |
| **Must** | Interaction | A **ray query**, testing a line from the camera, with distance and obstruction checks |
| **Must** | Triggers and doors | Box overlap events; scripted opening, locks and saved state |
| **Must** | Inventory | Named item IDs and counts; keys need no elaborate inventory screen |
| **Must** | Sound | One-shots, loops, volume groups and positional playback |
| **Must** | Scene changes | Existing loading plus persistent game state and explicit spawn points |
| **Must** | Settings | Saved volume, sensitivity, invert-Y, display mode and essential control configuration |
| **Must** | Delivery | Standalone Mac application with bundled dependencies and signing/notarization for normal distribution |
| **Should** | Text/dialogue | Notes, subtitles, prompts and simple conversations |
| **Should** | Animation | Transform clips, completion events and cancellation on scene exit |
| **Should** | Controller support | Actions, analogue movement/look, dead zones, hotplug and menu focus |
| **Should, if designed in** | Enemies | Small explicit behaviour states and dependable detection/movement |
| **Could** | General path-finding | A **navigation mesh**, walkable surface data used to calculate routes |
| **Could** | Advanced systems | Branching dialogue tools, skeletal blending, dynamic physics and cinematic editors |
| **Should after 0.01** | Windows | A separate tested platform milestone |

An enemy is optional; a broken enemy is costly. An authored waypoint route can support one stalker before general navigation is justified.

The code already changes scenes through `open_scene()`, but `Play.start()` starts a fresh Lua state. Persistent story state therefore needs a defined home outside that state. Likewise, existing editor save files are not save games.

## 6. Technical risks and practical responses

| Risk | Evidence and response |
|---|---|
| **Blood pre-alpha** | Upstream explicitly promises no backward compatibility before 1.0. Pin the compiler and library versions, archive a working toolchain and upgrade only in a separate branch after build, tests and a playable acceptance run. The current manifest does not declare a toolchain pin. [Official upgrade guide](https://github.com/anomalyco/blood/blob/dev/docs/guide/upgrading.md) |
| **Metal-only shaders** | Device creation advertises Metal formats and shaders are supplied as Metal source. SDL’s platform support does not translate these automatically. Later, adopt one shader source pipeline producing Metal, SPIR-V and Direct3D-compatible output. SDL_shadercross is an official candidate. [Shader formats](https://wiki.libsdl.org/SDL3/SDL_GPUShaderFormat), [SDL_shadercross](https://github.com/libsdl-org/SDL_shadercross) |
| **Lua sandboxing** | The C host opens standard libraries then removes selected globals; script environments inherit `_G`. This is not a verified security boundary. Use an allowlist of exposed functions, constrain project paths, restrict loading to text scripts, and add execution/memory limits. Treat imported projects as trusted until isolation is audited. [Lua environments and embedding API](https://www.lua.org/manual/5.1/manual.html), [LuaJIT extensions](https://luajit.org/extensions.html) |
| **File-format changes** | Scenes say `gravelocke scene 1`, but the reader does not enforce a supported version. Unknown numeric fields can be discarded on saving. Enforce versions, preserve originals during migration, and add stable saved object IDs before persistent gameplay depends on them. |
| **Homebrew dependencies** | The existing executable directly references `/opt/homebrew/opt/sdl3/...` and `/opt/homebrew/opt/luajit/...`. Bundle redistributable libraries, repair their internal loading paths, include licence notices and test on a machine without Homebrew. [SDL macOS distribution guidance](https://wiki.libsdl.org/SDL3/README-macos) |

Mac export also needs an application bundle containing the runtime and game resources, with writable saves stored outside it. Sign included executable code, enable Apple’s required hardened runtime protections, submit for notarization and attach the resulting ticket. [Apple distribution requirements](https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution.md)

**LuaJIT needs an early packaging experiment.** JIT compilation creates executable code while running, which hardened runtime restricts. Test the exact bundled build with the appropriate entitlement, or use a tested interpreter-only configuration. The reviewed code does not establish which signed configuration will work. [Apple JIT entitlement](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.security.cs.allow-jit)

## 7. Recommended version 0.01

Define 0.01 as **an editor that can author and export a complete ten-minute first-person horror slice**. It should establish the workflow needed to expand into a one-to-two-hour game.

**In:** existing rendering and editor tools; dependable first-person movement; named input actions; camera interaction; box triggers; Lua doors and pickups; basic sound; notes and prompts; pause/start/end menus; one checkpoint; persistent scene transitions; a standalone signed Mac build.

**Explicitly out:** Windows release, full PS2 rendering, skeletal animation, general navigation, combat, rigid-body simulation, branching dialogue editor, animation timeline editor, built-in modelling/code editors, multiplayer and hardware-accurate console emulation. Defer linked scene inheritance; use duplicated subtrees and shared scripts initially.

Build in this order:

1. **Prove packaging immediately.** Launch an exported empty room without Homebrew, Blender or Blood installed. Resolve LuaJIT signing before more systems depend on it.
2. **Stabilise time, input and identity.** Add fixed updates, pause/focus rules, actions, stable saved IDs and strict scene versions. These underpin later features.
3. **Finish player interaction.** Test stairs, corners, slopes, obstruction and doors. Expose a runtime ray query; picking already exists in the engine.
4. **Add sound.** Provide an Audio node, looping, positional volume/panning and buses. Sound is central to the intended atmosphere.
5. **Build one puzzle.** A trigger, note, key and locked door exercise the engine through actual content. Keep its rules in Lua.
6. **Add checkpoint and scene persistence.** Save explicit game facts rather than arbitrary Lua execution state. Verify collecting a key, changing scenes, quitting and continuing.
7. **Finish menus, settings and the ending.** Reuse the same UI controls throughout.
8. **Harden and ship the slice.** Check imports, missing files, repeated scene changes, corrupt saves and the final signed download. Make renderer fixes only where this content exposes a visible problem.

The release test should be concrete: someone downloads the app on another supported Mac, starts the game, reads a note, collects a key, opens a door, reaches a checkpoint, quits, continues and finishes—without developer assistance.
