# Functions of the GOG Windows build that are not ported

These 67 functions exist in the GOG Windows build (SimCity 4 Deluxe 1.1.641) but have no counterpart in Open City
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
