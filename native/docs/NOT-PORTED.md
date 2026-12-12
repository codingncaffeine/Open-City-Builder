# Functions of the GOG Windows build that are not ported

These 83 functions exist in the GOG Windows build (SimCity 4 Deluxe 1.1.641) but have no counterpart in Open City
Builder. The reason is not that they were hard to port: nothing in the shipped game ever runs them, so porting them
would add code that never executes. The evidence for each family is below. If a later find shows one of them is
reachable (a plugin, a setting, a code path missed here), this file says where it is and what it would take.

Decided 2026-12-07 (phase 6o). The names ledger (`re/names/win-hand.tsv`, not in the repository) holds the same
rows with the answer `not-needed`. Addresses are virtual addresses in the GOG Windows executable.

## 1. The 2D alpha-blit routines (25 functions)

What they are: the pixel loops behind the framework's alpha-blending service `cGZAlphaBlt` (alpha, shade, shadow,
bright and stretch blits and the alpha / mask surface loaders). Open City Builder's `gz/AlphaBlt.h` keeps the
service's shape, and its back end (`IAlphaBltBackend`) has no implementation.

Why not ported: no code in the GOG Windows build reaches the service. Its class id `0x63260361` appears once, in the
graphic COM director's class list (`0x00989930`). Its service id `0x44136fdc` appears only in its constructor
(`0x009895b6`), and its interface id `0xe3260321` only in its QueryInterface (`0x00985d04`). No code creates the class
or asks the framework for the service.

To bring it back: implement `IAlphaBltBackend` from these loops, link `gz/AlphaBlt.cpp`, register the service.
(`GenericBufferClip` `0x00930be0`, which these loops share with the pie graph, is ported in `gz/RZDraw.cpp`.)

| GOG Windows address | What it is |
|---|---|
| `0x00930cf0` | a stretch blit row helper of the alpha-blit pixel loops behind cGZAlphaBlt |
| `0x00985640` | 16-bit shade through the table 00b63ae8, one of the alpha-blit pixel loops behind cGZAlphaBlt |
| `0x00986a50` | global alpha-blit function behind cGZAlphaBlt::AlphaBltNoClip |
| `0x00986e80` | global alpha-blit function behind cGZAlphaBlt::AlphaBltConstAlphaNoClip |
| `0x00987220` | global alpha-blit function behind cGZAlphaBlt::AlphaBltConstSourceNoClip |
| `0x00987440` | global alpha-blit function behind cGZAlphaBlt::ShadeBltConstAlphaNoClip, cGZAlphaBlt::ShadowBlitConstAlphaNoClip, cGZAlphaBlt::BrightBlitConstAl |
| `0x009875a0` | global alpha-blit function behind cGZAlphaBlt::ShadeBltNoClip |
| `0x009877f0` | global alpha-blit function behind cGZAlphaBlt::ShadeBltStretchNoClip |
| `0x00987bc0` | global alpha-blit function behind cGZAlphaBlt::ShadeBltWithAdditionalAlphaNoClip |
| `0x00987e60` | global alpha-blit function behind cGZAlphaBlt::ShadeBltStretchWithAdditionalAlphaNoClip |
| `0x00988270` | global alpha-blit function behind cGZAlphaBlt::AlphaBltSelfAlphaNoClip |
| `0x009885d0` | global alpha-blit function behind cGZAlphaBlt::AlphaBltHalfAlphaVariableSource1ConstSource2NoClip |
| `0x009888e0` | global alpha-blit function behind cGZAlphaBlt::AlphaSurfaceFromFile |
| `0x00988a80` | global alpha-blit function behind cGZAlphaBlt::MaskSurfaceFromFile |
| `0x00988f60` | global alpha-blit function behind cGZAlphaBlt::AlphaBlt |
| `0x00989000` | global alpha-blit function behind cGZAlphaBlt::AlphaBltConstAlpha |
| `0x009890a0` | global alpha-blit function behind cGZAlphaBlt::AlphaBltConstSource |
| `0x00989140` | global alpha-blit function behind 0x0098968a, cGZAlphaBlt::ShadowBlitConstAlpha, cGZAlphaBlt::BrightBlitConstAlpha |
| `0x009891e0` | global alpha-blit function behind cGZAlphaBlt::ShadeBlt |
| `0x00989270` | global alpha-blit function behind cGZAlphaBlt::ShadeBltStretch |
| `0x00989320` | global alpha-blit function behind cGZAlphaBlt::ShadeBltWithAdditionalAlpha |
| `0x009893c0` | global alpha-blit function behind cGZAlphaBlt::ShadeBltStretchWithAdditionalAlpha |
| `0x00989470` | global alpha-blit function behind cGZAlphaBlt::AlphaBltSelfAlpha |
| `0x00989500` | global alpha-blit function behind cGZAlphaBlt::AlphaBltHalfAlphaVariableSource1ConstSource2 |
| `0x0098968a` | global alpha-blit entry: the arguments reordered and passed to the clipped alpha blit 00989140 |

