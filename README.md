# SourceVita Engine

![SourceVita Engine Logo](Source-logo-bg.png)

Source Engine ported to **PS Vita** (ARM/vitaGL).

> *Source is a 3D game engine developed by Valve. It debuted as the successor to GoldSrc with Half-Life: Source in June 2004, followed by Counter-Strike: Source and Half-Life 2 later that year. Source does not have a concise version numbering scheme; instead, it was released in incremental versions.*

Source code is based on the TF2 2018 leak. **Do not use for commercial purposes.**

This project uses **waf** buildsystem. If you have waf-related questions look https://waf.io/book

---

## Current Status (2025-07-25)

**Engine boots and runs stably on real PS Vita FW 3.65.** BSP map `d1_trainstation_01` loads, heartbeat ticks at 240+ frames, no crashes. Rendering pipeline active but shaders fail to compile (vitaGL can't process Source Engine's `#version 130` GLSL), so screen shows color-cycling vitaGL overlay.

---

## Done

- ✅ **Stable boot on real PS Vita FW 3.65** — Full engine initialization, BSP map load, heartbeat running at 240+ frames. No crashes.
- ✅ **SceLibc mspace allocator** — 192MB heap via `sceKernelAllocMemBlock` + `mspace_create`. Real `free()` via `mspace_free` eliminates OOM. Fallback chain: 256→240→224→208→192MB.
- ✅ **Sort arena** — 16MB bump allocator carved from mspace for material sorting. Lazy-init, per-frame reset.
- ✅ **Memory reserve for map loading** — 32MB reserved before `HostState_NewGame`, freed after BSP load. Prevents OOM fragmentation.
- ✅ **Map loads and `SpawnServer` completes** — `d1_trainstation_01.bsp` loaded via `sceIoOpen` from `ux0:data/TheOrangeBox/hl2/maps/`, 86 static props unserialized, `Host_NewGame completed successfully`.
- ✅ **Full rendering pipeline active** — `materials->BeginFrame`, `V_RenderView`, `CL_TakeSnapshotAndSwap`, `materials->EndFrame` all run per frame. Color-cycling overlay via direct vitaGL draws on top.
- ✅ **vitaGL context created** — `vglInitExtended`, `SDL_GL_CreateContext`, `SDL_GL_MakeCurrent` all succeed. `CGLMProgram` objects created. Shader link NULL prog guards prevent crashes.
- ✅ **VELF segment table fix** — `fix_velf_align.py` page-aligns RW LOAD p_offset. Type-3 per-page entries tested but cause `C1-9649-8` (`SCE_KERNEL_ERROR_MODULEMGR_INVALID_REL_INFO`) on FW 3.65 — reverted.
- ✅ **No-PIC rebuild** — `-fno-PIC -fno-PIE` in `xcompile_vita.py`. Eliminates GOT indirection. `stripped=54` (vs 16637 with -fPIC).
- ✅ **Thread-Local Storage (TLS) fix** — `vitasdk_get_tls_data()` override with static buffer. Separate `__getreent()` buffer prevents corruption.
- ✅ **Full startup/shutdown cycle** — OUTER → INNER → MOD → Create → ConnectSystems → PreInit → InitSystems → Main → OnShutdown
- ✅ **SDL input** (`PumpMessages`, `CreateGameWindow`)
- ✅ **`app0:` filesystem base directory** (hardcoded for Vita)
- ✅ **SceLibc external module** (`have_libc=0`)
- ✅ **All GL function stubs** — no NULL function pointer calls
- ✅ **Shader API force-linked** (`shaderapidx9` via `vita_shaderlink.cpp`)
- ✅ **`g_VBAllocTracker` NULL guards** at all 17 call sites
- ✅ **`GLMContext` NULL guards** — all `m_ctx` methods safe (280+ crash sites eliminated)
- ✅ **`InterfaceReg` fallback** for `FindSystem()` when modules are statically linked
- ✅ **Freetype/font support** for `vguimatsurface`
- ✅ **vitaGL NULL prog guards** — `glLinkProgram` + 6 additional functions in `custom_shaders.c`
- ✅ **Cross-compiled with GCC 15.2.0** (Linux → ARM Vita)
- ✅ **Debug logging** to `ux0:data/hl2_vita.log` via `vita_log_write`

---

## Remaining Work

