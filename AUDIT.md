# The engine as it stands

A reading of the whole of Molten, made in November 2026 at version 1.3, file by file: what is
there, how it is put together, how a frame runs through it, what I found that is wrong or out of
date, and what is missing. `ARCHITECTURE.md` says how the engine works and stays the place to
read for that; this is the survey, and it is honest about the holes.

## In numbers

| | lines | files | |
|---|---|---|---|
| `Engine/` | 47,600 | 191 | the engine itself, 17 modules |
| `Editor/` | 26,700 | 20 panels, 78 commands | the editor, ImGui over the engine |
| `Tests/` | 17,600 | 84 files, 2,485 checks | **not built** (see below) |
| `Shaders/` | 5,500 | 16 `.metal` | joined into one source, two variants (with and without ray tracing) |
| `Tools/` | 5,300 | 13 scripts | assets, branding, models, fonts, the API reference |
| `Templates/` | — | 6 projects | a car, a plane, a boat, a figure, a shooter, a garden for several players |

The engine's largest modules are `Rendering` (10,100 lines), `Kit` (9,800: the components a game
gets for free), `Script` (6,300: visual scripts both ways), `Assets` (4,100) and `Core` (3,800).
84 components are declared across the engine. No file in the engine, the editor or the player
holds a `TODO`, a `FIXME` or a "not implemented": what is here is finished, and what is not here
is absent rather than half-written. That is unusual and worth keeping.

## How it is put together

Six layers, each knowing only the ones under it.

1. **`Math`** — one header. Vectors, matrices and quaternions over Apple's `simd`, plus the
   transforms, the projections and a random generator. 395 lines for the whole of it.
2. **`Core` and `Scene`** — the entity-component system (an entity is an id; components are
   plain structs in packed arrays), the scene as text, the frame clock, the profiler, logging,
   tasks ("in 2 seconds", "when the door opens"), saved games. `World` is the game without a
   screen: scene, physics, input, time and the ways components reach each other. Everything
   above can be run and tested without a window, and the templates are played to the end that way.
3. **The systems** — `Rendering`, `Physics`, `Audio`, `Animation`, `Assets`, `Input`, `Net`,
   `Water`, `UI`. Each owns its own components and knows nothing of the others.
4. **`Kit`** — what nearly every game needs, as components: a character that walks, a camera
   that follows, vehicles from their parts, navigation and guards, health and damage, ropes,
   cloth, terrain, foliage, splines, weather, interface pieces, a network session.
5. **`Game`** — a game's own components, declared with `MOLTEN_COMPONENT` and `MOLTEN_FIELD`,
   built into a dynamic library and reloaded while the editor runs. The editor reads their fields
   through the same reflection the engine's own components use, so a game's component looks and
   saves exactly like one of the engine's.
6. **`Editor`** — 20 panels and 78 commands over all of it, and `Player`, which is 131 lines:
   it loads a project and runs it. The same `Player/Main.cpp` is the Mac game and the iPhone app.

### A frame

The engine's loop (`Engine::update`): events → the developer keys → `simulate` → wait for a
drawable → render. `simulate` is the world's: fixed update and physics stepped as many times as
the fixed clock owes, then update, then the waiting tasks, then late update, then the particles.
Each kind of component is its own line in the profiler, which is why a slow game can be read
rather than guessed at.

The renderer then walks the scene once and builds plain arrays — the camera, the lights, one item
per visible mesh — and draws: skinning and ray-tracing refits and the particles' kernels (compute),
the environment cubemaps when the sky has changed, the clouds, traced light, the shadow maps, the
depth prepass, ambient occlusion, the scene itself (opaque, sky, transparent, particles, lines),
the bloom chain, and the final pass with tone mapping, the canvas and the editor's interface over
it. Every pass is made through one function, `Renderer::encoderFor`, which is why the GPU timer,
the per-pass counts and the frame debugger could all be hung off a single place.

### The two things that are genuinely unusual

**Visual scripts and C++ are the same thing.** `Script` holds a graph format, a runtime for it,
a converter to C++ (`GraphToCpp`) and — the hard direction — a converter from hand-written C++
back into a graph (`CppToGraph`, 2,238 lines, with `CppBoxes` keeping every character so nothing
is lost on the way round). A script can be drawn, turned into code, edited as code and drawn again.
Most engines give you one or the other.

**The editor is not privileged.** It is an ImGui program that uses the same public engine as a
game: the same reflection, the same scene files, the same asset database. Plugins get the same
`EditorAPI` the built-in panels use, and a game's components are indistinguishable from the
engine's. That is why the editor could grow to 26,000 lines without the engine knowing.

## What I found wrong or out of date