## 2. OpenGL driver slots (21 functions)

What they are: slots of the GOG Windows build's OpenGL driver (`cGLGDriver`, table `0x00ac36d0`): stencil, shade
model, texture image / pixel store, fog, vertex colors, texture residency, state queries, combine stages, polygon
offset, vertex format helpers. Open City Builder's driver (`render/gd/GLGDriver.cpp`, OpenGL 3.3 with the
fixed pipeline emulated in GLSL) leaves them to `cGDriverBase`, which counts every such call.

Why not ported: the game's renderer never calls them. The only renderer path to any of them is fog
(`SC4DrawContext::SetFog`, drawn only while `cSC43DRender`'s fog flag is set), and no code in the GOG Windows build
turns that flag on (no call to the renderer's `SetViewFogEnabled`, slot 70, `0x007c2c10`). Across 180 kit runs
(cities, tools, the region screen, the UI) the driver's counter reported zero calls left to `cGDriverBase`.

To bring it back: run with `SC4_DEBUG=1`. The end-of-run line `driver: N unsupported call kinds` names any slot the
game reaches, and that slot gets ported into the GLSL driver.

| GOG Windows address | What it is |
|---|---|
| `0x0087c4c0` | the Windows OpenGL driver implements this slot |
| `0x0087c5a0` | the Windows OpenGL driver implements this slot |
| `0x0087c5d0` | the Windows OpenGL driver implements this slot |
| `0x0087c5f0` | the Windows OpenGL driver implements this slot |
| `0x0087c680` | the Windows OpenGL driver implements this slot |
| `0x0087c6c0` | the Windows OpenGL driver implements this slot |
| `0x0087c740` | the Windows OpenGL driver implements this slot |
| `0x0087cbf0` | the Windows OpenGL driver implements this slot |
| `0x0087cc20` | the Windows OpenGL driver implements this slot |
| `0x0087cd20` | the Windows OpenGL driver implements this slot |
| `0x0087ce00` | the Windows OpenGL driver implements this slot |
| `0x0087cec0` | the Windows OpenGL driver implements this slot |
| `0x0087cee0` | the Windows OpenGL driver implements this slot |
| `0x0087cf00` | the Windows OpenGL driver implements this slot |
| `0x0087cf20` | the Windows OpenGL driver implements this slot |
| `0x0087d130` | the Windows OpenGL driver implements this slot |
| `0x0087d170` | the Windows OpenGL driver implements this slot |
| `0x0087d1b0` | the Windows OpenGL driver implements this slot |
| `0x0087d1f0` | the Windows OpenGL driver implements this slot |
| `0x0087d230` | the Windows OpenGL driver implements this slot |
| `0x008da980` | the Windows OpenGL driver implements this slot |

## 3. The OpenGL driver's lighting extension (7 functions)

What they are: the fixed-function lighting interface the OpenGL driver hands out (table `0x00ac381c`: enable
lighting / a light, ambient, light color / direction, materials).

Why not ported: the driver hands it out only for QueryInterface `0x87e2b87d`. That id appears in the executable only
in two QueryInterface compares (`0x0087d689`, `0x00882a04`), so nothing ever requests the extension.

| GOG Windows address | What it is |
|---|---|
| `0x0087d330` | slot of the lighting extension interface of the Windows OpenGL driver |
| `0x0087d350` | slot of the lighting extension interface of the Windows OpenGL driver |
| `0x0087d380` | slot of the lighting extension interface of the Windows OpenGL driver |
| `0x0087d3c0` | slot of the lighting extension interface of the Windows OpenGL driver |
| `0x0087d430` | slot of the lighting extension interface of the Windows OpenGL driver |
| `0x0087d490` | slot of the lighting extension interface of the Windows OpenGL driver |
| `0x0087d530` | slot of the lighting extension interface of the Windows OpenGL driver |

## 4. Streamed sound playback (14 functions)

What they are: the sound library's stream player (`_SNDSTRM`: channels, requests, purge) and its streamed unpackers
(the third entry of each mixer unpacker group, used only by streamed / dynamic voices) with their stream buffers.

Why not ported: streamed voices come only from AEMS stream patches (id `0xc000` and up). All 47 shipped module banks
(type 0, group `0x8a5971c5`) declare 0 streams (header offset `0x1a`), and every shipped sample is a one-shot or
looped XA timbre (the `sndsys_bank` unit test checks codec 10 across every bank). Open City Builder reports the stream
player as unwired (`sndsys/SndAems.cpp`, `_SNDAEMSI_destroyinstance`), so a sound mod that adds streams would
show up in the log. The one-shot and looped PCM and XA unpackers are all ported.

To bring it back: port `_SNDSTRM` and the streamed unpackers from these addresses into `sndsys/`.

| GOG Windows address | What it is |
|---|---|
| `0x00869450` | the stream purge of _SNDAEMSI_destroyinstance |
| `0x008695d0` | stream channel by index |
| `0x008695f0` | stream channel close |
| `0x0086e280` | stream request status |
| `0x0086e3c0` | stream channel destroy |
| `0x0086e430` | stream buffer refill |
| `0x0086e5d0` | stream buffer position |
| `0x0086e6f0` | stream request by handle |
| `0x00872d80` | streamed XA unpacker |
| `0x00872ee0` | streamed unpacker set-up of the codec 4 group (mixer entry 11) |
| `0x00873070` | streamed XA unpacker set-up (mixer XA entry 2, takes the voice's stream channel) |
| `0x00873300` | streamed PCM unpacker |
| `0x008733f0` | streamed PCM unpacker set-up |
| `0x00873520` | stream channel of a voice |

## 5. Saving a riot (2 functions)

What they are: the Write and Read of a riot (`cSC4DisasterInstanceRiot`, class `0x4a38206d`): version 2, the phase, the
riot's timer and next update second, then each leader's automaton, strength, level, highest level and road tile.

Why not ported: no code hands a riot to the save writer. The riot's leaders are created without a listener (`AddLeader`
`0x0057dd00` passes 0 to the pedestrian manager's `CreateAutomaton` and sets state 8 with no controller), so an automaton's
saved callbacks never include the riot. The riot manager and the disaster layer have no Write. None of the 834 city saves
in the test bed has a record of type `0x4a38206d`; 16 of them have lot records (`0xc9bd5d4a`), the control. A city saved
during a riot reloads without it in both builds.

To bring it back: give `cSC4DisasterInstanceRiot` the serializable interface (`0xe4fda3d4`, class id `0x4a38206d`) and port
these two from the addresses below; the GZCOM creator is already registered.

| GOG Windows address | What it is |
|---|---|
| `0x0057d810` | cSC4DisasterInstanceRiot Write |
| `0x0057e870` | cSC4DisasterInstanceRiot Read |

## 6. The prop placement properties resource (3 functions)

What they are: the resource factory `cSC4PropPlacementPropertiesFactory` (class `0xa83479ea`) for resources of type
`0xa83479d3`: Create makes a 0xb8-byte properties object, Read and Write stream its 6 bytes, 16 floats and 0x50 raw bytes.

Why not ported: the factory is registered with the resource manager at start-up (`cSC4App::PreFrameWorkInit`,
`0x00452360`; Open City Builder's `sc4/AppResources.cpp` registers the same pair), but no code ever asks for a resource of
type `0xa83479d3`: the id appears only in that registration and in Create. None of the 22 data files of the game and none
of the 834 test-bed saves holds one. Open City Builder's factory creator reports itself as unwired, so a plug-in that
ships the type would show up in the log.

To bring it back: port the factory from these addresses and give `cSC4PropOccupant` its placement properties
(`GetPropPlacementProperties` / `SetPropPlacementProperties` answer nothing today).

| GOG Windows address | What it is |
|---|---|
| `0x005ede90` | cSC4PropPlacementPropertiesFactory Create (class `0xa83479d3`) |
| `0x005edef0` | cSC4PropPlacementPropertiesFactory Read |
| `0x005edf90` | cSC4PropPlacementPropertiesFactory Write |

## 7. The scripted window commands' input events (3 functions)

What they are: the key and mouse-button names of `GZWinGenerateInputEvent` (`0x005c66b0`, a table from names such as
"enter" or "left" to key codes) and the two allocators of the synthetic key and mouse messages it builds (`0x005c3f30`,
`0x005c3f60`).

Why not ported: every event they help build is handed to an input queue held at `+0x24` of `cGZWinCommandSystemSupport`,
and nothing in the GOG Windows build ever sets that field: the constructor (`0x005c4db0`) writes zero and no other code
writes it. The shipped game therefore calls through a null pointer when a script sends a key, button, character or
wheel event. Open City Builder ports the command and its cursor move (which does not use the queue) and drops the other
events. Until 2026-12-07 this section held `cSC4StringSpecificationOccupantFilter`, wrongly listed as never created: the
`GetOccupantCount` command creates it, and it is ported now (phase 6m).

To bring it back: give the window commands an input queue (the window manager's message input) and port the name table.

| GOG Windows address | What it is |
|---|---|
| `0x005c66b0` | the key and mouse-button names of GZWinGenerateInputEvent |
| `0x005c3f30` | the synthetic mouse message allocator |
| `0x005c3f60` | the synthetic key message allocator |

## 8. Saving the complex view filter (2 functions)

What they are: the Write and Read of `cSC4ComplexViewOccupantFilter` (class `0xca0e3852`), the filter a data view gives the
3D view.

Why not ported: the filter is made only by `cSC4WinMapView::SetDataView` (`0x007a49b0`, constructor `0x0079fe60`) and lives
with the map view, which saves nothing. The class id appears only in its GetGZCLSID (`0x0079fea0`). Open City Builder builds
the filter the same way and keeps it in memory only (`sc4/ComplexViewOccupantFilter.h`).

To bring it back: port these two and give the class its serializable interface.

| GOG Windows address | What it is |
|---|---|
| `0x0079f9a0` | cSC4ComplexViewOccupantFilter Write |
| `0x007a2150` | cSC4ComplexViewOccupantFilter Read |

## 9. The developer tools' file dialog (1 function)

What it is: the message handler of a file-browser dialog subclass: OK (`0xbaa55d58`), Cancel (`0xbaa55d59`) and the close
message `0x7abe7204`. Two windows build it: the Save As dialog of the lot configuration editor and network lot editor
(`0x00485390`, `0x0049aa60`) and the Open dialog of the Lua script console (`0x008b0a90`, from `0x008b2960`).

Why not ported: both are developer tools. The lot configuration editor's remaining parts (its Save As among them) and the
Lua script console belong to phase 11 (developer tools), decided 2026-11-30 and earlier (s101). They come with that phase.

| GOG Windows address | What it is |
|---|---|
| `0x0047aa50` | the file-browser dialog handler of the editors' Save As and the script console's Open |

## 10. The -GZShutdownLog switch (part of a ported function)

What it is: a block of `cSC4App::PreFrameWorkInit` (`0x00452ffe`..`0x0045316e`), not a function of its own.
`-GZShutdownLog:<file>[,<prefix>]` deletes the file and sets the environment variables `RZSTD_OUTPUT_FILE_PATH` (the file;
a relative path gets a directory put in front) and `RZSTD_OUTPUT_PREFIX` (the prefix, `StdOut: ` when none is given).

Why not ported: nothing in the GOG Windows executable reads either variable (each string is referenced only by this
block), so the switch's only effect is deleting the named file. Which directory a relative path gets could not be read
with certainty from the stack layout. The `-GZLog:` switch in the block before it is ported (`SC4OpenLogFile`).

To bring it back: port the block in `cSC4App::PreFrameWorkInit` after the `-GZLog:` handling.


## 11. The shore wave producer list (5 functions)

What it is: `cSTEWaterWave`, a list of shore wave producers (a position and an orientation each) with their bounding
rectangles. The terrain's wave helpers (`IsGoodWaveProducerLocation` calls `0x007623b0` at `0x00749c67`,
`TryToCreateWaveProducerForShore` calls `0x007623d0` at `0x0074bcb6`) feed it through the terrain view's `+0x74`.

Why not ported: the GOG Windows build never creates the object. The terrain view's constructor (`0x007567c0`) zeroes
`+0x74`, and no code in the terrain and terrain view functions (`0x00749000`..`0x0075ca00`) stores anything else there;
`Init` (`0x0075c420`) registers it with the renderer and `Shutdown` (`0x007560f0`) releases it only when it is non-null.
The wave helpers check the pointer first, so with it null they do nothing, which is what Open City Builder's terrain
does (`ITerrainView::WaveSystem` answers null and `cSTETerrain` keeps the same checks).

To bring it back: implement `ITerrainWaveSystem` (`sc4/cSTETerrain.h`) from these functions and return it from the
terrain view host.

| GOG Windows address | What it is |
|---|---|
| `0x00762100` | cSTEWaterWave::ComputeWaveBoundRectForProducer |
| `0x00762300` | cSTEWaterWave::Shutdown |
| `0x00762360` | cSTEWaterWave::RectIntersectsTheBoundRectOfCurrentProducers |
| `0x007623b0` | cSTEWaterWave::GetMeanWaveOrientation |
| `0x007623d0` | cSTEWaterWave::AddProducer |

## 12. The debug level drop during a display-mode switch (part of a ported function)

What it is: a block of `cSC4App::PostFrameWorkInit` (`0x004534ad`..`0x004534da`). When the Windows graphic system has a
DirectDraw display-mode switch pending (`cGZGraphicSystemW32` byte `+0xa2`, set at `0x00990a60` when the current mode
differs from the desired one; read through graphic system vslot `0x30`), a framework debug level of 2 is lowered to 1
(`cGZFramework::SetDebugLevel`, `0x0087948c`).

Why not ported: the port's graphic system runs on SDL and never switches the display mode, so the condition cannot hold.
The debug level only changes how much the framework logs.

To bring it back: give the port's graphic system a pending-mode-switch flag and run the block after the command support
objects in `cSC4App::PostFrameWorkInit`.

## 13. The vertex-buffer extension draw paths (2 functions)

What they are: `cSC4ParticlesEffect::RenderActiveParticlesVB` (`0x005b4b90`) and
`cSTETerrainView3D::DrawTextureLessTerrainSurfaceWithVertBufExtension` (`0x007521c0`). When the DirectX 7 driver offers its
vertex-buffer extension (`cIGZGDriverVertexBufferExtension`, the driver's primitive manager) and the render property
"use vertex buffers" is on, particles (`cSC4ParticlesEffect::Update` `0x005b8759`) and the terrain's texture-less pass
(`cSTETerrainView3D::DrawTerrainSurface` `0x0075bdd4`) stream their vertices through it.

Why not ported: the port's graphics driver is OpenGL and has no such extension, so both take their other path
(`RenderActiveParticles`, `DrawTextureLessTerrainSurface`), which draws the same triangles with the same colors and
textures. Only how the vertices reach the GPU differs.

To bring it back: give the OpenGL driver a vertex-buffer extension object and return it from the effects manager's and the
terrain view's hosts (`VertexBufferExtension`); both callers already choose the path from it.

## 14. Time-sliced trip path searches (part of the traffic simulator's search phases)

What it is: retail's two trip search phases (`0x0071d020`, `0x0071d440`) can suspend a path search when its work time runs out and
resume it on the next call (the trip in progress at `+0x838`). After a network change (`DoConnectionsChanged` sets `+0x888`) the
next phase resets both path finders (`cSC4PathFinder::Reset`, `0x006d6e80`: the resume flag `+0xc4`) so nothing resumes on the
old network.

Why not ported: the port's search phase runs every path search to its end (work time 0, `sc4/TrafficCycle.cpp` SearchPhase) and
budgets the day by the number of trips instead, so no search is ever suspended and there is nothing to reset. The trips found
are the same; only how the work is split across calls differs.

To bring it back: give SearchPhase a work time, keep the trip in progress between calls, and reset the path finders on the
first call after DoConnectionsChanged.

## 15. Loose sound file folders (the sound system's directory segments)

What it is: the sound system's INI (in `Sound.dat`) creates two directory segments, class `0xa079ce1b` over
`<data folder>\Sound\HitLists\` and `<data folder>\Sound\TLO\` (`cHitIniFile::ProcessDBSegmentsEntryCreate`, Windows `0x009362c9`,
then `cHitMan::AddDBSegment`, `0x00938b50`). Loose sound files placed there would be found by their keys.

Why not ported: the port has no directory segment class, so the two entries are skipped. The GOG and Steam installs have no
`Sound` folder at all, so in retail both segments are empty: the sounds come from `Sound.dat` in either build.

To bring it back: port the directory segment class (a folder walked into keys by the file map the INI's directory-files entries
fill) and register it with the COM directory under `0xa079ce1b`.

## 16. Platform and container layers the port's own code stands in for (phase 18, 2026-12-12)

Each of these Windows functions ran in a retail coverage run and has no counterpart call in the port, because the layer around
it is the port's own. None changes what the game shows or simulates.

| Windows | What retail does there | What the port does instead |
|---|---|---|
| `cGZCanvasW32` (`0x0098bd80` SetArea, `0x0098c690` ForceFullSystemRedraw, `0x0098cc30` / `0x0098cc40` GetW / GetH, `0x00989ce0` cGZCanvasMessage::Create) | the Win32 window: size, repaint, canvas messages | the SDL platform layer owns the window and posts the canvas, mouse and key messages itself |
| `cGZDrawContextAsBuffer` (`0x0082abf0`, `0x0082ace0`, `0x0082b750`, `0x0082b760`) and the bitmap resource factory's `cGZPersistBufferResource` (`0x0090b9e7`, `0x00977309`, `0x009780dc`, `0x00978183`) | software buffers at the game's fixed resolution | D10: the graphics host's buffers at the frame's resolution; bitmaps decode into them through `cSLBuffer`'s host |
| `cGZDefaultAllocator` (`0x0093057f`, `0x00930589`) | storage of the `cGZArray<>` template | `std::vector` |
| `cRZIniFile::SectionExists` from `cGZGraphicSystem::LoadAllDrivers` (`0x009904d0`) | probes the graphics ini for driver DLL sections | one built-in SimGL driver over OpenGL |
| `cSC4UIHTMLHook::TestURL` from `cGZWWWSystem::LoadDocument` (`0x008f833d`) | the WWW system asks each URL hook for its scheme | the HTML window resolves `sc4://` URLs itself (`cSC4UIHTMLHook::KeyFromURL`) |
| `cGZPersistBinaryResource::SetData` (`0x00983d90`), `cGZPersistResourceManager::GetPrivateResource` (`0x00972d60`) | the binary resource factory; uncached record reads | the hosts read raw record bytes through the platform resource reader |
| `cGZLua5::QueryInterface` (`0x008b8cf0`), `cSC4App::QueryInterface` (`0x00449250`), `cRZVariant::QueryInterface` (`0x00914e56`), `cSCProperty::SetPropertyValue` (`0x005fd7f0`) | COM lookups of objects the caller already holds; exemplar properties set after creation | direct references (the Lua state, `SL::spSC4`); typed property getters; properties built with their values |
| `cGZDBSerialRecordAsIGZFile::SeekToRelativePosition` from `cRZIniFile::GetFileLine` (`0x0091ca15`) | byte-by-byte ini line reads with a one-byte seek back after CR | the port's ini reader parses the text whole |
| `0x00a04d88` (named `cSC4WinSnapshotTaker::TakeSnapshot` by the Mac pairing; it is in the MSVC CRT's number formatting) | CRT floating-point formatting | the platform C library |

One deliberate difference in a ported function: the configuration log `<computer name>-config-log.txt`
(`cSC4ConfigRuleManager::SetOptionsFromConfiguration`, `0x007d18e0`) goes to the user data folder, since Windows' folder (the
game's `Apps` folder) is usually read-only in a Linux install.
