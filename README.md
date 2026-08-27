# SourceVita Engine

![SourceVita Engine Logo](Source-logo-bg.png)

Source Engine ported to **PS Vita** (ARM/vitaGL).

> *Source is a 3D game engine developed by Valve. It debuted as the successor to GoldSrc with Half-Life: Source in June 2004, followed by Counter-Strike: Source and Half-Life 2 later that year. Source does not have a concise version numbering scheme; instead, it was released in incremental versions.*

Source code is based on the TF2 2018 leak. **Do not use for commercial purposes.**

This project uses **waf** buildsystem. If you have waf-related questions look https://waf.io/book

---

## Current Status (2026-08-27)

**World geometry renders on real PS Vita FW 3.65.** Textures load and display, lightmaps apply, vertex shader patches handle >4 attributes. Remaining issues: overbright red tint from 8-bit FBO (no float precision for lightmap overbright), FP16 varying interpolation causes moiré on distant surfaces, skybox not yet rendered, some texture format artifacts.

---

## Progress Timeline

### Phase 1 — Engine Boot & Stability ✅
- Stable boot on real PS Vita FW 3.65
- SceLibc mspace allocator (192MB heap)
- BSP map `d1_trainstation_01` loads, heartbeat at 240+ frames
- All GL function stubs, NULL guards (280+ crash sites eliminated)
- Cross-compiled with GCC 15.2.0

### Phase 2 — Shader Pipeline ✅
- vitaGL POSTPONED mode with GLSL→Cg preamble macros
- SceShaccCg compiles Cg → GXP
- Vertex attribute patching: 4-attr fold for >4 attribute programs (v36-v49)
- GXP param table, varyings masks, primary_reg_count, USSE code relocation — all rewritten at link time
- Fresh-pointer re-register to break driver dedup cache
- Shader cache with auto-invalidation (XXH3_64bits hash)
- ~387 fragment shaders + 261 vertex shaders compile successfully

### Phase 3 — Rendering Pipeline ✅
- World geometry visible: BSP walls, floors, props render into 640×480 FBO
- Lightmaps upload to GPU via WriteTexels → glTexImage2D
- FBO → fullscreen quad blit → 960×544 display
- **HAVE_UNFLIPPED_FBOS** fixes Y-axis orientation for FBO rendering
- Depth buffer: STORE_DEPTH_STENCIL + depth ALWAYS+WRITE forced for FBO scenes
- Cull mode: SCE_GXM_CULL_NONE forced for FBO scenes (v32 fix)
- Texture formats: RGBA8 for lightmaps, DXT1 for diffuse (native S3TC on SGX543)

### Phase 4 — Rendering Quality 🔧 IN PROGRESS
- ✅ Textures load and display correctly (26/48 VTF files)
- ✅ Lightmap data reaches GPU (UpdateLightmap path alive)
- ✅ Vertex shader patches handle 6-7 attribute programs
- 🔧 **Overbright red tint**: pc[12]=4.59 × warm lightmap saturates R channel in 8-bit FBO. Float FBO not available on SGX543.
- 🔧 **FP16 moiré**: SGX543 interpolates varyings at half precision. Lightmap UVs (0-512 texels) lose precision → shimmering on distant surfaces.
- 🔧 **Skybox**: Not yet rendering — DXT1 cubemap upload path needs investigation.
- 🔧 **Texture format artifacts**: Green/pink strips at FBO boundaries — GXM tiling + region clip mismatch.

---

## What Works

- ✅ Engine boots and runs stably on real HW
- ✅ BSP map loads, world geometry renders
- ✅ Textures upload and display (DXT1, RGBA8)
- ✅ Lightmap data reaches GPU
- ✅ Vertex shader patches: attribute fold, varying masks, code relocation
- ✅ FBO rendering with correct orientation
- ✅ Depth buffer and culling
- ✅ Quad blit (fullscreen display copy)
- ✅ ~600 shaders compile (cache fills on first run)

## What Doesn't Work Yet

