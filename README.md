# SourceVita Engine

Source Engine ported to **PS Vita** (ARM/VitaGL).

> *Source is a 3D game engine developed by Valve. It debuted as the successor to GoldSrc with Half-Life: Source in June 2004, followed by Counter-Strike: Source and Half-Life 2 later that year. Source does not have a concise version numbering scheme; instead, it was released in incremental versions.*

Source code is based on the TF2 2018 leak. **Do not use for commercial purposes.**

This project uses **waf** buildsystem. If you have waf-related questions look https://waf.io/book

---

## Done

- ✅ Full startup/shutdown cycle passes (OUTER → INNER → MOD → InitSystems → Main → OnShutdown)
- ✅ Game boots, loads **d1_trainstation_01.bsp**, and enters `Host_RunFrame` main loop
- ✅ Collision BSP loading — all lumps (vertices, edges, faces, lighting, physics, etc.)
- ✅ Model loading — static props (86 models), `.mdl`/`.vvd`/`.dx90.vtx`/`.phy`
- ✅ `SpawnServer` / `SV_ActivateServer` / `Host_NewGame` complete without crash
- ✅ SDL input (`PumpMessages`, `CreateGameWindow`)
- ✅ `app0:` filesystem base directory (hardcoded for Vita3K)
- ✅ Bump allocator (256MB heap) with working `realloc`
- ✅ SceLibc external module (`have_libc=0`)
- ✅ All GL function stubs — no NULL function pointer calls
- ✅ Shader API force-linked (`shaderapidx9` fully linked)
- ✅ `g_VBAllocTracker` NULL guards at all 17 call sites
- ✅ `GLMContext` NULL guards (all `m_ctx` methods safe)
- ✅ `InterfaceReg` fallback for `FindSystem()`
- ✅ `DetermineDefaultMod()` returns `app0:/hl2` (absolute path)
- ✅ Freetype/font support for `vguimatsurface`
- ✅ Cross-compiled with **GCC 15.2.0** (Linux → ARM Vita)

---

## Current Tasks

- ❌ **glLinkProgram crashes** — `PC=0x0` in `ThreadProcConvert` inside shader translator. Suspected thread-creation issue in `VoidFnPtrLookup_GlMgr`. `glCompileShader` confirmed safe, `glLinkProgram` suspected.
- ❌ **Doubled `app0:` prefix** — paths resolved as `app0:/app0:/hl2/...` instead of `app0:/hl2/...`. Base dir + mod path concatenation bug.
- ❌ **SetToneMappingScaleLinear crash** — WRITE access violation at offset `0x1E0` on first `BeginFrame()`. Harmless (recovers), but needs fixing.
- ❌ **No visual output** — Game logic runs but rendering (vitaGL/TOGLES) not producing visible frames yet.
- ❌ **Sound system** — Untested, likely needs stubs or SDL audio for Vita.
- ❌ **Game UI** — `EngineVGui()->Init()`/`Connect()` blocked with `#ifndef PSVITA` (loads `GameUI.dll` on desktop).

---

## How to Build

### Prerequisites

- **WSL Ubuntu / Arch Linux** on Windows (vitasdk does not work with MSVC)
- **vitasdk** installed at `/usr/local/vitasdk` (GCC 15.2.0 toolchain)
- **Linux only** — no Windows-native build

### Build Steps

```bash
# 1. Install vitasdk (if not already)
#    Follow: https://vitasdk.org/

# 2. Sync source to WSL native filesystem (MUCH faster)
mkdir -p ~/srceng-vita
rsync -a /mnt/g/CAP/srceng-vita/sourcevita-engine-master/ ~/srceng-vita/

# 3. Configure
cd ~/srceng-vita
export VITASDK=/usr/local/vitasdk
python3 waf configure --vita -T debug --use-sdl=1 --togles

# 4. Build the launcher
python3 waf build --targets=hl2_launcher

# 5. Output files
ls -la build/launcher_main/
#   eboot.bin  (main executable)
#   hl2.vpk    (game archive, ~2.9MB)
#   param.sfo  (metadata)
```

### Deploy

Copy `eboot.bin`, `param.sfo`, and `hl2.vpk` to Vita3K:

```
C:\Users\<user>\AppData\Roaming\Vita3K\Vita3K\ux0\app\HL2VITA01\
```

You also need the game content (`hl2/gameinfo.txt`, maps, models, materials) in the same directory.

---

*Built with [nillerusr/source-engine](https://github.com/nillerusr/source-engine) as base.*