Six things. None of them break a build; all of them mislead whoever reads the repo next.

1. **The roadmap said audio was missing reverb, occlusion and buses. All three are there.**
   `Mixer` has groups with their own volume, mute and reverb send (those are buses), ducking
   (`duck()`), a Freeverb reverb, and per-voice muffling; `Kit::ReverbZone` drives the room by
   where the listener is, with presets and a fade at the edge; and `World::muffleFor` already
   muffles a sound by the walls between it and the ears — which is occlusion. Fixed in the roadmap.
2. **The roadmap said FBX import was missing. FBX, OBJ, Collada, STL and PLY all read.**
   `Assets/ModelFormats` brings them all into the same model the glTF reader produces, through
   ufbx, with skeletons and animations for FBX. Only USD is absent. Fixed in the roadmap.
3. ~~**Decisions taken in November have not reached the code.**~~ Done in 1.3: `Bumper` is out, the
   `Wheel` is the whole leg (its spring, damper and anti-roll bar are its own fields, as Unity's
   WheelCollider is one component and not three), and `Physics > Spring` is in — the soft
   counterpart of a Joint, for a suspension of one's own, a trailer on its hitch, a weight on a
   wire. A scene written before is read with its `Suspension` lines brought onto the wheel (the
   four field names are unchanged, so they simply land there) and its `Bumper` lines let go, with
   the vehicle's own box turned on in their place.
4. **Nine behaviours exist twice**: `Boat`, `DamageFlash`, `DriveControls`, `FlightControls`,
   `Follow`, `Hunter`, `ShootingTarget`, `Supply` and `Weapon` are each a component in the engine
   *and* a script in a template, where the template's copy shadows the engine's. Every template
   script is a duplicate of an engine component; none is a script of its own. The intent was the
   opposite: game behaviour as scripts, the engine general.
5. **Three items say "works, not finished" without saying what is missing**: the sky and clouds with
   height fog and shafts, the FFT ocean with foam and floating, and glTF skeletons with skinning and
   clips. All three work; nothing records what their author thought was still owed. Either the gap
   gets written down or the mark becomes `[x]`.
6. **The tests are not built by themselves.** 84 files and 2,485 checks, built only with `MOLTEN_BUILD_TESTS=ON`,
   which nothing sets. They cover the maths, the scene, collision, physics, cascades, particles,
   the mixer, fonts, the canvas, scene files, the asset database and the templates played to their
   end. Right now they are neither a safety net nor dead code, which is the worst of both: the
   struct-layout checks for `FrameUniforms` were edited this week and nothing ran them.
   Half-fixed in 1.3: `./build.command --tests` builds and runs them, so they are one command away.
   What is still open is whether they run without being asked — in the plain build or on a commit.
   A check that runs only when somebody already suspects something is not doing the job.

## What is missing

Ordered by what a game would feel first, with what each one actually involves. The roadmap holds
the same list in its own words.

### The engine's own shape

