# SourceVita Engine

![SourceVita Engine Logo](Source-logo-bg.png)

Source Engine ported to **PS Vita** (ARM/VitaGL).

> *Source is a 3D game engine developed by Valve. It debuted as the successor to GoldSrc with Half-Life: Source in June 2004, followed by Counter-Strike: Source and Half-Life 2 later that year. Source does not have a concise version numbering scheme; instead, it was released in incremental versions.*

Source code is based on the TF2 2018 leak. **Do not use for commercial purposes.**

This project uses **waf** buildsystem. If you have waf-related questions look https://waf.io/book

---

## Done

- ✅ **Game boots on real PS Vita (FW 3.65)** — First known Source Engine execution on real Vita hardware (2026-07-19). `Present()` reaches frame 1-2, rendering pipeline active.
- ✅ **VELF segment table fix** — `fix_velf_align.py` patches RW LOAD p_offset alignment and expands VELF segment table from 0x754 bytes to full p_filesz. Fixes kernel crash where only `.init_array` was mapped while `.data`/`.bss`/`.got` remained unmapped.
- ✅ **No-PIC rebuild** — `scripts/waifulib/xcompile_vita.py` and `xcompile_vita_DEBUG.py` use `-fno-PIC -fno-PIE`. Eliminates GOT indirection for all directly compiled code. Prevents data abort at GOT base (0x81bd0a24) on FW 3.65 where VELF GOT relocation is broken.
- ✅ **Thread-Local Storage (TLS) fix** — `vitasdk_get_tls_data()` override returns `g_vita_tls_buffer` (1024-byte static buffer) instead of reading CP15 `c13` register (which returns 0 with `have_libc=0`). `__getreent()` override returns separate `g_vita_reent_buffer` to prevent `struct _reent` field writes from corrupting the pthread TLS linked list head.
- ✅ **BSP loading via direct sceIo I/O** — BSP files opened with `sceIoOpen`/`sceIoRead`/`sceIoClose` instead of `fopen`/`fread`/`fclose` or `OpenEx("GAME")`. Avoids VPK read path that crashes in `CPackedStoreReadCache::BCanSatisfyFromReadCacheInternal` due to TLS access. BSP loaded from `ux0:data/TheOrangeBox/hl2/maps/`. Verified working on both Vita3K and real HW.
- ✅ **SceLibc mspace allocator** — 192MB (configurable) heap via `sceKernelAllocMemBlock` + `mspace_create`. Real `free()` via `mspace_free` eliminates OOM that occurred after ~5 minutes with bump allocator. Covers ~170MB startup memory requirement.
- ✅ **Full startup/shutdown cycle** — OUTER → INNER → MOD → InitSystems → PreInit → InitSystems → Main → OnShutdown
- ✅ **Map loads and `SpawnServer` completes** — `d1_trainstation_01.bsp` fully loaded, collision lumps read, 86 static prop models unserialized, `SV_ActivateServer` returns OK, `Host_NewGame completed successfully`
- ✅ **SDL input** (`PumpMessages`, `CreateGameWindow`)
- ✅ **`app0:` filesystem base directory** (hardcoded for Vita)
- ✅ **SceLibc external module** (`have_libc=0`)
- ✅ **All GL function stubs** — no NULL function pointer calls
- ✅ **Shader API force-linked** (`shaderapidx9` fully linked via `vita_shaderlink.cpp`)
- ✅ **`g_VBAllocTracker` NULL guards** at all 17 call sites
- ✅ **`GLMContext` NULL guards** (all `m_ctx` methods safe)
- ✅ **`InterfaceReg` fallback** for `FindSystem()` when modules are statically linked
- ✅ **Freetype/font support** for `vguimatsurface`
- ✅ **Cross-compiled with GCC 15.2.0** (Linux → ARM Vita)

---

## Current Tasks

- ❌ **No visual output on real HW** — Game reaches `Present()` (frames 1-2 confirmed via log), but screen stays black. `vglSwapBuffers` called but GXM display buffer chain not producing visible frames. Need to debug vitaGL/SDL display init or configure GXM directly.
- ❌ **glLinkProgram crash** — `PC=0x0` in `ThreadProcConvert` inside shader translator. Suspected thread-creation issue in `VoidFnPtrLookup_GlMgr`. `glCompileShader` confirmed safe.
- ❌ **SetToneMappingScaleLinear crash** — WRITE access violation at offset `0x1E0` on first `BeginFrame()`. Harmless (Vita3K recovers), but needs fixing.
- ❌ **Sound system** — Untested, likely needs stubs or SDL audio for Vita.
- ❌ **Game UI** — `EngineVGui()->Init()`/`Connect()` blocked with `#ifndef PSVITA` (loads `GameUI.dll` on desktop).
- ❌ **Missing `libshacccg.suprx`** — Runtime shader compiler module not auto-deployed; must be copied to `ur0:/data/`.