- **Shaders** — Source Engine GLSL (`#version 130`) incompatible with vitaGL's GLES-focused compiler. All geometry renders nothing. Need fallback GLES 2.0 shaders or GLSL translation layer.
- **Sound system** — Untested, likely needs SceAudio stubs or SDL audio for Vita.
- **Game UI** — `EngineVGui()->Init()`/`Connect()` blocked with `#ifndef PSVITA` (loads `GameUI.dll` on desktop).
- **Input** — SDL input path works but no gamepad mapping for Vita buttons.
- **Missing `libshacccg.suprx`** — Runtime shader compiler module not auto-deployed; must be copied to `ur0:/data/`.

---

## Known Issues

| Issue | Status | Details |
|-------|--------|---------|
| C1-9649-8 with type-3 VELF entries | Known | Kernel interprets entries outside LOOS+0 segment as malformed SCE_RELA. Reverted. |
| Shader compilation fails silently | Known | vitaGL POSTPONED mode lies about `GL_COMPILE_STATUS`. NULL prog guards prevent crash. |
| Screen shows color overlay only | Expected | `vita_screen_color()` draws after `EndFrame()` since no shaders compile for geometry. |

---

## How to Build

### Prerequisites

- **WSL Ubuntu** (NOT Windows — waf has MSVC conflicts)
- **Linux vitasdk** at `/usr/local/vitasdk` (GCC 15.2.0)
- **Python 3** + waf build system

### Build Steps

```bash
# 1. Configure (use distclean first if reconfiguring)
export VITASDK=/usr/local/vitasdk
python3 waf configure --vita -T debug --use-sdl=1 --togles

# 2. Verify -fno-PIC is active (MUST show -fno-PIC, NOT -fPIC)
grep "fPIC" build/c4che/_cache.py

# 3. Build
python3 waf build --targets=hl2_launcher
```

Output: `build/launcher_main/eboot.bin`, `build/launcher_main/hl2.vpk`

### ⚠️ Post-rsync Steps

After any `rsync` from HDD to WSL:
1. **Reconfigure**: `VITASDK=/usr/local/vitasdk python3 waf configure --vita -T debug --use-sdl=1 --togles`
2. **Recompile custom_shaders.o** (vitaGL NULL prog guards):
```bash
VITASDK=/usr/local/vitasdk arm-vita-eabi-gcc -c -O3 -ffast-math \
  -mtune=cortex-a9 -mfpu=neon -DHAVE_SHARK -DHAVE_SHARK_LOG \
  -I dependencies/vitaGL-master/source -I build/vita_gl_objs \
  -o build/vita_gl_objs/custom_shaders.o \
  dependencies/vitaGL-master/source/custom_shaders.c
```
3. **Rebuild**: `VITASDK=/usr/local/vitasdk python3 waf build --targets=hl2_launcher`
4. **Recompile custom_shaders.o again** (build may overwrite it)
5. **Relink** (incremental build detects missing .o)

### Deploy

```bash
# Always copy ALL THREE files to both paths:
cp build/launcher_main/eboot.bin build/launcher_main/param.sfo build/launcher_main/hl2.vpk \
  /path/to/Vita3K/ux0/app/HL2VITA01/
```

**⚠️ ALWAYS copy eboot.bin + param.sfo + hl2.vpk to Vita3K deploy path.**

### If waf lock persists after interrupted build

```bash
killall python3 2>/dev/null; rm -f .lock-waf*
```

---

## Architecture Notes

### Memory Layout

| Region | Size | Purpose |
|--------|------|---------|
| mspace heap | 192 MB | All malloc/free/new/delete via SceLibc mspace |
| Sort arena | 16 MB | Bump allocator for material sorting (lazy init from mspace) |
| BSS | ~14.4 MB | Global variables (zeroed by `constructor(0)` at startup) |
| Thread stack | 1 MB | Main launcher thread |

### Thread-Local Storage (have_libc=0)

The Vita SDK's `have_libc=0` flag tells `vita-elf-create` that the binary links against SceLibc as an external module. SceLibc's `module_start` returns 0x0, which **skips TLS initialization**.

**Fix**: Override `vitasdk_get_tls_data()` to return a static 1024-byte buffer. Separate `__getreent()` buffer prevents `struct _reent` field writes from corrupting TLS linked list.

### Rendering Pipeline