- **A job system.** ~~There is none.~~ Done in 1.3 (`Core/Jobs`): one pool, made once, as many
  threads as the machine has cores but one, and the thread that asks works too. `Physics::narrowPhase`
  used it in place of the up-to-seven `std::thread`s it created **on every physics step** — hundreds
  of thread creations a second to share work often smaller than the making of them. Long one-off work
  (reading a scene ahead, baking the probes, the clouds' noise) keeps a thread of its own on purpose:
  each runs for seconds and would hold the pool for seconds. What is left is the work that still waits
  on one core. Since then the particles the processor keeps and the search for what casts a shadow
  into each cascade use it too; animation does not yet. Collecting and culling were left on one
  core on purpose: a thousand items cost less to walk than the pool costs to hand them out.

- **The frame's own housekeeping.** Done in 1.3, and worth naming because it was free: the lists a
  view is drawn from -- its items, what is seen and what is seen through, the shadow casters, the
  batches -- were vectors made, grown and freed for every view of every frame, a fat array of a
  thousand things several times over. They are kept and cleared now. And where a thing was a frame
  ago was looked up in a hash table once per object per view, whether or not anything read it; now
  only the motion blur, the rain and the snow ask for it. Measured on four cores with a thousand
  things in two views: 155-180 microseconds a frame became 40-60, about three times less. That is
  a fifth of a millisecond in a frame that takes twenty-five, so it is housekeeping and not a
  remedy -- what holds the Driving game at 30-40 fps is a thousand draw calls, not this.
- **The engine/game boundary.** Decide it once and apply it: the engine keeps what any game needs,
  the templates keep what a particular game does. Today 84 components include `CharacterMover`,
  `Health`, `Damage`, `Collectible`, `Goal`, `Shooter`, `Weapon`, `DriveControls`, `FlightControls`,
  `Motor`, `Wing`, `Propeller` and `Hunter` — a specific game's vocabulary living in the engine,
  nine of them twice over (above).
- **The tests, run without being asked.** `./build.command --tests` is there as of 1.3, but a check
  nobody asks for is a check nobody runs. Built in CI, or in the plain build, they are worth their
  17,600 lines; run only on suspicion they still rot.

### Rendering

- **Ray tracing**: a denoiser, and the shadows of point and spot lights traced. The rays are
  there; what is missing is making few rays look like many.
- **Lightmaps** for static scenes: sharp baked shadows, which probes cannot give. The largest
  single piece of work on this list — a baker, a packer, a second set of texture coordinates,
  and the editor around it.
- **Reflection probes**: what shiny things mirror indoors, where there is no ray tracing. Needed
  for the iPhone more than for the Mac.
- **Terrain layers** (grass, rock and sand painted and blended) and **foliage moved by the wind**:
  both are shader work, both already waited for.
- **LOD**: more than the two levels there are now, made automatically (a mesh simplifier), and
  cross-faded instead of popping. The simplifier is the hard third.
- **MetalFX's temporal scaler.** The roadmap says it needs motion vectors and a jittered camera,
  and it is right. (An earlier reading of this file said both already existed. They do not, and
  that was wrong: `PassUniforms::jitter` is declared and never written or read by anything, and
  `InstanceData::previousModel` feeds where a vertex was a frame ago for the rain and for the
  screen-space motion blur -- which reprojects the depth buffer by the camera alone and so knows
  nothing of what moved within the scene.) Three things are needed first: the jitter actually put
  into the projection, a motion-vector target written by the scene pass per object, and a depth
  texture MetalFX can read -- the scene's depth is memoryless today, which means the GPU keeps it
  inside its pass and nothing can read it afterwards. A real piece of work, not a wiring job.
- **Blend shapes** for faces, beside the GPU skinning that is already there.
- **Compressed textures (ASTC)**, **asset bundles** and **streamed audio**: what the iPhone needs
  to open a large game quickly and not run out of memory.
- **Occlusion culling, HLOD, world streaming, additive scenes**: for a world larger than a circuit.
- **Indirect command buffers and GPU-driven culling**, and **Metal 4**'s argument tables: only
  when a scene is large enough to be held back by the processor preparing it.
- **A pipeline cache** (binary archives) and **precompiled shaders for iPhone**: the first frames
  of a game are spent compiling pipelines today.

### Beyond the renderer

- **Physics**: soft bodies, destruction, and continuous collision detection for fast bullets.
- **Audio**: adaptive music, and spatial audio through PHASE (real 3D, the room's own reverb) —
  the rest of this line is done.
- **Multiplayer**: finding a game without typing an address, Game Center matches, taking over when
  the host leaves; prediction and rollback for a game built for it.
- **Apple services**: Game Center (achievements, leaderboards, friends), iCloud saves, haptics on
  the phone and on controllers, the Mac App Store, visionOS.
- **iPhone**: ~~orientation and safe areas~~ done in 1.3. The orientation is the project's own
  setting, written into the Info.plist when the game is built; the screen's insets come through
  `Window::safeInsets` and every piece of interface is anchored inside what is left of the screen
  (`placeOnScreen`), so nothing sits under the notch or behind the home bar. Haptics are still missing.
- **A 2D engine**: sprites, atlases, tilemaps, 2D physics and lights. Almost an engine of its own,
  and only worth it for a 2D game.
- **Prefab overrides** edited in the Inspector (a placed copy keeps its own changes already; what
  is missing is seeing and reverting them).
- **Scenes written to merge well**: parents named rather than numbered, so that two people editing
  one scene can both be right.
- **USD import**, and **modding support**.

### Not on the list, and worth saying out loud

- **Video playback** for cutscenes and attract screens: nothing reads a video file today.
- **Crash reports** from a played game: there is a profiler for a frame that is slow and nothing
  for a frame that is the last one.
- **The project's website** is 307 lines of HTML. For an engine that means to be the one people
  reach for on Apple silicon, that is the thinnest part of the whole repository.

## What it comes to

The engine is further along than its roadmap says, and the roadmap is further along than its
website says. The renderer is its deepest part and the editor its largest; the component model
and the two-way scripting are the parts another engine would not have. What it lacks is mostly
of two kinds: the few big pieces that make a world larger than a circuit possible (lightmaps,
streaming, culling), and the shape of the thing itself — the job system is in as of 1.3, and what
is left of that shape is one clear line between what the engine is and what a game is.