---

## Known Crashes (All Fixed)

| Crash | Root Cause | Fix |
|-------|-----------|-----|
| Data abort at DFAR 0x81bd2a9c | VELF kernel maps only `.init_array` (0x754 bytes) instead of full RW | `fix_velf_align.py` expands segment table entries |
| Data abort at DFAR 0x81bd2a9c (GOT) | `-fPIC` code accesses GOT entries that kernel doesn't relocate | Rebuilt with `-fno-PIC -fno-PIE` |
| Data abort at DFAR 0x78 (pthread TLS) | `pte_osTlsGetValue` iterates linked list from `*g_vita_tls_buffer`; reent field writes corrupt list head | Separate `g_vita_reent_buffer` for `__getreent()` |
| SEGFAULT at 0x30024 (OOM) | Bump allocator `user_free` = no-op; 256MB fills up in 5 min | mspace allocator with real `mspace_free` |
| `St9bad_alloc` crash | SceLibc default heap too small for startup (~170MB needed) | mspace_create with 192MB block |
| Crash at 0x24 (NULL GLMContext) | `GLMContext::BindBufferToCtx` called with NULL `this` | NULL guard in `glmgr.cpp` |
| Access violation at 0x24 in model loading | Stale texture handle (`CUtlFixedLinkedList::IsValidIndex` returns false positive) | List-walk stale-handle verification |
| `Sys_Error: Out of memory` | 144MB mspace too small (~170MB needed at startup) | Increased to 192MB (now 256MB) |
| `Sys_Error: Can't load map` | `OpenEx("GAME")` uses VPK path that crashes in TLS code | Fallback to direct `sceIoOpen` |

---

## How to Build

### Prerequisites

- **Linux** with vitasdk at `/usr/local/vitasdk`
- **Python 3** + waf build system

### Build Steps

```bash
# 1. Configure (use distclean first if reconfiguring)
export VITASDK=/usr/local/vitasdk
python3 waf configure --vita -T debug --use-sdl=1 --togles

# 2. Build
python3 waf build --targets=hl2_launcher
```

Output: `build/launcher_main/eboot.bin`, `build/launcher_main/hl2.vpk`

### Post-Build VELF Patching

After build, `fix_velf_align.py` and `strip_rel_type25.py` are applied automatically by `wscript`:
- `fix_velf_align.py` — page-aligns RW LOAD p_offset, patches VELF segment table for full RW mapping
- `strip_rel_type25.py` — strips R_ARM_BASE_PREL (25) and R_ARM_GOT_BREL (26) SCE_RELA entries

### Deploy

```bash
cp build/launcher_main/eboot.bin /path/to/Vita3K/ux0/app/HL2VITA01/
cp build/launcher_main/hl2.vpk /path/to/Vita3K/ux0/app/HL2VITA01/
# Also copy hl2/ directory content if not already deployed
```

---

## Architecture Notes

### Thread-Local Storage (have_libc=0)

The Vita SDK's `have_libc=0` flag tells `vita-elf-create` that the binary links against SceLibc as an external module. This means SceLibc's `module_start` returns 0x0, which **skips TLS initialization**. Consequences:

- **CP15 c13 (TPIDRURW)** returns 0 on all threads → `vitasdk_get_tls_data()` returns NULL
- **`__getreent()`** → `__getreent_for_thread()` → `sceKernelGetTLSAddr(137)` crashes
- **pthread TLS** (`pte_osTlsGetValue/SetValue`) accesses TLS linked list through CP15

**Fix**: Override `vitasdk_get_tls_data()` to return a static 1024-byte buffer (`g_vita_tls_buffer`). Override `__getreent()` to return a **separate** static buffer (`g_vita_reent_buffer`) to prevent `struct _reent` field writes from corrupting the TLS linked list head at `*g_vita_tls_buffer`.

### VELF Relocation (FW 3.65)

The FW 3.65 kernel processes SCE_RELA entries by:
1. Determining target LOAD segment from addend range
2. Computing `actual_base + (addend - seg_vaddr)`

With `-fPIC`, GOT entries contain absolute addresses that need correct SCE_RELA processing. The kernel's segment size detection was broken (only `.init_array` mapped). `fix_velf_align.py` ensures the segment table entries cover the full `p_filesz`.

---

*Built with [nillerusr/source-engine](https://github.com/nillerusr/source-engine) as base.*