- ❌ **Overbright red tint** — 8-bit FBO can't preserve lightmap overbright (pc[12]=4.59)
- ❌ **FP16 moiré** — Lightmap UVs in texel space (0-512) lose precision in half-precision interpolation
- ❌ **Skybox** — Cubemap upload path not functional
- ❌ **Green/pink artifact strips** — GXM tiling at FBO boundaries
- ❌ **Game UI** — `EngineVGui()->Init()` blocked with `#ifndef PSVITA`
- ❌ **Sound system** — Untested
- ❌ **Gamepad input** — SDL input works, no Vita button mapping

---

## Rendering Pipeline

```
SCR_UpdateScreen (PSVITA path)
├── materials->BeginFrame()
├── V_RenderView()                    ← world DIPs into 640×480 FBO
│   ├── GLMContext::WriteTexels()     ← texture upload (BGRA→ABGR conversion)
│   ├── patch_vertex_program()        ← attribute fold for >4 attrs
│   ├── upload_uniforms()             ← vc/pc constants to GPU ring buffer
│   └── sceGxmDraw()                 ← rasterize world geometry
├── vita_draw_fullscreen_quad(tex=1)  ← FBO→display blit (960×544)
├── materials->EndFrame()
└── Present → vglSwapBuffers()
```

### Shader Compilation Pipeline

```
Engine GLSL (#version 130)
  → min_preamble_vs/fs adds type macros (vec2→float2, texture2D→tex2D, VIN→TEXCOORD)
  → vita_ensure_sampler_decls() adds missing sampler declarations
  → SceShaccCg compiles Cg → GXP binary
  → glLinkProgram() patches GXP:
      ├── vita_attrs_strip_fold() — fold >4 attr to {0,4,8,12}
      ├── vita_gxp_dense_attrib_indices() — dense resourceIndex
      ├── vita_gxp_dense_varyings_masks() — dense varying bitmasks
      ├── vita_gxp_primary_reg_count() — clamp to ≤16
      ├── vita_gxp_relocate_code() — PRIMATTR 4i→2i in USSE bytecode
      └── sceGxmShaderPatcherRegisterProgram() — fresh GXP snapshot
```

---

## Architecture Notes

### Memory Layout

| Region | Size | Purpose |
|--------|------|---------|
| mspace heap | 192 MB | All malloc/free/new/delete via SceLibc mspace |
| Cg arena | 24 MB | SceShaccCg scratch (monotonic bump allocator) |
| Sort arena | 16 MB | Bump allocator for material sorting |
| BSS | ~14.4 MB | Global variables |
| Thread stack | 1 MB | Main launcher thread |

### Platform Guard Convention

```cpp
// Before:
#elif defined(LINUX) || defined(OSX) || defined(PLATFORM_BSD)
// After:
#elif defined(LINUX) || defined(OSX) || defined(PLATFORM_BSD) || defined(PSVITA)
```

---

## Build

### Prerequisites

- **WSL Ubuntu** (NOT Windows — waf has MSVC conflicts)
- **Linux vitasdk** at `/usr/local/vitasdk` (GCC 15.2.0)
- **Python 3** + waf build system

### Build Steps

```bash
export VITASDK=/usr/local/vitasdk
python3 waf configure --vita -T debug --use-sdl=1 --togles
python3 waf build --targets=hl2_launcher
```

### Deploy

Always copy **eboot.bin + hl2.vpk** to `ux0:app/HL2VITA01/`. Delete `ux0:data/shader_cache/HL2VITA01/` when deploying a new build to force shader recompilation.

---

## Dependencies

| Library | Notes |
|---------|-------|
| vitaGL | OpenGL→GXM translation, `custom_shaders.c` patched (GXP patching, shader cache, min_preamble) |
| SDL2 | Input, windowing |
| SceShaccCgExt | Shader compiler, needs `libshacccg.suprx` at `ur0:data/` |
| vitaShaRK | Runtime shader compiler |

---

## Repository Policy

**The repository will not be updated until the project reaches a playable state.** After that, the source will be published at https://github.com/yakuboff28/sourcevita-engine

Development continues in a private collaboration. Contributions and feedback are welcome via Issues.

---

*Built with [nillerusr/source-engine](https://github.com/nillerusr/source-engine) as base.*