```
SCR_UpdateScreen (PSVITA path)
├── materials->BeginFrame()
├── EngineVGui()->Simulate()
├── ClientDLL_FrameStageNotify(FRAME_RENDER_START)
├── g_EngineRenderer->FrameBegin()
├── V_RenderView()           ← world/UI rendering (shaders fail, nothing drawn)
├── CL_TakeSnapshotAndSwap() ← presents frame
├── ClientDLL_FrameStageNotify(FRAME_RENDER_END)
├── g_EngineRenderer->FrameEnd()
├── materials->EndFrame()
└── vita_screen_color(r,g,b) ← color-cycling overlay (direct vitaGL)
```

### Build Pipeline

```
source → waf build → stripped ELF → vita-elf-create → VELF → fix_velf_align.py → vita-make-fself -c -na → eboot.bin → vita-pack-vpk → hl2.vpk
```

### Platform Guard Convention

All PSVITA guard changes follow:
```cpp
// Before:
#elif defined(LINUX) || defined(OSX) || defined(PLATFORM_BSD)
// After:
#elif defined(LINUX) || defined(OSX) || defined(PLATFORM_BSD) || defined(PSVITA)
```

---

## Dependencies

All pre-built and present in `dependencies/`:

| Library | Source | Notes |
|---------|--------|-------|
| vitaGL | `vitaGL-master/` | OpenGL→GXM translation, custom_shaders.c patched |
| SDL2 | `SDL-Vita-master/` | Input, windowing (GL context uses 0xDEADBEEF sentinel) |
| SceShaccCgExt | `SceShaccCg-main/` | Shader compiler, needs `libshacccg.suprx` at `ur0:/data/` |
| vitaShaRK | `vitaShaRK.tar.xz` | Runtime shader compiler |
| libvita2d | `packages-master/` | 2D rendering utilities |
| Freetype | `packages-master/freetype/` | Font rendering for vguimatsurface |

---

## Crash Fixes Log

| Crash | Root Cause | Fix |
|-------|-----------|-----|
| `C1-9649-8` INVALID_REL_INFO | Type-3 VELF entries outside LOOS+0 segment parsed as bad SCE_RELA | Reverted type-3 entries |
| Data abort DFAR 0x81bd2a9c | VELF kernel maps only `.init_array` (0x754 bytes) | `fix_velf_align.py` expands segment table |
| Data abort DFAR 0x81bd2a9c (GOT) | `-fPIC` GOT entries not relocated by kernel | Rebuilt with `-fno-PIC -fno-PIE` |
| Data abort DFAR 0x78 (pthread TLS) | reent field writes corrupt TLS linked list | Separate `__getreent()` buffer |
| SEGFAULT at 0x30024 (OOM) | Bump allocator `user_free` = no-op; 256MB fills in 5 min | mspace with real `mspace_free` |
| `St9bad_alloc` | SceLibc default heap too small | mspace_create with 192MB |
| NULL GLMContext crash | `BindBufferToCtx` with NULL `this` | NULL guard in `glmgr.cpp` |
| Stale texture handle | `CUtlFixedLinkedList::IsValidIndex` false positive | List-walk verification |
| `Sys_Error: Out of memory` | 144MB mspace too small | Increased to 192MB |
| `Sys_Error: Can't load map` | `OpenEx("GAME")` crashes in TLS code | Direct `sceIoOpen` fallback |
| Stack overflow SV_WriteVoiceCodec | Deep recursive call chain | `#ifndef PSVITA` guard |
| Shadow vertex cache crash | `CUtlLinkedList::RemoveAll` on NULL list | `SCR_UpdateScreen` Vita bypass |
| GenDebugFontTex at 0x24 | NULL pointer in debug font texture creation | `#ifndef PSVITA` guard |
| `glLinkProgram` NULL GXP | vitaGL POSTPONED mode defers compilation; NULL `prog` passed to `sceGxmProgramGetParameterCount` | NULL guard in `custom_shaders.c` |

---

## Testing

1. Copy `eboot.bin`, `param.sfo`, `hl2.vpk` to `ux0:app/HL2VITA01/`
2. Ensure game data at `ux0:data/TheOrangeBox/hl2/`
3. Ensure `libshacccg.suprx` at `ur0:data/libshacccg.suprx`
4. Launch from LiveArea
5. Check `ux0:data/hl2_vita.log` for engine progress

---

*Built with [nillerusr/source-engine](https://github.com/nillerusr/source-engine) as base.*
