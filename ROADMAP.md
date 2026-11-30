# Roadmap

What Molten is, and stays: a game engine for Apple hardware only, on Metal, with games in C++ (and visual
scripts), made in a Unity-like editor. One person builds it, so every item has to earn its place: it goes in
when a game needs it.

`[x]` done · `[~]` started, works, not finished · `[ ]` to do

**Core**
- [x] Entities and components, with fields the editor reads (reflection: `MOLTEN_FIELD`)
- [x] Scenes saved as text and read back; prefabs
- [x] Game code in C++ built into a library and reloaded while the editor runs
- [x] Visual scripts, convertible to C++ and back
- [x] Plugins for the editor
- [x] Logging and a console; preferences kept between runs
- [x] Asset database: identifiers that survive renames and moves (`.meta`), import settings

**Rendering**
- [x] Physically based materials (lit, unlit, water) and hand-written surface shaders
- [x] Cascaded shadow maps; shadows of point and spot lights (1.3); frustum culling
- [x] HDR, tone mapping, bloom, vignette, ambient occlusion
- [~] Hardware ray tracing: sun shadows, reflections, one bounce of light; what is seen and what casts shadows chosen apart (1.3) — [ ] denoiser, point and spot light shadows traced
- [x] Sky and clouds, height fog with shafts of light
- [x] FFT ocean with foam, floating
- [x] Particles made of modules, streaks (rain), and on the GPU for hundreds of thousands of them (1.3)
- [~] LOD Groups: a near and a far model — [ ] more levels, made automatically, cross-fading
- [x] Quality levels and render scale

**Physics**
- [x] Rigid bodies, contacts, joints (ball, hinge, fixed, distance, rope, breaking)
- [x] Sphere, box, capsule, mesh and convex colliders (GJK and EPA)
- [x] Raycasts; buoyancy; liquids made of drops
- [x] Physics at scale (1.3): bodies at rest fall asleep together and wake when touched, pushed or left without support; the exact tests shared among the cores
- [x] Vehicles from parts: springs, tyres that slide, engine and gearbox, wings and propellers

**Audio**
- [x] Looping voices with pitch and volume, layered engines
- [x] Sounds placed in the world (volume and pan), muffled by the walls between them and the ears; groups with their own
      volume, mute and reverb send; ducking; Reverb Zones with presets (1.3)

**Animation**
- [x] glTF skeletons, skinning on the GPU (on the processor where the kernel is missing), clips with easing between them (blend shapes are their own line below)

**Interface and input**
- [x] Text, buttons, panels, images, gauges, touch buttons and stick; anchors; scales with the screen
- [x] Keys, mouse, touch, joystick axes; input actions remappable in the editor

**Editor**
- [x] Scene and Game views, docking, saved layouts, Hierarchy, Inspector, Explorer with previews, Viewer, Console
- [x] Move, rotate, scale gizmos; snapping; grid; several objects edited together; undo and redo
- [x] Play, Pause, Step; the interface laid out by dragging in the Game view
- [x] Material editor, effect editor, visual script editor
- [x] Export to iPhone and iPad from the editor, with the game's icon

**Platforms**
- [x] macOS
- [~] iOS and iPadOS, with the orientation the project asks for (Project Settings > Game) written into the
      application, and the interface laid out inside what the screen leaves it -- not under the notch or the
      island, not behind the home bar (1.3) — [ ] haptics

**Examples**
- [x] Showcase: a plaza of fourteen stations to drive round, made only of engine components and project scripts, with
      a car drawn from numbers -- it needs nothing but this repository (`python3 Tools/make_templates.py`)
- [~] Driving: a circuit, a Fiat 500 from its parts, four rivals, start lights, pit stops, weather, menus, touch controls
      — [ ] its car is somebody else's to give away, so the repository cannot hold it: `--driving` writes the project
      once the model has been imported (Tools/import_fiat500.py)

---

- [x] The launcher: the logo poured in, the projects on the left, the chosen one shown and asked about before it opens; loading screens for opening a project, a scene, building the code and exporting
- [x] The editor is an application with its icon (build/Molten Metal Engine.app); the engine finds its own files from the build folder
- [x] The Explorer: several chosen at once, Delete to the Trash, Cut and Paste and Move To, dragging many; scenes, prefabs and materials follow a file that moves
- [x] The Hierarchy: dropped between two rows, beside them in that order; under a parent between its children; several at once; Delete and Cmd+Backspace
- [x] C++ to visual script for code written by hand, not only for code made from a graph; what has no box is named
- [x] Visual scripting: a new board (gliding zoom, a map, wires that suggest the node to add), following the chosen entity and showing its own values
- [x] Particle systems made of modules as in Unity; no presets to start from; local or world space; a smooth line behind a moving emitter; buoyancy, curl noise, soft and lit particles
- [x] The night lit by the moon; heaped clouds lit gold at sunset; lens dirt
- [x] The interface's basic pieces only, and a Toggle
- [x] The launcher again: the projects on the left, the chosen one's scenes, files and numbers on the right, a progress bar that fills smoothly
- [x] Six templates to start from, none with code of its own: a car, a plane, a boat, a figure seen from behind (walking, running and jumping, animated), a rifle seen from the eyes, and the garden for several players
- [x] Each template made by the tests and played by them to its end, without a screen
- [x] A figure with bones and five clips made in code, its walk and run worked out from the feet so that they do not slide
- [x] First person: a view the mouse turns, a weapon with a magazine and a reserve, targets, machines that hunt, things to pick up
- [x] The pointer taken by a game that looks about with the mouse, and given back with Esc
- [x] Playing together: a host or a server and those who join, over UDP, with what must arrive arriving once and in order; a session and a "networked" component, and nothing to write for a game that needs no more
- [x] Clouds with depth, marched; water seen through; ray traced light at about a ray a pixel
- [x] Quality in seven groups and four levels, which a scene's own settings cannot exceed; dynamic resolution that works
- [x] Draw calls counted by kind (the scene's own, its shadows, depth, full-screen passes), and fewer of them: the sun's shadow cascades in one pass, and no shadow pass where nothing casts one
- [x] Shadows for point and spot lights: the nearest and brightest of them, in one atlas, as many as the quality allows
- [x] Spot light cookies (a picture the light shines through) and lights seen in the air: beams in fog and dust
- [x] Rain that runs down what it falls on, pulled by its weight, pushed by the wind and by the object's own speed; beads on paint, soaking into stone; snow that settles
- [x] Clouds that drift with the wind without stretching; their height and thickness, and what the quality level does to them, said where they are set
- [x] Cloth: pinned where chosen, blown by the wind, lying over colliders and meshes, made from the Hierarchy (3D Object > Cloth)
- [x] Shadow distance as a share of the quality's reach; wherever the quality level overrides a setting, an orange note says so beside it
- [x] An icon for every window, tool, component, kind of asset and quality group (a font of Lucide icons); a scene's lights, cameras, effects and sounds shown by theirs; tabs in a narrow place shrink to their icons
- [x] The Scene view's tools as grouped controls: the four tools, where the handles are, snapping, what is shown
- [x] Opening a project shows each step, how long it took, and the warnings and errors on the way
- [x] The Timeline window back, for `.timeline` files (Move, Camera, Sound, Value, Show, Trigger, Clip tracks, with a preview that puts everything back); the window that keys an entity's animations is now **Animation**, as in Unity
- [x] Particle effects as files: Save as Effect on a particle system, + New > Particle Effect, dropped into the scene or the Hierarchy
- [x] Models with bones posed on the GPU (a compute kernel), and ray tracing that follows what moves (refitted structures)
- [x] Bodies at rest fall asleep and wake when touched; the narrow phase shared among the cores
- [x] Shader Graph: shaders drawn as nodes
- [x] Light Probe Volumes: light baked into probes round a room or a building (how much sky each place sees, and what the walls throw back), so that indoors is as dark as its windows make it
- [x] Stable formats: every file says its version, a reader skips what is newer within one, and a newer version is refused with a message (Docs/FileFormats.md); an API reference made from the headers (Docs/API.md, Tools/make_api_docs.py)
- [x] The logo and the icon drawn again as vectors (Tools/make_branding.py), sharp at any size
What the Driving game needs now: it runs at 30–40 fps in the editor with 1000 draw calls, and it cannot yet
reach the App Store.
- [x] **CPU profiler**: time per part of the frame and per kind of component, five seconds of history, a frame held to
      look at (Window > Profiler); the slowest parts in the F1 overlay of a running game
- [x] **GPU profiler**: the GPU's time per frame and per render pass (Metal counters, Profiler > Frame), with the draws and the triangles of each (1.3)
- [x] **GPU instancing**: runs of the same mesh and material are drawn as one instanced draw (it was there already)
- [~] **Precompiled shaders**: the build compiles them (target `molten-shaders`, Tools/compile_shaders.sh) when the Metal
      compiler is installed; a mistake stops there, not as a magenta screen; the engine loads them when no source is newer.
      [ ] For iPhone too; a pipeline cache (binary archives)
- [~] **MetalFX upscaling**: below render scale 1, the picture is made the screen's size by MetalFX's spatial scaler.
      [ ] The temporal scaler with temporal anti-aliasing. Three things first, and none of them is there:
      the jitter put into the projection (`PassUniforms::jitter` is declared and nothing writes it), a
      motion-vector target written per object by the scene pass (the motion blur reprojects the depth by
      the camera alone, which knows nothing of what moved), and a depth texture MetalFX can read (the
      scene's is memoryless)
- [x] **Dynamic resolution**: the scene drawn smaller while the GPU is behind the target frame rate, larger again when it is not
- [x] **Signing and stores**: from the Build window, an iPhone game archived and sent to App Store Connect (TestFlight, then
      review); a Mac game signed with the Developer ID and notarized. [ ] The Mac App Store
- [x] **Development and release builds**: a Mac export marked Development turns on F1 (statistics and the profiler) and the
      other developer keys; an iPhone build marked the same shows them when three fingers land on the screen (1.3)
- [x] **Save games**: `SaveGame` with numbers, words and positions by name; slots as files beside the preferences
- [x] **Game controllers**: on the Mac through GLFW, on iPhone and iPad through the Game Controller framework, mapped to the
      same input actions as keys and touch
- [x] **Thermal state and Low Power Mode**: `world.deviceHeat()`, `world.isSavingBattery()`; hot, the scene is drawn smaller by itself
- [x] **Character controller**: a capsule moved, not pushed: slides along walls, climbs steps (their edges hold it as
      it goes up), stands on slopes it can walk and slides off steeper ones, shoves bodies that move
- [x] **Character mover and orbit camera**: walk and run where the input says, seen from the camera; jump, with a moment's
      grace after an edge; a camera turned with the mouse or the right stick that comes closer rather than go through a wall.
      [-] Blending from one camera to another: Camera Shots and a Camera Director (taken out in 1.2: a game's own code)
- [x] **Animator with states**: a `.animator` file of parameters, states (one clip, or a blend tree of clips by a number,
      kept in step), and transitions on conditions, after an exit time, eased over a time of their own; the character mover
      sets `speed`, `grounded`, `verticalSpeed` and `jump` by itself
- [x] **Animation events**: named moments of a state, sounds played, the rest for the game. [x] Root motion
- [x] **Clips made in the editor** (`.anim`): keys on any property of an entity and those under it, recorded in the
      Animation window; played by the Animator alone or as states of a controller, blended like a model's clips; on Timelines
- [x] **Animator window**: the controller as a graph of states and transitions, parameters and layers, lit while the game runs
- [x] **Animation from scripts**: Set Animator Float/Bool/Trigger, Play State, Play Clip; events as messages
- [x] **No typed names**: every field and visual-script box that names something offers a list of what it can be
- [x] **Animations of an entity's own**, keyed in the Animation window with Record; procedural tracks (wave, wander, a parameter); Time by
- [x] **Simulated atmosphere** (Rayleigh, Mie, ozone), flyable volumetric clouds at a height, lens flare, limb-darkened sun
- [x] **Water on any plane**: waves that rise, depth-tinted shallows, foam round what stands in it
- [x] **Project quality settings** (Settings/Quality.settings), area lights, particle pictures and collisions, trackball rotation
- [~] [x] **GPU skinning** (1.3: a compute kernel poses the vertices before the frame; ray tracing refits to them) — [ ] **blend shapes** (faces)
- [x] **Two-bone IK**: a foot or a hand on a target, the knee or elbow toward a pole
- [x] **Navigation**: a Navigation Area finds the walkable ground (slope, steps, room for the agents' size); paths by A*,
      pulled straight; Nav Agents walk them, with their Character Controller if they have one
- [x] **Guards**: a state machine on a Nav Agent: a round of points, chasing what it sees (distance, angle, nothing in
      between) or hears, searching where it was last seen, going back
- [x] **Prefabs by reference and variants**: a prefab placed in a scene, or in another prefab, is a copy that follows it
      (Unpack Prefab makes it the scene's own); a variant is its base with some values changed (Create Variant).
      [x] A copy's own changes: a part changed in the Inspector or moved in the Scene view keeps it, saved with the copy
      [ ] Overrides on a placed copy, edited in the Inspector
- [~] [x] **Light probes** (1.3: Light Probe Volumes, baked on the processor: the sky each place sees and the light bounced to it) — [ ] **reflection probes**: what shiny things mirror indoors, for scenes and devices without ray tracing
- [~] **Baked lighting** for static scenes: [x] into probes (1.3) — [ ] into lightmaps, for sharp baked shadows
- [x] **Clustered lights**: many point and spot lights at once (up to 1024: the view cut into tiles and slices, each pixel adds up only the lights of its cluster)
- [x] **Decals**: skid marks, puddles, dirt, without extra meshes
- [x] **Depth of field, motion blur, colour grading (LUT), auto exposure**
- [x] **Day and night**: the sky follows the sun by itself, warms at dawn and dusk, a moon at night; sky and fog follow (the Day and Night component was taken out in 1.2: turning the sun is a script's)
- [x] **Physical sky** (scattering in the shader), stars at night
- [x] **Particles on the GPU**: many more (up to a million an emitter, kept and moved in compute kernels, drawn with the count the GPU itself worked out), with textures, trails and collisions
- [ ] **Ray tracing denoiser**; shadows of point and spot lights traced
- [x] **Shader Graph** (1.3): shaders drawn as nodes (`.shadergraph`, Window > Shader Graph), made into surface shaders by the engine, beside the hand-written ones
- [x] **Water**: refraction and depth colour, shores
- [x] **Search everywhere and a command palette** (Cmd+K): actions, windows, Create, entities (with where they are), assets, plugins' menu items
- [x] **Asset dependencies**: what uses what, shown in the Viewer; unused assets found
- [x] **Hot reload of every asset**: textures, models, sounds, materials as they change on disk, in the editor (shaders already were)
- [x] **Timeline**: things moved along keys, camera cuts, sounds, values, shown and hidden, animation triggers; Window > Timeline to make them
- [x] **Terrain**: heights kept in a file, brushes (raise, lower, smooth, flatten) in the Scene view, collision
- [ ] **Terrain layers**: grass, rock, sand painted on it (needs a shader that blends them: with Phase 3)
- [x] **Foliage**: grass, trees, rocks painted with a brush, drawn as copies of one mesh, faded out with distance
- [ ] Foliage moved by the wind (a shader: with Phase 3)
- [x] **Splines**: Spline (points = children), Spline Follower, Spline Road with its collider; drawn and laid in the Scene view
- [x] **Interface layout groups**: rows, columns, grids, lists that scroll; sliders
- [x] **Text fields and fonts per text**: typed names kept between plays, the iPhone keyboard, a font of Assets per text and button
- [x] **Localization**: texts in a table per language (`Assets/Localization/it.txt`), chosen in the game or by the system's language
- [x] **Git in the editor**: changed files and how, commit, history, pull and push (Window > Source Control)
- [ ] Scenes written to merge well (parents by name, not by number)
- [x] **Frame debugger**: the passes of one frame, each one's result, step by step (Window > Frame Debugger: Capture a Frame keeps the next one)
- [x] **Keyboard shortcut editor**, editor themes (Edit > Preferences)
- [x] **Messages between scripts**: `world.send("doorOpened")`, heard by components (onMessage), by code that listens, by visual scripts (On Message, Send Message)
- [x] **Waiting**: `world.after`, `every`, `when`, and coroutines (`co_await world.seconds(2)`); Wait and Wait Until nodes
- [x] **Triggers and actions without code**: When / Then (Add Component > Logic): when something enters, a message, a value, a click, every few seconds; then up to four things
- [x] **Saving the state by itself**: a Saveable component; places, values, what is on and off, what was destroyed (kit::saveState, Save Game node, When / Then)
- [x] **Pools and spawners**: world.take / release; Spawner in waves, at most so many about; Lifetime puts back
- [x] **Scenes loaded in the background**, with a Loading Screen and "{loading:percent}"; scenes added on top of others (addScene)
- [x] **2D blend trees**: walking and running in every direction, mixed
- [x] **Animation layers with masks**: the body does one thing, the legs another
- [x] **An audio mixer with groups**: music, effects, voices, interface; volumes; the music lowered under voices
- [x] **Reverb zones**, and sounds muffled behind walls
- [x] **Editing many at once** in the Inspector
- [x] **Searching the Hierarchy** by name, component and tag
- [x] **Snapping**: to vertices, onto surfaces; aligning and spacing many
- [x] **Debugging visual scripts**: values on the wires as it runs, stopping at a node
- [x] **What a scene weighs**: triangles, textures, memory, draw calls by object
- [x] **Ragdolls** from a character's bones
- [x] **Floating**: things and boats on water
- [x] **Ropes and chains** ready made from joints
- [x] **Assets made smaller when built**: pictures for iPhone and Mac, sounds in 16 bits, the art programs' files left out (models as they are)
- [x] **Color grading** with a lookup table (Assets/Grading/Neutral 32.png to start from), and **exposure that adapts**
- [x] **Decals**: a picture projected onto what is under it, darkening (dirt, marks) or painted
- [x] **Depth of field** and **motion blur** of the camera
- [x] **Grass and trees moved by the wind**: a material's Sway, with the scene's wind
- [x] **A sky from the air itself**, with **stars** at night
- [ ] **Game Center**: achievements, leaderboards (best laps), friends
- [ ] **iCloud saves**
- [ ] **Haptics** on iPhone and controllers
- [ ] **Metal 4** where it helps: argument tables, the new command structure
- [ ] **Indirect command buffers and GPU-driven culling**, when scenes are large enough to need them
- [ ] **visionOS**: the game in a window, then immersive
- [ ] **Spatial audio** through PHASE: real 3D sound, occlusion, reverb from the room
- [~] [x] Audio buses, reverb zones, ducking — [ ] adaptive music, and effects of a group's own beside the reverb
- [~] [x] Ragdolls, [x] cloth (1.3), [x] ropes with links — [ ] soft bodies, destruction
- [ ] Continuous collision detection (fast bullets)
- [~] Multiplayer: [x] a host, a server and those who join, on a local network or by address (1.2) — [ ] finding games without typing an address, Game Center matches between friends, taking over when the host leaves; prediction and rollback only for a game made for it
- [ ] Occlusion culling, HLOD, world streaming, additive scenes — for large worlds
- [x] FBX, OBJ, Collada, STL and PLY import, every one brought to the engine's way (ufbx; FBX with its skeletons and
      animations) — [ ] USD
- [ ] Compressed textures (ASTC), streamed audio, asset bundles
- [ ] A 2D engine: sprites, atlases, tilemaps, 2D physics and lights — almost an engine of its own; only for a 2D game
- [ ] Modding support

What the reading of the whole engine in November 2026 found, and was written nowhere (AUDIT.md):
- [~] **A job system** (1.3): one pool, made once, as many threads as the machine has cores but one, with
      the thread that asks working too (`jobs::forEach`, Core/Jobs). The physics' narrow phase uses it, where
      it used to start up to seven threads on every step. Long work keeps a thread of its own on purpose
      (reading a scene ahead, baking the probes, the clouds' noise: seconds each, which would hold the pool).
      The particles the processor keeps are stepped on it (an emitter writes only its own), and so is the
      search for what casts a shadow into each cascade (1.3). Collecting and culling stay on one core on
      purpose: a thousand items cost less to walk than the pool costs to hand them out. [ ] Animation
- [x] **The frame's lists asked for once** (1.3): the items of a view, what is seen and seen through, the casters
      and the batches were vectors made, grown and freed for every view of every frame -- a fat array of a
      thousand things, several times over. They are kept and cleared instead, and where a thing was a frame
      ago is looked up only when something reads it (the motion blur, the rain, the snow): measured on four
      cores, 155-180 us a frame for a thousand things in two views became 40-60, about 3x
- [ ] **The line between the engine and a game**: the engine holds a particular game's vocabulary
      (character mover, health, damage, weapons, drive and flight controls, motors, wings), nine of
      them twice over, shadowed by a script of the same name in a template. Decide it once, apply it:
      the engine general, the templates specific
- [~] **The tests** (1.3): 84 files and 2,485 checks. `./build.command --tests` builds them and runs
      them (`ctest -L unit`, no GPU needed), so they are one command away instead of a CMake flag nobody
      remembers. [ ] Whether they run by themselves — in the plain build, or on a commit — is still open:
      left to be asked for, they are only run when somebody suspects something, which is not when a check
      earns its keep
- [x] **What was decided and done** (1.3): Bumper taken out; the Wheel is the whole leg, its spring, damper
      and anti-roll bar its own fields, as Unity's WheelCollider is one component; `Physics > Spring` added,
      the soft counterpart of a Joint. Scenes written before are read with their Suspension brought onto the
      wheel and their Bumpers let go (Scene/SceneFile). The Car Game and Plane Game templates are
      written in the new form, and the reader no longer starts a component the entity already has over
      again -- which is what made a migrated car stand still, every number of its wheels back to default
- [ ] **Video**: nothing reads a video file, so there are no cutscenes and no attract screen
- [ ] **Crash reports** from a played game: there is a profiler for a frame that is slow and nothing for
      a frame that is the last one
- [ ] **The project's website** is 307 lines of HTML, the thinnest part of the repository
