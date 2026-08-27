#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <typeinfo>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/types.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/sysmodule.h>
#include <psp2/message_dialog.h>
#include <sys/reent.h>
#include <psp2/shacccg.h>


extern "C" int _write_r(struct _reent *reent, int fd, const char *ptr, int len) __attribute__((visibility("default")));
extern "C" int _write_r(struct _reent *reent, int fd, const char *ptr, int len)
{
	(void)reent;
	if (fd == 1 || fd == 2)
	{
		sceIoWrite(1, ptr, len);
	}
	return len;
}

extern "C" void vita_debug_print(const char *msg) { (void)msg; }

// Real-HW 2026-08-07: the old per-line open+write+fsync+close made EVERY log
// line a flash transaction. Boot spams thousands of [VITA_PATH] lines and each
// shader compile emits ~7 lines -> minutes (the "over an hour" the user saw)
// spent on fsync alone. Buffer now: one persistent fd, no per-line fsync,
// periodic sync every 64 lines so the tail is never more than ~64 lines stale
// on a hard crash. vita_log_flush() forces a sync at milestones / crash paths.
static SceUID _vita_log_fd = -1;
static unsigned _vita_log_lines = 0;

extern "C" void vita_log_flush(void) {
	if (_vita_log_fd >= 0)
		sceIoSyncByFd(_vita_log_fd, 0);
}

extern "C" void vita_log_write(const char *msg) {
	if (_vita_log_fd < 0) {
		_vita_log_fd = sceIoOpen("ux0:data/hl2_vita.log", SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND, 0777);
		if (_vita_log_fd < 0)
			return;
	}
	sceIoWrite(_vita_log_fd, msg, sceClibStrnlen(msg, 1024));
	sceIoWrite(_vita_log_fd, "\n", 1);
	if ((++_vita_log_lines % 64) == 0)
		sceIoSyncByFd(_vita_log_fd, 0);
}

// Microsecond process clock (processmgr.h). Used by Present-path diagnostics
// to see real frame cadence on real HW (a frame that "renders" thousands of
// DIPs shows up as a huge delta between two Present logs).
// NOTE (v17): this is PROCESS-WIDE CPU time — it aggregates across ALL threads.
// A huge delta between two gates could be the main thread spinning OR a rogue
// thread (the 1MB-stack thread created in main, the shark compiler thread, a
// GXM worker) burning a core while the main thread idles. Use vita_cpu_snap()
// to separate those cases.
extern "C" unsigned long long vita_now_us(void) {
	return (unsigned long long)sceKernelGetProcessTimeWide();
}

// v19: WALL time in microseconds (sceKernelGetSystemTimeWide, kernel boot
// clock). All existing vita_now_us() readings are PROCESS CPU time: a main
// thread that BLOCKS (sleep / GPU sync / mutex) contributes ~zero CPU delta
// even when the stall lasts hundreds of ms. Wall deltas are the only way to
// see "the window really took 550ms and only 165ms of it was CPU".
extern "C" unsigned long long vita_wall_us(void) {
	return (unsigned long long)sceKernelGetSystemTimeWide();
}

// ========== v17 per-thread / per-core CPU attribution ==========
// sceKernelGetProcessTimeWide() cannot tell "main thread busy" from "background
// thread busy". Vita userland threadmgr gives us the pieces to separate them:
//   - sceKernelGetThreadInfo(...).runClocks  -> main thread CPU cycles
//   - sceKernelGetSystemInfo().cpuInfo[i].idleClock -> per-core idle cycles
//   - sceKernelGetThreadRunStatus().cpuInfo[i].threadId -> which thread runs on
//     which core at the sample moment
// All three are userland-accessible on FW 3.65. Snapshot at a gate (every 300
// DIPs, every 30th Present), then vita_cpu_delta() logs how the CPU was spent
// between consecutive gates:
//   - proc+   : process-wide CPU delta (µs) — "someone spent this much CPU"
//   - main+   : main-thread runClocks delta (cycles) — "main thread spent this"
//   - main status (1=RUNNING 2=READY 8=WAITING) + waitType/waitId — is main
//     blocked, and on what?
//   - idleDelta[i] : per-core idle-clock delta — a core with ~0 idle delta was
//     ~100% busy for the window; multiple ~0 cores = multiple burning threads
//   - runTid[i]    : which thread was on core i at the sample moment
typedef struct vita_cpu_snap {
	unsigned long long wall_us;
	unsigned long long proc_us;
	unsigned long long main_clocks;
	unsigned int       main_status;
	unsigned int       main_wait_type;
	int                main_wait_id;
	unsigned long long idle_clocks[4];
	int                run_thread[4];
} vita_cpu_snap;

extern "C" void vita_cpu_snapshot(vita_cpu_snap *s) {
	memset(s, 0, sizeof(*s));
	s->wall_us = (unsigned long long)sceKernelGetSystemTimeWide();
	s->proc_us = (unsigned long long)sceKernelGetProcessTimeWide();
	{
		SceKernelThreadInfo ti;
		memset(&ti, 0, sizeof(ti));
		ti.size = sizeof(ti);
		if (sceKernelGetThreadInfo(sceKernelGetThreadId(), &ti) == 0) {
			s->main_clocks = ti.runClocks;
			s->main_status = ti.status;
			s->main_wait_type = ti.waitType;
			s->main_wait_id = ti.waitId;
		}
	}
	{
		SceKernelSystemInfo si;
		memset(&si, 0, sizeof(si));
		si.size = sizeof(si);
		if (sceKernelGetSystemInfo(&si) == 0) {
			for (int i = 0; i < 4; i++)
				s->idle_clocks[i] = si.cpuInfo[i].idleClock;
		}
	}
	{
		// REAL-HW v17 CRASH: vitasdk header declares sceKernelGetThreadRunStatus
		// as (SceUID thid, SceKernelThreadRunStatus *status) but the real userland
		// export (NID 0xC7FB5497) takes ONLY (SceKernelThreadRunStatus*). The struct
		// is CPU-global (cpuInfo[4] = which thread runs on each core) so no thid.
		// Passing a thid in R0 made the kernel dereference the thid as a pointer
		// (data abort, DFAR=0x400101a9 = the thread's own UID at Present frame 1).
		// Call it through a correctly-typed function pointer.
		typedef int (*vita_runstatus_fn)(SceKernelThreadRunStatus *status);
		static vita_runstatus_fn vita_runstatus = (vita_runstatus_fn)(void *)sceKernelGetThreadRunStatus;
		SceKernelThreadRunStatus rs;
		memset(&rs, 0, sizeof(rs));
		rs.size = sizeof(rs);
		if (vita_runstatus(&rs) == 0) {
			for (int i = 0; i < 4; i++)
				s->run_thread[i] = rs.cpuInfo[i].threadId;
		}
	}
}

extern "C" void vita_cpu_delta(const char *tag, const vita_cpu_snap *a, const vita_cpu_snap *b) {
	// wall+ is the REAL elapsed time between gates; proc+ is process-CPU.
	// wall >> proc + idle-sum => the window spent most time in kernel waits
	// (main blocked on GPU/mutex), NOT computing.
	char buf[360];
	sceClibSnprintf(buf, sizeof(buf),
		"[VITA_CPU] %s wall+%llu proc+%llu main+%llu (st=%u wait=%u/%d) idle+%llu/%llu/%llu/%llu runTid=%d/%d/%d/%d\n",
		tag, b->wall_us - a->wall_us, b->proc_us - a->proc_us, b->main_clocks - a->main_clocks,
		b->main_status, b->main_wait_type, b->main_wait_id,
		b->idle_clocks[0] - a->idle_clocks[0],
		b->idle_clocks[1] - a->idle_clocks[1],
		b->idle_clocks[2] - a->idle_clocks[2],
		b->idle_clocks[3] - a->idle_clocks[3],
		b->run_thread[0], b->run_thread[1], b->run_thread[2], b->run_thread[3]);
	vita_log_write(buf);
}

// v19: cache tid->name for every thread we catch on a core so the log shows
// WHO the core-3 background worker actually is (GXM worker? shark compiler?
// the 1MB-stack thread from main?). sceKernelGetThreadInfo(uid,&ti) is the
// same userland call the snapshot already uses (verified safe on real HW).
#define VITA_CPU_NAME_TABLE 16
extern "C" void vita_cpu_gate(int slot, const char *tag) {
	static vita_cpu_snap prev[2];
	static int have[2] = {0, 0};
	static int nname = 0;
	static int name_tid[VITA_CPU_NAME_TABLE];
	static char name_str[VITA_CPU_NAME_TABLE][32];
	if (slot < 0 || slot > 1)
		return;
	vita_cpu_snap cur;
	vita_cpu_snapshot(&cur);
	if (have[slot])
		vita_cpu_delta(tag, &prev[slot], &cur);
	prev[slot] = cur;
	have[slot] = 1;
	// Log any newly-observed thread ONCE, with which core it ran on.
	for (int i = 0; i < 4; i++) {
		int tid = cur.run_thread[i];
		if (tid <= 0) continue;
		int known = 0;
		for (int k = 0; k < nname; k++) if (name_tid[k] == tid) { known = 1; break; }
		if (known) continue;
		if (nname >= VITA_CPU_NAME_TABLE) return;
		SceKernelThreadInfo ti;
		memset(&ti, 0, sizeof(ti));
		ti.size = sizeof(ti);
		if (sceKernelGetThreadInfo(tid, &ti) == 0) {
			name_tid[nname] = tid;
			sceClibMemcpy(name_str[nname], ti.name, sizeof(ti.name));
			char buf[160];
			sceClibSnprintf(buf, sizeof(buf), "[VITA_CPU] thread tid=%d name=\"%s\" seen on core %d\n",
				tid, ti.name[0] ? ti.name : "?", i);
			vita_log_write(buf);
			nname++;
		}
	}
}

// v20 wait-state watchdog. v19 gates proved the main thread BLOCKS (runClocks
// ~0, all 4 cores idle) for 41s at a time and once for 105 minutes, but a gate
// only samples AFTER the block (st=1 RUNNING). This low-priority thread polls
// the main game thread's status every ~1s and logs every transition INTO and
// OUT OF WAITING with waitType/waitId + duration -> names the kernel object the
// main thread actually sleeps on (GXM sync? mutex? condvar? fsync?).
static SceUID g_watchdog_main_tid = -1;
static SceUID g_watchdog_thread = -1;

static int vita_watchdog_entry(SceSize args, void *argp)
{
	(void)args; (void)argp;
	unsigned long long prev_wall = (unsigned long long)sceKernelGetSystemTimeWide();
	unsigned int prev_status = 0;
	unsigned int prev_wait_type = 0;
	int prev_wait_id = 0;
	int logged = 0;
	unsigned long long wait_start_wall = 0;
	unsigned int wait_start_type = 0;
	int wait_start_id = 0;
	int waiting = 0;
	// keep the main thread live (a runaway poller must never block the game)
	sceKernelChangeThreadPriority(sceKernelGetThreadId(), 0x10000100 + 40);
	// v23: cap raised 24 -> 200 so the WD survives the 41s Present stalls and
	// still logs the main thread's waitType/waitId DURING them (v22 died at
	// event #24, long before the first slow frame).
	while (g_watchdog_main_tid > 0 && logged < 200)
	{
		sceKernelDelayThread(1000000); // 1s
		unsigned long long now = (unsigned long long)sceKernelGetSystemTimeWide();
		SceKernelThreadInfo ti;
		memset(&ti, 0, sizeof(ti));
		ti.size = sizeof(ti);
		if (sceKernelGetThreadInfo(g_watchdog_main_tid, &ti) != 0)
			continue;
		unsigned int st = ti.status;
		unsigned int wt = ti.waitType;
		int wid = ti.waitId;
		// SCE_THREAD_WAITING = 8
		int is_waiting = (st & 8) != 0;
		if (is_waiting && !waiting)
		{
			waiting = 1;
			wait_start_wall = now;
			wait_start_type = wt;
			wait_start_id = wid;
			char b[160];
			sceClibSnprintf(b, sizeof(b), "[VITA_WD] main WAITING start wall=%llu waitType=0x%x waitId=%d\n",
				now, wt, wid);
			vita_log_write(b);
			logged++;
		}
		else if (!is_waiting && waiting)
		{
			waiting = 0;
			unsigned long long dur = now - wait_start_wall;
			char b[160];
			sceClibSnprintf(b, sizeof(b), "[VITA_WD] main WAITING end dur=%lluus waitType=0x%x waitId=%d\n",
				dur, wait_start_type, wait_start_id);
			vita_log_write(b);
			logged++;
		}
		else if (is_waiting && waiting && (wt != prev_wait_type || wid != prev_wait_id))
		{
			char b[160];
			sceClibSnprintf(b, sizeof(b), "[VITA_WD] main WAIT-SWITCH waitType=0x%x waitId=%d\n", wt, wid);
			vita_log_write(b);
			logged++;
		}
		prev_wall = now;
		prev_status = st;
		prev_wait_type = wt;
		prev_wait_id = wid;
	}
	sceKernelExitThread(0);
	return 0;
}

extern "C" void vita_watchdog_start(SceUID main_tid)
{
	g_watchdog_main_tid = main_tid;
	char b[128];
	sceClibSnprintf(b, sizeof(b), "[VITA_WD] watchdog armed on tid=%d\n", (int)main_tid);
	vita_log_write(b);
	g_watchdog_thread = sceKernelCreateThread("vita_watchdog", vita_watchdog_entry,
		0x10000110, 0x2000, 0, 0, NULL);
	if (g_watchdog_thread >= 0)
		sceKernelStartThread(g_watchdog_thread, 0, NULL);
	else
	{
		sceClibSnprintf(b, sizeof(b), "[VITA_WD] create thread FAILED 0x%08x\n", (unsigned)g_watchdog_thread);
		vita_log_write(b);
	}
}

// Direct vitaGL functions (bypass engine's dxabstract no-ops)
extern "C" {
	void glClearColor(float r, float g, float b, float a);
	void glClear(unsigned int mask);
	void vglSwapBuffers(int has_commondialog);
	void glFinish(void);

	// GL 2.0 functions for test triangle
	void glViewport(int x, int y, int w, int h);
	unsigned int glCreateShader(unsigned int type);
	void glShaderSource(unsigned int shader, int count, const char **string, const int *length);
	void glCompileShader(unsigned int shader);
	unsigned int glCreateProgram(void);
	void glAttachShader(unsigned int program, unsigned int shader);
	void glLinkProgram(unsigned int program);
	void glUseProgram(unsigned int program);
	int glGetAttribLocation(unsigned int program, const char *name);
	int glGetUniformLocation(unsigned int program, const char *name);
	void glUniform1i(int location, int v);
	void glActiveTexture(unsigned int texture);
	void glBindTexture(unsigned int target, unsigned int texture);
	void glEnableVertexAttribArray(unsigned int index);
	void glDisableVertexAttribArray(unsigned int index);
	void glGenBuffers(int n, unsigned int *buffers);
	void glBindBuffer(unsigned int target, unsigned int buffer);
	void glBufferData(unsigned int target, long size, const void *data, unsigned int usage);
	void glVertexAttribPointer(unsigned int index, int size, unsigned int type, unsigned char normalized, int stride, const void *pointer);
	void glDrawArrays(unsigned int mode, int first, int count);
	void glDisable(unsigned int cap);
	void glEnable(unsigned int cap);
	void glDepthMask(unsigned char flag);
	void glGetProgramiv(unsigned int program, unsigned int pname, int *params);
	void glGetIntegerv(unsigned int pname, int *data);
	void glGetFloatv(unsigned int pname, float *data);
	int glIsEnabled(unsigned int cap);
	void glReadPixels(int x, int y, unsigned int width, unsigned int height, unsigned int format, unsigned int type, void *data);
	void glGenFramebuffers(int n, unsigned int *framebuffers);
	void glBindFramebuffer(unsigned int target, unsigned int framebuffer);
	void glFramebufferTexture2D(unsigned int target, unsigned int attachment, unsigned int textarget, unsigned int texture, int level);
	void *vglGetGxmTexture(unsigned int target); // returns SceGxmTexture* (control_words[4] at offset 0)
}

static int g_vgl_initialized = 0;

// Anti-fragmentation phase gate. Starts OFF so the whole boot path — VPK
// loading, CSearchPath/CUtlSymbolTableMT, map load, Host_Init — runs the
// byte-for-byte committed a0d7128c allocator (native realloc, 1-per-4 free
// drain, no dfq_reuse). It flips to 1 in CHostState::State_NewGame() AFTER
// Host_NewGame() succeeds (i.e. after mapload, right before SetState(HS_RUN))
// — exactly the frame-loop window where the committed build OOMs at frame
// ~900 from dlmalloc fragmentation. The 0x1f1 string-pool mapload crash proved
// the gate must NOT be earlier. g_vgl_initialized is NOT a valid boundary:
// vita_mark_vgl_ready() runs inside CSDLMgr::Init BEFORE
// CSourceAppSystemGroup::PreInit()/AddVPKFile, so the whole VPK init would
// otherwise run the untested runtime path.
static int g_antifrag_active = 0;

// v4 park-at-move counter: how many reallocs took the malloc+copy+park path
// (i.e. dlmalloc would have moved the buffer). Exposed to the heartbeat log so
// real-HW runs show the DFQ park source at a glance.
static size_t g_realloc_move_parks = 0;
extern "C" size_t vita_realloc_move_parks(void) { return g_realloc_move_parks; }

extern "C" void vita_enable_antifrag(void) {
	if (g_antifrag_active) return;
	g_antifrag_active = 1;
	char buf[128];
	sceClibSnprintf(buf, sizeof(buf), "[VITA] antifrag ENABLED after map load\n");
	sceClibPrintf("%s", buf);
	vita_log_write(buf);
}

extern "C" int vita_is_vgl_ready(void) { return g_vgl_initialized; }

extern "C" void vita_onscreen_log(const char *msg);

extern "C" void vita_mark_vgl_ready(void) {
	g_vgl_initialized = 1;
	vita_onscreen_log("HL2 Vita - Heap OK");
}

extern "C" void vita_onscreen_log(const char *msg) {
	vita_log_write(msg);
}

extern "C" void vita_screen_color(float r, float g, float b) {
	if (!g_vgl_initialized) {
		vita_log_write("[VITA] vita_screen_color: NOT initialized, skipping\n");
		return;
	}
	vita_log_write("[VITA] vita_screen_color: clearing...\n");
	glClearColor(r, g, b, 1.0f);
	glClear(0x4000);
	vita_log_write("[VITA] vita_screen_color: glFinish...\n");
	glFinish();
	vita_log_write("[VITA] vita_screen_color: vglSwapBuffers...\n");
	vglSwapBuffers(0);
	vita_log_write("[VITA] vita_screen_color: done\n");
}

extern "C" void vita_test_triangle(void) {
}

// Fullscreen textured quad via GLSL + VBO. Immediate-mode glBegin/glVertex3f
// (used by ShowPixels on other platforms) crashes on real Vita because
// vitaGL's legacy_pool_ptr is NULL (the immediate-mode pool is never
// allocated for our pool config). GLSL shaders + VBOs are the proven path.

// v24 parity-hunt externs: read all three display color surfaces directly
// (post-glReadPixels the GPU is fully flushed, so these are final) to decide
// whether buffers 0/1 truly lack the quad's output, or the single-buffer
// glReadPixels was sampling the wrong thing. gxm.c exports these C globals.
extern "C" {
	extern unsigned int gxm_back_buffer_index;
	extern uint8_t gxm_display_buffer_count;
	extern void *gxm_color_surfaces_addr[];
}

// v30: world-FBO depth buffer snapshot (exported by gxm.c's rt= probe). By
// quad time active_write_fb is NULL (the blit bound the display), so gxm.c
// saves the world FBO's depth surface pointer + size at every FBO scene_reset.
extern "C" {
	extern void *vita_world_fbo_depth;
	extern int vita_world_fbo_w;
	extern int vita_world_fbo_h;
}

extern "C" void vita_draw_fullscreen_quad(unsigned int tex) {
	// v26: PRE-QUAD read of every display surface (raw memcpy, same linear
	// A8B8G8R8 960x544 layout as the post block). This runs BEFORE the quad
	// draws, so it tells us whether buf2's 00B3FF already existed this call
	// (world rendered into display surface 2 directly / stale from a prior
	// call) or is written by THIS quad. The v25 post-quad read alone could
	// not separate "quad writes lost for 0/1" from "source tex black on 0/1".
	// Sampled without any glReadPixels so it does not force a scene_reset and
	// disturb the display path (raw memcpy only, no GPU flush).
	static int pre_calls = 0;
	pre_calls++;
	if (pre_calls <= 10 || (pre_calls % 1000) == 0)
	{
		for (unsigned int i = 0; i < gxm_display_buffer_count; i++) {
			const unsigned char *p = (const unsigned char *)gxm_color_surfaces_addr[i] + 271 * 960 * 4 + 480 * 4;
			char b[160];
			sceClibSnprintf(b, sizeof(b), "[VITA_QUAD] pre buf%u=%02X%02X%02X%s\n",
				i, p[0], p[1], p[2], (i == gxm_back_buffer_index) ? " <-back" : "");
			vita_log_write(b);
		}

		// v27: GL state dump at quad entry — BEFORE this function mutates
		// anything (the draw body below disables depth test, sets viewport,
		// binds program/tex). Tests the "stale engine GL state clips/blends the
		// quad away" hypothesis: scissor test left ENABLED with a small region
		// (scene_reset only applies the scissor region when scissor_test_state
		// is set, so a stale enabled scissor would kill the fullscreen blit),
		// blend on, wrong viewport, color-write mask, etc. All queries are
		// implemented in get_info.c (verified).
		{
			int vp[4] = {0, 0, 0, 0}, sb[4] = {0, 0, 0, 0};
			int srcRGB = 0, dstRGB = 0, srcA = 0, dstA = 0, eqRGB = 0, eqA = 0;
			int cm[4] = {0, 0, 0, 0}, fbo = 0, prog = 0, tbind = 0;
			int ff = 0, cmode = 0;
			float cc[4] = {0, 0, 0, 0};
			int bl = glIsEnabled(0x0BE2); // GL_BLEND
			int sc = glIsEnabled(0x0C11); // GL_SCISSOR_TEST
			int cf = glIsEnabled(0x0B44); // GL_CULL_FACE
			int df = glIsEnabled(0x0B71); // GL_DEPTH_TEST
			int st = glIsEnabled(0x0B90); // GL_STENCIL_TEST
			glGetIntegerv(0x0BA2, vp); // GL_VIEWPORT
			glGetIntegerv(0x0C10, sb); // GL_SCISSOR_BOX
			glGetIntegerv(0x80C9, &srcRGB); // GL_BLEND_SRC_RGB
			glGetIntegerv(0x80C8, &dstRGB); // GL_BLEND_DST_RGB
			glGetIntegerv(0x80CB, &srcA);   // GL_BLEND_SRC_ALPHA
			glGetIntegerv(0x80CA, &dstA);   // GL_BLEND_DST_ALPHA
			glGetIntegerv(0x8009, &eqRGB);  // GL_BLEND_EQUATION_RGB
			glGetIntegerv(0x883D, &eqA);    // GL_BLEND_EQUATION_ALPHA
			glGetIntegerv(0x0C23, cm);      // GL_COLOR_WRITEMASK
			glGetIntegerv(0x8CA6, &fbo);    // GL_FRAMEBUFFER_BINDING
			glGetIntegerv(0x8B8D, &prog);   // GL_CURRENT_PROGRAM
			glGetIntegerv(0x0D0B, &tbind);  // GL_TEXTURE_BINDING_2D
			glGetIntegerv(0x0B46, &ff);     // GL_FRONT_FACE
			glGetIntegerv(0x0B45, &cmode);  // GL_CULL_FACE_MODE
			glGetFloatv(0x0C22, cc);        // GL_COLOR_CLEAR_VALUE
			char s[384];
			sceClibSnprintf(s, sizeof(s),
				"[VITA_QUAD] state fbo=%d prog=%u tex2d=%u blend=%d scissor=%d cull=%d depth=%d stencil=%d "
				"vp=%d,%d,%d,%d sb=%d,%d,%d,%d ff=0x%04X cmode=0x%04X srcRGB=0x%04X dstRGB=0x%04X srcA=0x%04X dstA=0x%04X "
				"eqRGB=0x%04X eqA=0x%04X cmask=%d%d%d%d cc=%d.%02u,%d.%02u,%d.%02u,%d.%02u\n",
				fbo, prog, tbind, bl, sc, cf, df, st,
				vp[0], vp[1], vp[2], vp[3], sb[0], sb[1], sb[2], sb[3],
				ff, cmode,
				srcRGB, dstRGB, srcA, dstA, eqRGB, eqA,
				cm[0], cm[1], cm[2], cm[3],
				(int)cc[0], (unsigned)((cc[0] - (int)cc[0]) * 100),
				(int)cc[1], (unsigned)((cc[1] - (int)cc[1]) * 100),
				(int)cc[2], (unsigned)((cc[2] - (int)cc[2]) * 100),
				(int)cc[3], (unsigned)((cc[3] - (int)cc[3]) * 100));
			vita_log_write(s);

			// v27: ONE-SHOT red test at quad call #1. Does ANY GPU draw land on
			// the display surfaces? glClear goes through the exact same
			// scene_reset -> BeginScene(display backbuf) -> sceGxmDraw path as
			// the quad. If the post-clear center reads RED -> display writes
			// work, and the quad's custom-shader path (or its source texture)
			// is the broken half. If it stays blue/black -> the display
			// BeginScene writes nowhere (queue/EndScene/viewport/scissor).
			// The glReadPixels forces scene_reset + sceGxmFinish (display path:
			// in_use == active_read_fb == NULL) so the red clear is FINAL in the
			// surface before the raw memcpy below samples it. The re-armed
			// scene stays active, so the quad later this call draws into the
			// display again — the existing post-quad `center=` line then reads
			// the quad's OWN output over the red (000000 = quad drew opaque
			// black over red; FF0000 = quad drew nothing). Collateral: this
			// frame's quad becomes a plain display draw (no scene_begin of its
			// own) — acceptable, one red frame.
			if (pre_calls == 1)
			{
				glBindFramebuffer(0x8D40, 0); // GL_FRAMEBUFFER, force display path
				glClearColor(1.0f, 0.0f, 0.0f, 1.0f);
				glClear(0x4000); // GL_COLOR_BUFFER_BIT
				unsigned char rpx[4] = {0, 0, 0, 0};
				glReadPixels(480, 272, 1, 1, 0x1908, 0x1401, rpx); // center, RGBA/UBYTE
				const unsigned char *rbp = (const unsigned char *)gxm_color_surfaces_addr[gxm_back_buffer_index] + 271 * 960 * 4 + 480 * 4;
				char r[256];
				sceClibSnprintf(r, sizeof(r), "[VITA_RED] read=%02X%02X%02X memcpy=%02X%02X%02X back=%u fbo_was=%d\n",
					rpx[0], rpx[1], rpx[2], rbp[0], rbp[1], rbp[2], gxm_back_buffer_index, fbo);
				vita_log_write(r);
				glClearColor(cc[0], cc[1], cc[2], cc[3]); // restore engine clear color
			}
		}
	}

	static unsigned int quad_prog = 0;
	static unsigned int quad_vbo = 0;
	static int loc_pos = -1;
	static int loc_uv = -1;
	static int loc_tex = -1;
	if (!quad_prog) {
		const char *vs =
			"attribute vec4 a_pos;\n"
			"attribute vec2 a_uv;\n"
			"varying vec2 v_uv;\n"
			"void main() { v_uv = a_uv; gl_Position = a_pos; }\n";
		const char *ps =
			"precision mediump float;\n"
			"varying vec2 v_uv;\n"
			"uniform sampler2D u_tex;\n"
			"void main() { gl_FragColor = texture2D(u_tex, v_uv); }\n"; // v29: texture restored (cull mapping now fixed)

		unsigned int vsid = glCreateShader(0x8B31);
		glShaderSource(vsid, 1, &vs, 0);
		glCompileShader(vsid);
		unsigned int psid = glCreateShader(0x8B30);
		glShaderSource(psid, 1, &ps, 0);
		glCompileShader(psid);

		quad_prog = glCreateProgram();
		glAttachShader(quad_prog, vsid);
		glAttachShader(quad_prog, psid);
		glLinkProgram(quad_prog);

		loc_pos = glGetAttribLocation(quad_prog, "a_pos");
		loc_uv = glGetAttribLocation(quad_prog, "a_uv");
		loc_tex = glGetUniformLocation(quad_prog, "u_tex");

		// 4 verts (pos.xy + uv.xy interleaved)
		float verts[] = {
			-1.0f, -1.0f, 0.0f, 0.0f,
			 1.0f, -1.0f, 1.0f, 0.0f,
			 1.0f,  1.0f, 1.0f, 1.0f,
			-1.0f,  1.0f, 0.0f, 1.0f,
		};
		glGenBuffers(1, &quad_vbo);
		glBindBuffer(0x8892, quad_vbo);
		glBufferData(0x8892, sizeof(verts), verts, 0x88E4);
	}

	// v21: per-call WALL-time breakdown of the quad draw body. vita_now_us()
	// is process-CPU and reads ~0 while the main thread is blocked; the 41s
	// Present stalls are kernel waits, so only vita_wall_us() deltas can place
	// them. Segments: pre (state setup -> after glBindTexture), bind (texture
	// bind -> after program bind), prog (program bind -> after vertex setup),
	// draw (glDrawArrays alone), post (cleanup).
	unsigned long long _t_entry = vita_wall_us();
	int cull_save = glIsEnabled(0x0B44); // GL_CULL_FACE (v28: save engine state)
	glDisable(0x0B71); // GL_DEPTH_TEST
	glDepthMask(0);
	glViewport(0, 0, 960, 544);
	glActiveTexture(0x84C0); // GL_TEXTURE0
	glBindTexture(0x0DE1, tex); // GL_TEXTURE_2D
	// v157: Log FBO texture GXM format details on first few calls
	{
		static int _v157_tex_fmt = 0;
		if (_v157_tex_fmt < 4) {
			_v157_tex_fmt++;
			void *gt = vglGetGxmTexture(0x0DE1);
			if (gt) {
				unsigned int w0 = ((unsigned int *)gt)[0];
				unsigned int w1 = ((unsigned int *)gt)[1];
				unsigned int w2 = ((unsigned int *)gt)[2];
				unsigned int w3 = ((unsigned int *)gt)[3];
				int is_linear = (w1 >> 29) & 1;
				int fmt = (w1 & 0x1F000000) | (w0 & 0x80000000) | ((w3 >> 16) & 0x7000);
				char _tb[256];
				sceClibSnprintf(_tb, sizeof(_tb),
					"[V157_TEX] FBO tex fmt=0x%08X linear=%d w0=0x%08X w1=0x%08X w2=0x%08X w3=0x%08X display_fmt=0x%08X\n",
					fmt, is_linear, w0, w1, w2, w3,
					0x0C000000); // display format constant
				vita_log_write(_tb);
			}
		}
	}
	unsigned long long _t_tex = vita_wall_us();
	glUseProgram(quad_prog);
	glUniform1i(loc_tex, 0);
	unsigned long long _t_prog = vita_wall_us();
	glBindBuffer(0x8892, quad_vbo);
	glEnableVertexAttribArray(loc_pos);
	glEnableVertexAttribArray(loc_uv);
	glVertexAttribPointer(loc_pos, 2, 0x1406, 0, 16, 0);
	glVertexAttribPointer(loc_uv, 2, 0x1406, 0, 16, (const void *)8);
	unsigned long long _t_setup = vita_wall_us();
	glDisable(0x0B44); // GL_CULL_FACE (v28: a fullscreen blit must never be culled)
	glDrawArrays(0x0005, 0, 4); // GL_TRIANGLE_FAN
	unsigned long long _t_draw = vita_wall_us();
	glDisableVertexAttribArray(loc_pos);
	glDisableVertexAttribArray(loc_uv);
	glBindTexture(0x0DE1, 0);
	glUseProgram(0);
	if (cull_save) glEnable(0x0B44); // restore engine cull state
	unsigned long long _t_clean = vita_wall_us();

	// v14 diagnostic (real-HW black-screen hunt): prove the quad actually
	// runs, report the source tex id and the quad program's link status
	// (POSTPONED mode: GL_LINK_STATUS reflects the real GXP link), and read
	// back the center pixel of the backbuffer so we can see what vglSwapBuffers
	// is about to display (blue clear? black? actual world pixels?).
	static int quad_calls = 0;
	quad_calls++;
	if (quad_calls == 1)
	{
		int lk = 0;
		glGetProgramiv(quad_prog, 0x8B82, &lk); // GL_LINK_STATUS
		int fbo = 0;
		glGetIntegerv(0x8CA6, &fbo); // GL_FRAMEBUFFER_BINDING
		char b[160];
		sceClibSnprintf(b, sizeof(b), "[VITA_QUAD] init prog=%u link=%s fbo=%d locs pos=%d uv=%d tex=%d t=%lluus\n",
			quad_prog, (lk == 1) ? "OK" : "FAIL", fbo, loc_pos, loc_uv, loc_tex, vita_now_us());
		vita_log_write(b);
	}
	// v21: log EVERY quad call's wall breakdown (one real blit per Present,
	// ~40s apart on the stall frames -> ~60 lines/run, not a flood).
	{
		char b[256];
		sceClibSnprintf(b, sizeof(b),
			"[VITA_QUAD] call=%d tex=%u pre=%llu bind=%llu prog=%llu draw=%llu post=%llu\n",
			quad_calls, tex,
			_t_tex - _t_entry, _t_prog - _t_tex, _t_setup - _t_prog,
			_t_draw - _t_setup, _t_clean - _t_draw);
		vita_log_write(b);
	}
	if (quad_calls <= 10 || (quad_calls % 1000) == 0)
	{
		unsigned char px[4] = {0, 0, 0, 0};
		glReadPixels(480, 272, 1, 1, 0x1908, 0x1401, px); // center, RGBA/UBYTE
		// v24 parity hunt: the glReadPixels above forced scene_reset +
		// sceGxmFinish (display path, in_use==active_read_fb==NULL) so ALL GPU
		// work is now complete — tex=1 final, all 3 display surfaces final.
		// Read them all + the source texture to separate "quad fails to write
		// buf 0/1" from "source tex is black on 0/1 frames" from "readback
		// sampled a stale/wrong surface".
		char b[512];
		sceClibSnprintf(b, sizeof(b), "[VITA_QUAD] center=%02X%02X%02X back=%u\n",
			px[0], px[1], px[2], gxm_back_buffer_index);
		vita_log_write(b);

		// (1) source texture (tex=1 = the world render target) via readback FBO.
		// glFramebufferTexture2D + glReadPixels on a texture-backed FBO is the
		// engine's proven glGetTexImage substitute (cglmtex.cpp:1170).
		{
			static unsigned int _rb = 0;
			if (!_rb) glGenFramebuffers(1, &_rb);
			glBindFramebuffer(0x8D40 /*GL_FRAMEBUFFER*/, _rb);
			glFramebufferTexture2D(0x8D40, 0x8CE0 /*GL_COLOR_ATTACHMENT0*/, 0x0DE1 /*GL_TEXTURE_2D*/, tex, 0);
			glReadPixels(480, 272, 1, 1, 0x1908, 0x1401, px);
			glBindFramebuffer(0x8D40, 0);
			sceClibSnprintf(b, sizeof(b), "[VITA_QUAD] tex1=%02X%02X%02X\n", px[0], px[1], px[2]);
			vita_log_write(b);
		}

		// (1b) v26: tex=1 REAL geometry + backing-memory scan + alias test.
		// The v25 tex1 probe read a FIXED pixel (480,272) assuming 960x544
		// linear RGBA — but tex=1's actual size/format is UNKNOWN, so that
		// read could be out-of-bounds / wrong row / wrong bpp -> spurious
		// 000000. v26 reads the SceGxmTexture control words via the exported
		// vglGetGxmTexture (texture must be bound to a TMU) for real w/h/format/
		// data ptr, scans the WHOLE backing memory for the first non-zero byte
		// (layout-independent: tiled or linear, any nonzero byte proves it is
		// not black), and tests whether tex=1's data pointer ALIASES one of
		// the display color surfaces (FBO/render-target aliasing theory).
		{
			glActiveTexture(0x84C0); // GL_TEXTURE0
			glBindTexture(0x0DE1, tex); // GL_TEXTURE_2D
			// SceGxmTexture layout: uint32_t control_words[4] (gxm_utils.h:55)
			struct _v26_tex { uint32_t control_words[4]; };
			struct _v26_tex *gt = (struct _v26_tex *)vglGetGxmTexture(0x0DE1);
			glBindTexture(0x0DE1, 0);

			uint32_t tw = 0, th = 0, tfmt = 0;
			uint32_t tdata = 0;
			if (gt) {
				uint32_t word1 = gt->control_words[1];
				if (word1 & 0xA0000000) { // linear / swizzled
					tw = ((word1 >> 12) & 0xFFF) + 1;
					th = (word1 & 0xFFF) + 1;
				} else { // power-of-two
					tw = 1 << ((word1 >> 16) & 0xF);
					th = 1 << (word1 & 0xF);
				}
				tfmt = (word1 & 0x1F000000) | (gt->control_words[0] & 0x80000000) |
				       ((gt->control_words[3] >> 16) & 0x7000);
				tdata = gt->control_words[2] & 0xFFFFFFFC;
			}
			sceClibSnprintf(b, sizeof(b), "[VITA_QUAD] texgeo w=%u h=%u fmt=0x%08X data=%p cw1=0x%08X\n",
				tw, th, tfmt, (void *)tdata, gt ? gt->control_words[1] : 0);
			vita_log_write(b);

			// Scan the whole backing memory for the first non-zero byte.
			// Cap scan at the largest plausible size (960x544x4 = ~2MB).
			unsigned long first_nonzero = 0;
			if (tdata && tw && th) {
				size_t scan = (size_t)tw * (size_t)th * 4;
				if (scan > 3 * 1024 * 1024) scan = 3 * 1024 * 1024;
				const unsigned char *q = (const unsigned char *)tdata;
				unsigned long nz = 0;
				for (unsigned long o = 0; o < scan; o++) {
					if (q[o] != 0) { nz = o; break; }
				}
				first_nonzero = nz;
				unsigned int va = 0, vb = 0, vc = 0, vd = 0;
				if (nz + 0 < scan) va = q[nz + 0];
				if (nz + 1 < scan) vb = q[nz + 1];
				if (nz + 2 < scan) vc = q[nz + 2];
				if (nz + 3 < scan) vd = q[nz + 3];
				sceClibSnprintf(b, sizeof(b), "[VITA_QUAD] texscan off=%lu val=%02X %02X %02X %02X\n",
					nz, va, vb, vc, vd);
				vita_log_write(b);

				// v27: FULL pixel scan — the v26 first-nonzero scan could NOT tell
				// "tex is genuinely black" from "tex is black at the start". Walk
				// ALL pixels (640x480 = 307k, gated calls only) and count:
				//   allzero  = pixel fully 0x00000000 (transparent black)
				//   opaque0  = bytes {0,0,0,FF} (opaque black — RGB black, alpha FF)
				//   nonblack = >=2 nonzero bytes (definitely has color content,
				//               robust to RGBA/ABGR byte order)
				//   sky      = bytes sorted == {0, ~0xB3, 0xFF, 0xFF} or
				//               {0, 0, ~0xB3, 0xFF} — the 00B3FF sky color in
				//               EITHER memory order, alpha either way.
				// Plus a 5x3 raw-byte grid so the actual byte order is visible.
				unsigned int allzero = 0, opaque0 = 0, nonblack = 0, sky = 0;
				unsigned long px = scan / 4;
				unsigned long first_nb = 0;
				for (unsigned long p = 0; p < px; p++) {
					const unsigned char *c = q + p * 4;
					unsigned int nzn = (c[0] != 0) + (c[1] != 0) + (c[2] != 0) + (c[3] != 0);
					if (nzn == 0) { allzero++; continue; }
					if (nzn == 1 && (c[0] == 0xFF || c[3] == 0xFF)) { opaque0++; continue; }
					if (nzn >= 2) {
						nonblack++;
						if (!first_nb) first_nb = p;
						unsigned int s[4] = {c[0], c[1], c[2], c[3]};
						for (int i = 1; i < 4; i++) { // insertion sort, 4 elems
							unsigned int v = s[i]; int j = i - 1;
							while (j >= 0 && s[j] > v) { s[j + 1] = s[j]; j--; }
							s[j + 1] = v;
						}
						if ((s[0] == 0 && s[1] >= 0xB2 && s[1] <= 0xB4 && s[2] == 0xFF && s[3] == 0xFF) ||
						    (s[0] == 0 && s[1] == 0 && s[2] >= 0xB2 && s[2] <= 0xB4 && s[3] == 0xFF))
							sky++;
					}
				}
				sceClibSnprintf(b, sizeof(b), "[VITA_QUAD] texscan2 px=%lu nonblack=%u sky=%u opaque0=%u allzero=%u first_nb=%lu\n",
					px, nonblack, sky, opaque0, allzero, first_nb);
				vita_log_write(b);

				// 5x3 raw grid: x in {0,w/4,w/2,3w/4,w-1}, y in {0,h/2,h-1}.
				// One line per row, pixels as raw 4 bytes (8 hex digits).
				for (int gy = 0; gy < 3; gy++) {
					unsigned long yy = (gy == 0) ? 0 : (gy == 1) ? (th / 2) : (th - 1);
					if (yy >= th) continue;
					char g[160];
					char *gp = g;
					gp += sceClibSnprintf(gp, 160 - (size_t)(gp - g), "[VITA_QUAD] texgrid y=%lu: ", yy);
					for (int gx = 0; gx < 5; gx++) {
						unsigned long xx = (gx == 0) ? 0 : (gx == 1) ? (tw / 4) : (gx == 2) ? (tw / 2) : (gx == 3) ? ((tw * 3) / 4) : (tw - 1);
						if (xx >= tw) { gp += sceClibSnprintf(gp, 160 - (size_t)(gp - g), "---------- "); continue; }
						const unsigned char *pp = q + (yy * tw + xx) * 4;
						gp += sceClibSnprintf(gp, 160 - (size_t)(gp - g), "%02X%02X%02X%02X ", pp[0], pp[1], pp[2], pp[3]);
					}
					vita_log_write(g);
				}
			} else {
				sceClibSnprintf(b, sizeof(b), "[VITA_QUAD] texscan n/a (data=%p w=%u h=%u)\n",
					(void *)tdata, tw, th);
				vita_log_write(b);
			}

			// Alias test: does tex=1's data ptr equal a display surface addr?
			sceClibSnprintf(b, sizeof(b), "[VITA_QUAD] alias tex=%p sf0=%p sf1=%p sf2=%p%s%s%s\n",
				(void *)tdata,
				gxm_color_surfaces_addr[0], gxm_color_surfaces_addr[1], gxm_color_surfaces_addr[2],
				(tdata == (uint32_t)gxm_color_surfaces_addr[0]) ? " ==SF0" : "",
				(tdata == (uint32_t)gxm_color_surfaces_addr[1]) ? " ==SF1" : "",
				(tdata == (uint32_t)gxm_color_surfaces_addr[2]) ? " ==SF2" : "");
			vita_log_write(b);

			// v30: world-FBO DEPTH buffer scan. FBO depth is DF32M = one 32-bit
			// float per pixel, linear (no tiling), no stencil. Counts dwords:
			//   zero = 0x00000000 (0.0 = near / never cleared / never written)
			//   far  = 0x3F800000 (1.0 = far, i.e. cleared-to-far but unwritten)
			//   mix  = anything else (real geometry wrote depth)
			// plus the first non-zero dword offset + values. DECISIVE test for
			// the empty world FBO: all-zero depth + dt=1 (depth test ON, see
			// [VITA_GD] FBOstate) => every world fragment fails against 0.0
			// and the FBO stays black — while the display (cleared each frame)
			// lets the boot overlay + leaky triangles pass.
			{
				if (vita_world_fbo_depth && vita_world_fbo_w > 0 && vita_world_fbo_h > 0) {
					unsigned long dp = (unsigned long)vita_world_fbo_w * (unsigned long)vita_world_fbo_h;
					if (dp > (3 * 1024 * 1024) / 4) dp = (3 * 1024 * 1024) / 4;
					const unsigned char *q = (const unsigned char *)vita_world_fbo_depth;
					unsigned long zero = 0, far = 0, mix = 0, firstnb = 0;
					unsigned int v0 = 0, vc = 0;
					for (unsigned long o = 0; o < dp; o++) {
						unsigned int v;
						memcpy(&v, q + o * 4, 4);
						if (v == 0x00000000) zero++;
						else if (v == 0x3F800000) far++;
						else { mix++; if (!firstnb) { firstnb = o; v0 = v; } }
					}
					memcpy(&vc, q + (dp / 2) * 4, 4);
					sceClibSnprintf(b, sizeof(b),
						"[VITA_QUAD] depthscan w=%d h=%d zero=%lu far=%lu mix=%lu firstnb=%lu v0=0x%08X vmid=0x%08X\n",
						vita_world_fbo_w, vita_world_fbo_h, zero, far, mix, firstnb, v0, vc);
				} else {
					sceClibSnprintf(b, sizeof(b),
						"[VITA_QUAD] depthscan n/a (data=%p w=%d h=%d)\n",
						vita_world_fbo_depth, vita_world_fbo_w, vita_world_fbo_h);
				}
				vita_log_write(b);
			}
		}

		// (2) every display color surface, direct memcpy of the same center
		// pixel. Layout is linear A8B8G8R8, width=960 stride=960, so a pixel at
		// (x,y from top) is at y*960*4 + x*4. Row 271 (center, top-down) matches
		// the glReadPixels fast_store offset (544-(1+272)).
		{
			for (unsigned int i = 0; i < gxm_display_buffer_count; i++) {
				const unsigned char *p = (const unsigned char *)gxm_color_surfaces_addr[i] + 271 * 960 * 4 + 480 * 4;
				sceClibSnprintf(b, sizeof(b), "[VITA_QUAD] buf%u=%02X%02X%02X%s\n",
					i, p[0], p[1], p[2], (i == gxm_back_buffer_index) ? " <-back" : "");
				vita_log_write(b);
			}
		}
	}
}

// ========== Pure mspace allocator (full 192MB) ==========
// SceLibc mspace with real free/realloc — proper memory recycling.
// No bump/seqpool/reserve. The entire block is one mspace.
// dlmalloc handles the new/delete pattern in VCollideLoad fine.

extern "C" {
	void *mspace_create(void *mem, size_t size, int flags);
	void *mspace_malloc(void *msp, size_t size);
	void  mspace_free(void *msp, void *ptr);
	void *mspace_realloc(void *msp, void *ptr, size_t size);
	void *mspace_memalign(void *msp, size_t alignment, size_t size);
	void *mspace_calloc(void *msp, size_t num, size_t size);
	int   mspace_destroy(void *msp);
	size_t mspace_malloc_usable_size(void *msp, void *ptr);
}

#define MAX_HEAP_BLOCKS 4
static SceUID g_heapBlockIds[MAX_HEAP_BLOCKS];
static void *g_mspace_bases[MAX_HEAP_BLOCKS];
static void *g_mspaces[MAX_HEAP_BLOCKS];
static size_t g_mspace_sizes[MAX_HEAP_BLOCKS];
static int g_num_blocks = 0;

// Primary block convenience (used by old code referencing these names)
#define g_mspace (g_num_blocks > 0 ? g_mspaces[0] : nullptr)
#define g_mspace_base (g_num_blocks > 0 ? g_mspace_bases[0] : nullptr)
#define g_mspace_size (g_num_blocks > 0 ? g_mspace_sizes[0] : (size_t)0)
#define g_heapBlockId (g_num_blocks > 0 ? g_heapBlockIds[0] : -1)

// ========== Deferred free queue ==========
// Prevents use-after-free / double-free by delaying mspace_free.
// Recently freed memory stays valid for a safety window (~16000 free() calls).
// Source Engine has latent UAF bugs that accumulate over minutes.
// Without this queue, they corrupt metadata and crash eventually.

#define DEFERRED_FREE_SLOTS 8192
// A freed block must age at least this many pushes before it becomes reusable.
// This preserves the UAF protection window the DFQ originally provided (the old
// 1-per-4 drain effectively reserved blocks for ~4 frees before mspace_free).
// Without quarantine, dfq_reuse would hand a just-freed block to the next
// matching malloc — and the engine's VPK/filesystem code frees a buffer then
// still touches it (UAF), corrupting heap metadata (observed: 1.4GB malloc
// request + 128KB realloc failure with 64MB free right after AddVPKFile).
#define DFQ_REUSE_QUARANTINE 32

static void *g_dfq_ptr[DEFERRED_FREE_SLOTS];
static size_t g_dfq_size[DEFERRED_FREE_SLOTS];
static size_t g_dfq_stamp[DEFERRED_FREE_SLOTS];
static int g_dfq_head = 0;
static int g_dfq_tail = 0;
static int g_dfq_count = 0;
static size_t g_dfq_total_bytes = 0;
static size_t g_dfq_push_count = 0;
// Bound on total deferred bytes. During map load the realloc-parking churns a
// lot of blocks; bump it (vita_reserve_for_mapload) so mid-load cap drains do
// not feed fragmentation, then restore after the post-load drain.
static size_t g_dfq_cap = 32 * 1024 * 1024;

extern "C" void vita_reserve_for_mapload(void) {
	// During map load, park as much churn in the DFQ as possible (realloc
	// old-blocks, VPK buffers, shader blobs). Bump the cap so mid-load cap
	// drains don't re-scatter blocks into dlmalloc right before steady state.
	g_dfq_cap = 96 * 1024 * 1024;
}

// Forward decl for the post-load DFQ drain below (definition later in this file).
extern "C" void user_dfq_drain_all(void);
// Forward decls for stats used by the post-load log below.
extern "C" size_t vita_heap_max_free(void);
extern "C" size_t vita_heap_used(void);

extern "C" void vita_release_after_mapload(void) {
	// Map load is the heaviest alloc/free churn (600 shader compiles, VPK reads).
	// Restore the DFQ cap and return ALL deferred frees to dlmalloc now so it
	// can coalesce adjacent free chunks before steady-state rendering begins.
	// With realloc-parking active, the old realloc blocks were never scattered
	// into mspace during load — the post-load drain is their only trip back.
	g_dfq_cap = 32 * 1024 * 1024;
	user_dfq_drain_all();
	{
		char buf[192];
		sceClibSnprintf(buf, sizeof(buf), "[VITA] vita_release_after_mapload: DFQ drained, max_free=%uMB live=%uMB dfq=%uKB\n",
			(unsigned)(vita_heap_max_free() >> 20), (unsigned)(vita_heap_used() >> 20), (unsigned)(g_dfq_total_bytes >> 10));
		sceClibPrintf("%s", buf); vita_log_write(buf);
	}
}

static int ensure_mspace(void) {
	if (g_num_blocks > 0) return g_num_blocks;
	// Diagnostic: how much memory is actually free for each block type
	{
		SceKernelFreeMemorySizeInfo fmi;
		memset(&fmi, 0, sizeof(fmi));
		fmi.size = sizeof(fmi);
		int fret = sceKernelGetFreeMemorySize(&fmi);
		char buf[192];
		sceClibSnprintf(buf, sizeof(buf),
			"[VITA] ensure_mspace: free mem (ret=%d) user=%uMB cdram=%uMB phycont=%uMB\n",
			fret, (unsigned)(fmi.size_user >> 20), (unsigned)(fmi.size_cdram >> 20), (unsigned)(fmi.size_phycont >> 20));
		sceClibPrintf("%s", buf); vita_log_write(buf);
	}
	// Memory types to try — USER_RW (non-contiguous) can give the most.
	static SceKernelMemBlockType mem_types[] = {
		SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,  // 0x0C20D060 — highest potential
		(SceKernelMemBlockType)0x0C50D060, // SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_GAME_RW
		(SceKernelMemBlockType)0x0C80D060, // SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_RW
	};
	static const size_t heap_sizes[] = {
		256 * 1024 * 1024, 192 * 1024 * 1024,
		128 * 1024 * 1024, 96 * 1024 * 1024, 64 * 1024 * 1024
	};
	
	// Step 1: Find the largest single allocable block
	SceKernelMemBlockType best_type = (SceKernelMemBlockType)0;
	SceUID best_block = -1;
	void *best_base = NULL;
	void *best_msp = NULL;
	size_t best_sz = 0;
	for (int ti = 0; ti < (int)(sizeof(mem_types)/sizeof(mem_types[0])); ti++) {
		SceKernelMemBlockType mtype = mem_types[ti];
		for (int i = 0; i < (int)(sizeof(heap_sizes)/sizeof(heap_sizes[0])); i++) {
			size_t sz = heap_sizes[i];
			{ char buf[128]; sceClibSnprintf(buf, sizeof(buf), "[VITA] ensure_mspace: try type=0x%08x sz=%uMB\n", (unsigned)mtype, (unsigned)(sz >> 20)); sceClibPrintf("%s", buf); vita_log_write(buf); }
			SceUID block = sceKernelAllocMemBlock("EngineMspace", mtype, sz, NULL);
			{ char buf[128]; sceClibSnprintf(buf, sizeof(buf), "[VITA] ensure_mspace: sceKernelAllocMemBlock returned %d\n", (int)block); sceClibPrintf("%s", buf); vita_log_write(buf); }
			if (block < 0) continue;
			void *base;
			sceKernelGetMemBlockBase(block, &base);
			void *msp = mspace_create(base, sz, 0);
			{ char buf[128]; sceClibSnprintf(buf, sizeof(buf), "[VITA] ensure_mspace: mspace_create(%uMB) returned %p\n", (unsigned)(sz >> 20), msp); sceClibPrintf("%s", buf); vita_log_write(buf); }
			if (msp) {
				if (sz > best_sz) {
					if (best_block >= 0) {
						mspace_destroy(best_msp);
						sceKernelFreeMemBlock(best_block);
					}
					best_type = mtype;
					best_block = block;
					best_base = base;
					best_msp = msp;
					best_sz = sz;
				} else {
					mspace_destroy(msp);
					sceKernelFreeMemBlock(block);
				}
			} else {
				sceKernelFreeMemBlock(block);
			}
		}
	}
	// Register primary block
	if (best_block < 0) {
		{ char buf[128]; sceClibSnprintf(buf, sizeof(buf), "[VITA] ensure_mspace: ALL ATTEMPTS FAILED\n"); sceClibPrintf("%s", buf); vita_log_write(buf); }
		return 0;
	}
	g_heapBlockIds[0] = best_block;
	g_mspace_bases[0] = best_base;
	g_mspaces[0] = best_msp;
	g_mspace_sizes[0] = best_sz;
	g_num_blocks = 1;
	
	// Step 2: Reserve extra CDRAM blocks for GXM — leave them free
	// Extra blocks disabled: GXM needs CDRAM for sceGxmCreateContext.
	
	{ char buf[192]; sceClibSnprintf(buf, sizeof(buf), "[VITA] ensure_mspace: %d blocks, total=%uMB (primary=%uMB type=0x%08x)\n",
		g_num_blocks, (unsigned)((g_mspace_sizes[0] + (g_num_blocks > 1 ? g_mspace_sizes[1] : 0)) >> 20),
		(unsigned)(best_sz >> 20), (unsigned)best_type); sceClibPrintf("%s", buf); vita_log_write(buf); }
	vita_onscreen_log("HL2 Vita - Heap OK");
	return g_num_blocks;
}

// Find which block index a pointer belongs to
static inline int block_index_for_ptr(void *p) {
	if (!p) return 0;
	uintptr_t addr = (uintptr_t)p;
	for (int i = 0; i < g_num_blocks; i++) {
		uintptr_t base = (uintptr_t)g_mspace_bases[i];
		if (addr >= base && addr < base + g_mspace_sizes[i])
			return i;
	}
	return -1;
}

// dlmalloc chunk usable size read directly from the raw chunk header at p-4.
// SceLibc's mspace_malloc_usable_size export is BROKEN on real HW: it returns
// a constant (572) for every chunk regardless of actual size (observed with a
// 48-byte chunk and a ~9MB chunk both reporting 572). Using the broken value
// as old_usable made shrink-keep return undersized chunks (engine wrote past
// them → corrupt neighbor headers, the frame-610 grow crash), and later made
// the GROW CHECK a false positive on every realloc (→ fragmentation, the
// frame-720 crash). ALWAYS derive usable size from the header directly:
// usable == chunksize - SIZE_SZ == (head & ~7) - 4.
static size_t vita_chunk_usable(void *p) {
	if (!p) return 0;
	uintptr_t mem = (uintptr_t)p;
	if (mem < 8) return 0;
	uint32_t head = *(uint32_t *)(mem - 4);
	size_t oldsz = (size_t)(head & ~7u);
	if (oldsz < 8) return 0;
	return oldsz - 4;
}

// ========== Thread-local storage ==========
// CP15 c13 (TPIDRURW) blocked on Vita3K. Per-thread TLS via sceKernelGetThreadId
// hash map doesn't work because newlib's pte_osTlsGetValue expects specific internal
// struct layout in the TLS buffer. Solution: static buffers for main thread +
// prevent child thread creation (pthread_create no-op). Single-threaded boot.

static char g_vita_tls_buffer[4096] __attribute__((aligned(8)));
static char g_vita_reent_buffer[4096] __attribute__((aligned(8)));

extern "C" void *vitasdk_get_tls_data(void) {
	return g_vita_tls_buffer;
}

extern "C" struct _reent *__getreent(void) {
	return (struct _reent *)g_vita_reent_buffer;
}

extern "C" void vita_setup_main_tls(void) {}
extern "C" void vita_setup_child_tls(void) {}

// Sort arena removed — all memory goes to mspace during map loading.
// SCR_UpdateScreen early-returns on Vita, so V_RenderView sort data never allocated.
extern "C" void sort_arena_set_active(int active) { (void)active; }
extern "C" void sort_arena_reset(void) {}
extern "C" int sort_arena_ptr(const void *p) { (void)p; return 0; }
extern "C" void *sort_arena_alloc(size_t sz) {
	if (g_num_blocks == 0) ensure_mspace();
	if (g_num_blocks == 0) return nullptr;
	void *r = mspace_malloc(g_mspaces[0], sz);
	if (r) return r;
	for (int i = 1; i < g_num_blocks; i++) {
		r = mspace_malloc(g_mspaces[i], sz);
		if (r) return r;
	}
	return nullptr;
}

// ========== Dedicated SceShaccCg bump arena ==========
// SceShaccCg keeps a persistent internal compiler context: every
// sceShaccCgCompileProgram allocates several MB of scratch through the default
// allocator (= shark_malloc, previously vglMalloc on the 192MB mspace), and the
// only reclaim API is sceShaccCgReleaseCompiler() — which hard-crashed real HW
// (prefetch abort, IFAR=0, PC=SceLibKernel+0x1746 inside the call). So every
// runtime compile leaked ~5-20MB of the game heap until max_free collapsed.
// Fix: route ALL SceShaccCg allocations through this dedicated bump arena on
// its OWN memblock (outside the mspace entirely), allocated EARLY in
// constructor(101) before map loading eats memory.
// The arena is MONOTONIC — never reset after the first compile. A per-compile
// reset was tried and real HW data-aborted on the 2nd compile (0x30004,
// DFAR=0x15, PC=SceShaccCg+0x27559c, R4/R6/R8/R9 = arena base+0x20): the
// persistent context lives at the arena base, so reusing those addresses
// corrupts it. The bump simply grows; only when EVERY chained block is
// exhausted does vita_cg_arena_malloc fall back to the mspace (the leak resumes
// there, but the arena delays it for many compiles — run-1 cold cache fills the
// .gxp files progressively). Real FW 3.65 hands out only 24MB per contiguous
// memblock, so MULTIPLE 24MB-class blocks are chained at constructor(101) time
// (memory plentiful) to build a ~96-128MB arena off the game heap.
// The only thing a compile must hand back is programData, and every caller
// copies it into vglMalloc'd storage before returning (custom_shaders.c GXP
// copy at L980, ffp.c VS/FS copies at L700/L989). Diagnostics are consumed
// inside vitashark before it returns. A no-op free is safe ONLY for pointers
// inside an arena block (they stay valid forever, monotonic bump); pointers
// from the mspace fallback MUST be returned or they leak (~2.8MB per
// post-exhaustion compile, seen on real HW).
#define CG_ARENA_MAX_BLOCKS 8
#define CG_ARENA_TOTAL_CAP (128 << 20)
static SceUID g_cg_arena_blocks[CG_ARENA_MAX_BLOCKS];
static void *g_cg_arena_bases[CG_ARENA_MAX_BLOCKS];
static size_t g_cg_arena_sizes[CG_ARENA_MAX_BLOCKS];
static int g_cg_arena_nblocks = 0;
static int g_cg_arena_cur = 0;         // block currently being bumped
static size_t g_cg_arena_bump = 0;     // offset within the current block
static size_t g_cg_arena_total = 0;
static int g_cg_arena_used = 0;        // set once the first byte is handed out
static int g_cg_arena_fallback_logged = 0;

static void vita_cg_arena_ensure(void) {
	if (g_cg_arena_nblocks) return;
	if (g_num_blocks == 0) ensure_mspace();
	static const size_t arena_sizes[] = { 64 << 20, 48 << 20, 32 << 20, 24 << 20, 16 << 20 };
	static SceKernelMemBlockType arena_types[] = {
		SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,
		(SceKernelMemBlockType)0x0C50D060,
		(SceKernelMemBlockType)0x0C80D060,
	};
	// Chain as many blocks as RAM allows while memory is still plentiful. Real
	// FW 3.65 fragments at ~24MB per block, so grab several of them.
	while (g_cg_arena_nblocks < CG_ARENA_MAX_BLOCKS && g_cg_arena_total < CG_ARENA_TOTAL_CAP) {
		int got = 0;
		for (int t = 0; t < 3 && !got; t++) {
			for (int s = 0; s < (int)(sizeof(arena_sizes) / sizeof(arena_sizes[0])) && !got; s++) {
				SceUID b = sceKernelAllocMemBlock("CgArena", arena_types[t], arena_sizes[s], NULL);
				if (b < 0) continue;
				void *base = NULL;
				sceKernelGetMemBlockBase(b, &base);
				if (!base) { sceKernelFreeMemBlock(b); continue; }
				g_cg_arena_blocks[g_cg_arena_nblocks] = b;
				g_cg_arena_bases[g_cg_arena_nblocks] = base;
				g_cg_arena_sizes[g_cg_arena_nblocks] = arena_sizes[s];
				g_cg_arena_nblocks++;
				g_cg_arena_total += arena_sizes[s];
				got = 1;
			}
		}
		if (!got) break;   // nothing more fits
	}
	if (g_cg_arena_nblocks) {
		char _b[192];
		sceClibSnprintf(_b, sizeof(_b), "[VITA] Cg arena: %d blocks / %uMB total (first %uMB at %p)\n",
			g_cg_arena_nblocks, (unsigned)(g_cg_arena_total >> 20),
			(unsigned)(g_cg_arena_sizes[0] >> 20), g_cg_arena_bases[0]);
		sceClibPrintf("%s", _b);
		vita_log_write(_b);
		return;
	}
	// No dedicated memblock available: carve one reservation out of the mspace
	// (rare; keeps compiling but the scratch still pollutes the game heap).
	g_cg_arena_bases[0] = (void *)mspace_malloc(g_mspaces[0], CG_ARENA_TOTAL_CAP);
	if (g_cg_arena_bases[0]) {
		g_cg_arena_sizes[0] = CG_ARENA_TOTAL_CAP;
		g_cg_arena_nblocks = 1;
		vita_log_write("[VITA] Cg arena: memblock FAILED, reserved 128MB inside mspace");
	} else {
		vita_log_write("[VITA] Cg arena: ALLOCATION FAILED - Cg scratch will hit the game heap");
	}
}

extern "C" void *vita_cg_arena_malloc(size_t size) {
	if (!g_cg_arena_nblocks) vita_cg_arena_ensure();
	if (!g_cg_arena_nblocks) return NULL;
	size_t aligned = (size + 15u) & ~(size_t)15u;
	while (g_cg_arena_cur < g_cg_arena_nblocks) {
		size_t avail = g_cg_arena_sizes[g_cg_arena_cur] - g_cg_arena_bump;
		if (aligned <= avail) {
			void *p = (void *)((uintptr_t)g_cg_arena_bases[g_cg_arena_cur] + g_cg_arena_bump);
			g_cg_arena_bump += aligned;
			g_cg_arena_used = 1;
			return p;
		}
		g_cg_arena_cur++;   // this block full: move to the next chained block
		g_cg_arena_bump = 0;
	}
	// Every block exhausted (monotonic): the persistent context must survive, so
	// fall back to the mspace for the rest of this compile. Log once so the
	// exhaustion is visible on real HW — after this the game heap leaks again.
	if (!g_cg_arena_fallback_logged) {
		g_cg_arena_fallback_logged = 1;
		char _b[160];
		sceClibSnprintf(_b, sizeof(_b), "[VITA] Cg arena EXHAUSTED (%uMB) -> mspace fallback\n", (unsigned)(g_cg_arena_total >> 20));
		sceClibPrintf("%s", _b);
		vita_log_write(_b);
	}
	return mspace_malloc(g_mspaces[0], size);
}

extern "C" void vita_cg_arena_free(void *p) {
	if (!p) return;
	// Arena pointers stay valid forever (monotonic bump) — no-op for them.
	for (int i = 0; i < g_cg_arena_nblocks; i++) {
		if ((uintptr_t)p >= (uintptr_t)g_cg_arena_bases[i] &&
		    (uintptr_t)p < (uintptr_t)g_cg_arena_bases[i] + g_cg_arena_sizes[i])
			return;
	}
	// mspace-fallback pointer: return it to the game heap (was leaking ~2.8MB
	// per post-exhaustion compile when this no-op'd every pointer).
	mspace_free(g_mspaces[0], p);
}

extern "C" void vita_cg_arena_reset(void) {
	// Only safe BEFORE the first allocation (fresh arena). After that the
	// persistent SceShaccCg context occupies the base — resetting reuses its
	// addresses and corrupts it (real-HW data abort on the 2nd compile).
	if (!g_cg_arena_nblocks) return;
	if (g_cg_arena_used) return;
	g_cg_arena_bump = 0;
	g_cg_arena_cur = 0;
}

// Override __sinit to prevent fileno_unlocked crash on real HW (have_libc=0).
// Standard __sinit dereferences __sf[0..2] (zeroed BSS) via fileno_unlocked.
// Our version just marks __sdidinit=1 and returns. The ptr argument arrives in r0
// from the caller's GOT lookup, avoiding our own PC-relative table indirection.
extern "C" void __sinit(struct _reent *ptr) {
	ptr->__sdidinit = 1;
}

__attribute__((constructor(101))) static void _alloc_engine_heap(void) {
	ensure_mspace();
	// Grab the dedicated SceShaccCg arena block NOW, while memory is plentiful —
	// allocated lazily at first compile it only got 24MB (everything else failed);
	// early it should get the full 64MB off the game heap.
	vita_cg_arena_ensure();
	{
		char _b[192];
		sceClibSnprintf(_b, sizeof(_b), "[VITA] mspace heap: base=%p mspace=%p size=%uMB\n",
			g_mspace_base, g_mspace, (unsigned int)(g_mspace_size >> 20));
		sceClibPrintf("%s", _b);
		vita_log_write(_b);
	}
	sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
	sceSysmoduleLoadModule(SCE_SYSMODULE_HTTP);
	// Load SceShaccCg module BEFORE vitashark/gxm.c:start_shader_compiler() runs.
	// Without this, the sceShaccCg import stubs remain unpatched (all zeros),
	// and vitashark's compile_shader() crashes calling sceShaccCgGetVersionString.
	int shacc_ret = sceSysmoduleLoadModule(SCE_SYSMODULE_SHACCCG);
	{
		char _b[128];
		sceClibSnprintf(_b, sizeof(_b), "[VITA] sceSysmoduleLoadModule(SCE_SYSMODULE_SHACCCG) = 0x%x\n", shacc_ret);
		sceClibPrintf("%s", _b); vita_log_write(_b);
	}
// Do NOT pre-load libshacccg.suprx here — let vitashark's real shark_init()
// handle loading via sceKernelLoadStartModule inside start_shader_compiler().
// Pre-loading now causes sceKernelLoadStartModule to fail at shader compile time
// (already loaded) → shark_init returns -1 → is_shark_online stays 0.
}

static void dfq_drain_one(void); // fwd decl (defined after dfq_reuse)

// ========== DFQ reuse (anti-fragmentation, LAST-RESORT only) ==========
// Source Engine churns ~55KB/frame of mixed-size alloc/free during the main
// loop. Without reuse, every free scatters into a dlmalloc bin and the next
// different-sized malloc carves the top chunk → the heap fragments into
// sub-32KB pieces while ~140MB is "free" (the frame-720 OOM).
// IMPORTANT: reuse is ONLY invoked from the OOM path (after mspace_malloc
// fails). During normal operation the allocator behaves exactly like the
// plain-DEQ build (probe d96db89a) — reuse NEVER fires while the heap is
// healthy. That is deliberate: dfq_reuse hands a freed block back to a new
// owner, and the engine's filesystem init frees a buffer then still touches
// it (UAF). Hot-path reuse corrupted CSearchPath objects → NULL-this data
// abort during LoadSearchPaths. Only when we are about to return NULL anyway
// (frame-720 rescue) is reusing an aged block the lesser evil.

static size_t g_dfq_reuse_hits = 0;
static size_t g_dfq_reuse_scans = 0;

extern "C" size_t vita_reuse_hits(void) { return g_dfq_reuse_hits; }

// Scan the DFQ for the freed block that best satisfies the request: smallest
// block with usable size >= n (best-fit, avoids wasting a 4MB block on a 32KB
// request), scanning at most DFQ_REUSE_MAX entries from the oldest end so
// steady-state malloc stays cheap. Only blocks older than
// DFQ_REUSE_QUARANTINE pushes are eligible — a just-freed block stays reserved
// (UAF protection), so a stale engine write to it cannot corrupt new owners.
// Remove and return it on success.
#define DFQ_REUSE_MAX 256
static void *dfq_reuse(size_t n) {
	if (g_dfq_count == 0) return NULL;
	if (!g_antifrag_active) return NULL; // BOOT: never reuse (committed baseline)
	int best_idx = -1;
	size_t best_size = (size_t)-1;
	int examined = 0;
	int idx = g_dfq_head;
	while (examined < g_dfq_count && examined < DFQ_REUSE_MAX) {
		if (g_dfq_ptr[idx]) {
			examined++;
			if (g_dfq_push_count - g_dfq_stamp[idx] >= DFQ_REUSE_QUARANTINE &&
			    g_dfq_size[idx] >= n && g_dfq_size[idx] < best_size) {
				best_idx = idx;
				best_size = g_dfq_size[idx];
			}
		}
		idx = (idx + 1) % DEFERRED_FREE_SLOTS;
	}
	if (best_idx < 0) {
		g_dfq_reuse_scans++;
		return NULL;
	}
	void *p = g_dfq_ptr[best_idx];
	g_dfq_total_bytes -= g_dfq_size[best_idx];
	g_dfq_ptr[best_idx] = NULL;
	g_dfq_size[best_idx] = 0;
	g_dfq_count--;
	g_dfq_reuse_hits++;
	// Advance head past any leading NULLs so future scans stay near head.
	while (g_dfq_count > 0 && g_dfq_ptr[g_dfq_head] == NULL) {
		g_dfq_head = (g_dfq_head + 1) % DEFERRED_FREE_SLOTS;
	}
	return p;
}

// ========== Live bytes + big allocation tracker ==========
// g_live_bytes: total bytes of live mspace allocations (diagnostic).
// g_big[]: table of the largest live allocations (>= 256KB) with the real
// caller address, so addr2line can identify what consumes the heap.

static size_t g_live_bytes = 0;

#define BIG_SLOTS 256
#define BIG_TRACK_MIN (256 * 1024)

static struct { void *p; size_t sz; void *caller; void *caller1; } g_big[BIG_SLOTS];
static size_t g_big_bytes = 0;

// caller0 = __builtin_return_address(0) inside malloc/realloc (the direct caller,
// e.g. vglMalloc when the allocation went through vitaGL).
// caller1 = __builtin_return_address(1) (the caller of the direct caller). When
// caller0 resolves to a wrapper like vglMalloc, caller1 is the REAL allocation site.
static void big_track_add(void *p, size_t sz, void *caller, void *caller1) {
	if (!p || sz < BIG_TRACK_MIN) return;
	for (int i = 0; i < BIG_SLOTS; i++) {
		if (!g_big[i].p) {
			g_big[i].p = p; g_big[i].sz = sz;
			g_big[i].caller = caller; g_big[i].caller1 = caller1;
			g_big_bytes += sz;
			return;
		}
	}
}
static void big_track_remove(void *p) {
	if (!p) return;
	for (int i = 0; i < BIG_SLOTS; i++) {
		if (g_big[i].p == p) {
			g_big_bytes -= g_big[i].sz;
			g_big[i].p = NULL;
			return;
		}
	}
}
static void big_track_update(void *oldp, void *newp, size_t sz, void *caller, void *caller1) {
	if (oldp) big_track_remove(oldp);
	big_track_add(newp, sz, caller, caller1);
}
static void big_track_dump(void) {
	int n = 0;
	int order[BIG_SLOTS];
	for (int i = 0; i < BIG_SLOTS; i++) if (g_big[i].p) order[n++] = i;
	for (int a = 0; a < n; a++) {
		int best = a;
		for (int b = a + 1; b < n; b++) if (g_big[order[b]].sz > g_big[order[best]].sz) best = b;
		int t = order[a]; order[a] = order[best]; order[best] = t;
	}
	char buf[256];
	sceClibSnprintf(buf, sizeof(buf), "[VITA] BIG TRACK: live=%uMB big=%uMB dfq=%d dfq=%uKB\n",
		(unsigned)(g_live_bytes >> 20), (unsigned)(g_big_bytes >> 20), g_dfq_count, (unsigned)(g_dfq_total_bytes >> 10));
	sceClibPrintf("%s", buf); vita_log_write(buf);
	int shown = 0;
	for (int i = 0; i < n && shown < 40; i++) {
		sceClibSnprintf(buf, sizeof(buf), "[VITA]   BIG %2d: %8uKB caller=%p/%p\n",
			shown + 1, (unsigned)(g_big[order[i]].sz >> 10),
			g_big[order[i]].caller, g_big[order[i]].caller1);
		sceClibPrintf("%s", buf); vita_log_write(buf);
		shown++;
	}
}

// Overwrite the recorded caller of an existing big-track entry. vglMalloc calls
// this with __builtin_return_address(0) (its OWN caller) so blocks that go through
// the vitaGL wrapper get attributed to the real allocation site instead of the
// address inside vgl_malloc that malloc's return-address(0) collapses to.
extern "C" void vita_big_track_note(void *p, size_t sz, void *caller) {
	if (!p) return;
	if (sz >= BIG_TRACK_MIN) {
		for (int i = 0; i < BIG_SLOTS; i++) {
			if (g_big[i].p == p) {
				g_big[i].caller = caller;
				g_big[i].caller1 = NULL;
				return;
			}
		}
		// Entry may have been created via user_malloc internals; add if missing.
		big_track_add(p, sz, caller, NULL);
	}
}

static inline bool vita_ptr_in_heap(void *p) {
	if (!p) return true;
	uintptr_t addr = (uintptr_t)p;
	for (int i = 0; i < g_num_blocks; i++) {
		uintptr_t base = (uintptr_t)g_mspace_bases[i];
		if (addr >= base && addr < base + g_mspace_sizes[i])
			return true;
	}
	return false;
}

extern "C" void user_dfq_drain_all(void);

extern "C" void *user_malloc(size_t n) {
	if (g_num_blocks == 0) ensure_mspace();
	if (g_num_blocks == 0) return nullptr;
	void *result = nullptr;
	for (int i = 0; i < g_num_blocks; i++) {
		result = mspace_malloc(g_mspaces[i], n);
		if (result) {
			if (!vita_ptr_in_heap(result)) {
				char buf[256];
				sceClibSnprintf(buf, sizeof(buf),
					"[VITA] user_malloc: GARBAGE ptr %p (sz=%u) outside heap\n",
					result, (unsigned)n);
				sceClibPrintf("%s", buf);
				vita_log_write(buf);
				mspace_free(g_mspaces[i], result);
				result = nullptr;
				continue;
			}
			break;
		}
	}
	if (result) {
		int _idx = block_index_for_ptr(result);
		if (_idx >= 0) g_live_bytes += vita_chunk_usable(result);
	}
	// On OOM, try to salvage memory before giving up (see block below).
	if (!result && n > 0) {
		// OOM recovery: LAST-RESORT anti-fragmentation. Reuse an aged freed
		// block first (best-fit, quarantine-protected) so the freed bytes never
		// re-enter dlmalloc bins (which is what fragments the heap). Only if no
		// reusable block exists, drain the DFQ into mspace and retry. Reuse
		// fires only when we would otherwise return NULL.
		if (g_dfq_count > 0) {
			void *reused = dfq_reuse(n);
			if (reused) {
				int _idx = block_index_for_ptr(reused);
				if (_idx >= 0) {
					size_t usable = vita_chunk_usable(reused);
					g_live_bytes += usable;
					big_track_add(reused, usable, __builtin_return_address(0), NULL);
				}
				result = reused;
				{
					char buf[192];
					sceClibSnprintf(buf, sizeof(buf),
						"[VITA] OOM recovery: reused DFQ block for sz=%u\n", (unsigned)n);
					sceClibPrintf("%s", buf);
					vita_log_write(buf);
				}
			}
		}
		if (!result && g_dfq_count > 0) {
			size_t held = g_dfq_total_bytes;
			user_dfq_drain_all();
			for (int i = 0; i < g_num_blocks && !result; i++) {
				result = mspace_malloc(g_mspaces[i], n);
			}
			{
				char buf[192];
				sceClibSnprintf(buf, sizeof(buf),
					"[VITA] OOM recovery: drained DFQ (released %u KB), retry %s, max_free=%uKB\n",
					(unsigned)(held >> 10), result ? "SUCCESS" : "FAILED", (unsigned)(vita_heap_max_free() >> 10));
				sceClibPrintf("%s", buf);
				vita_log_write(buf);
			}
		}
	}
	if (!result && n > 0) {
		static int s_malloc_fail_count = 0;
		s_malloc_fail_count++;
		if (s_malloc_fail_count <= 10 || (s_malloc_fail_count & 255) == 0) {
			void *retaddr = __builtin_return_address(0);
			size_t total = 0;
			for (int i = 0; i < g_num_blocks; i++) total += g_mspace_sizes[i];
			char buf[256];
			sceClibSnprintf(buf, sizeof(buf),
				"[VITA] user_malloc: NULL for sz=%u (fail #%d) total=%uMB dfq=%d dfq_bytes=%u max_free=%uKB caller=%p\n",
				(unsigned)n, s_malloc_fail_count, (unsigned)(total >> 20), g_dfq_count, (unsigned)(g_dfq_total_bytes >> 10), (unsigned)(vita_heap_max_free() >> 10), retaddr);
			sceClibPrintf("%s", buf);
			vita_log_write(buf);
			if (s_malloc_fail_count == 1) big_track_dump();
		}
	}
	return result;
}

// vita_setup_child_tls — stub (CP15 blocked on Vita3K)

static void dfq_drain_one(void) {
	if (g_dfq_count == 0) return;
	// Skip NULL holes left by dfq_reuse() removals; only drain valid entries.
	while (g_dfq_count > 0 && g_dfq_ptr[g_dfq_head] == NULL) {
		g_dfq_head = (g_dfq_head + 1) % DEFERRED_FREE_SLOTS;
	}
	if (g_dfq_count == 0) return;
	void *p = g_dfq_ptr[g_dfq_head];
	if (p) {
		int idx = block_index_for_ptr(p);
		if (idx >= 0) {
			mspace_free(g_mspaces[idx], p);
			g_dfq_total_bytes -= g_dfq_size[g_dfq_head];
		}
		g_dfq_ptr[g_dfq_head] = nullptr;
	}
	g_dfq_head = (g_dfq_head + 1) % DEFERRED_FREE_SLOTS;
	g_dfq_count--;
}

// Push a freed / realloced-out block into the deferred queue (DFQ). The block
// stays out of dlmalloc's free lists, so it cannot fragment the heap top; it is
// reclaimed by the cap drain, an OOM drain, or recycled via dfq_reuse().
static void dfq_push(void *p, size_t usable) {
	if (!p) return;
	// Duplicate check: scan existing queue entries to prevent double-free.
	// Skip NULL holes left by dfq_reuse() and examine exactly g_dfq_count
	// valid entries.
	{
		int idx = g_dfq_head;
		int examined = 0;
		while (examined < g_dfq_count) {
			if (g_dfq_ptr[idx]) {
				examined++;
				if (g_dfq_ptr[idx] == p) {
					char buf[128];
					sceClibSnprintf(buf, sizeof(buf),
						"[VITA] dfq_push: DUPLICATE %p detected, skipping\n", p);
					sceClibPrintf("%s", buf);
					vita_log_write(buf);
					return;
				}
			}
			idx = (idx + 1) % DEFERRED_FREE_SLOTS;
		}
	}
	// Bound total deferred bytes: if the DFQ is holding > cap, drain it down.
	// Delaying frees keeps dlmalloc from re-scattering chunks; the cap keeps
	// deferred memory a safety window rather than a leak.
	while (g_dfq_total_bytes > g_dfq_cap && g_dfq_count > 0) {
		dfq_drain_one();
	}
	// Make room at tail: dfq_reuse() leaves NULL holes, so the tail slot can
	// still hold a valid entry even when count < SLOTS.
	while (g_dfq_count > 0 && g_dfq_ptr[g_dfq_tail] != NULL) {
		dfq_drain_one();
	}
	g_dfq_ptr[g_dfq_tail] = p;
	g_dfq_size[g_dfq_tail] = usable;
	g_dfq_total_bytes += usable;
	g_live_bytes -= usable;
	g_dfq_stamp[g_dfq_tail] = ++g_dfq_push_count;
	big_track_remove(p);
	g_dfq_tail = (g_dfq_tail + 1) % DEFERRED_FREE_SLOTS;
	g_dfq_count++;
}

extern "C" void user_free(void *p) {
	if (!p || g_num_blocks == 0) return;
	int idx = block_index_for_ptr(p);
	size_t usable = 0;
	if (idx >= 0) usable = vita_chunk_usable(p);
	if (!g_antifrag_active) {
		// BOOT / FILESYSTEM PHASE — byte-for-byte committed a0d7128c user_free:
		// duplicate scan + drain 1 per 4 pushes (DFQ stays ~3 entries, so freed
		// blocks return to dlmalloc regularly and the VPK loader /
		// CUtlSymbolTableMT / CSearchPath behave exactly like the proven boot).
		{
			int d = g_dfq_head;
			for (int i = 0; i < g_dfq_count; i++) {
				if (g_dfq_ptr[d] == p) {
					char buf[128];
					sceClibSnprintf(buf, sizeof(buf),
						"[VITA] user_free: DUPLICATE %p detected, skipping\n", p);
					sceClibPrintf("%s", buf);
					vita_log_write(buf);
					return;
				}
				d = (d + 1) % DEFERRED_FREE_SLOTS;
			}
		}
		if ((g_dfq_count & 3) == 3 && g_dfq_count > 0) {
			dfq_drain_one();
		}
		// Mirror dfq_push()'s accounting: user-visible live bytes and the big
		// allocation table must shrink on free, otherwise g_live_bytes and the
		// BIG TRACK dump grow monotonically through the whole boot/mapload phase
		// (every boot free parks without ever decrementing) and the OOM dump is
		// dominated by freed history instead of true live allocations.
		g_live_bytes -= usable;
		big_track_remove(p);
		g_dfq_ptr[g_dfq_tail] = p;
		g_dfq_size[g_dfq_tail] = usable;
		g_dfq_total_bytes += usable;
		g_dfq_stamp[g_dfq_tail] = ++g_dfq_push_count;
		g_dfq_tail = (g_dfq_tail + 1) % DEFERRED_FREE_SLOTS;
		g_dfq_count++;
		if (g_dfq_count >= DEFERRED_FREE_SLOTS) {
			dfq_drain_one();
		}
		return;
	}
	dfq_push(p, usable);
}

// Drain ALL deferred frees (for shutdown or periodic GC)
extern "C" void user_dfq_drain_all(void) {
	while (g_dfq_count > 0) {
		dfq_drain_one();
	}
}

// mspace_can_grow_inplace(idx, p, n) — decide whether dlmalloc's realloc would
// grow the block at p (heap block idx) IN PLACE for request n, by reading
// dlmalloc 2.8.6 chunk headers directly (SceLibc mspace is dlmalloc 2.8.6; no
// mspace_realloc_in_place export).
//
// Layout (32-bit, MALLOC_ALIGNMENT=8): a mem pointer p has its chunk header 8
// bytes before it: prev_foot at p-8, size at p-4. size & ~7 = chunk size, bit 1
// (value 2) = CINUSE (next chunk in use). The NEXT chunk's header starts at
// p + chunksize(p), its size field at p + chunksize(p) - 4.
//
// dlmalloc grows in place iff the next chunk is free AND the combined
// old+next size satisfies request2size(n) = (n + SIZE_SZ + ALIGN_MASK)
// & ~ALIGN_MASK (clamped to MIN_CHUNK_SIZE 16). next == top counts as free
// (top carries PINUSE only). An mspace cannot extend beyond its created region
// (MORECORE is dead on Vita), so larger requests force a move — exactly what we
// intercept. Returns TRUE exactly when mspace_realloc would return the same
// pointer, so this never invents a move the native path would not make.
static int mspace_can_grow_inplace(int idx, void *p, size_t n) {
	if (idx < 0 || !p) return 0;
	uintptr_t base = (uintptr_t)g_mspace_bases[idx];
	uintptr_t span = g_mspace_sizes[idx];
	uintptr_t mem = (uintptr_t)p;
	if (mem < base + 8 || mem >= base + span) return 0;
	if (n > (size_t)-1 - 11) return 0; // request2size would overflow
	uint32_t head = *(uint32_t *)(mem - 4);
	size_t oldsz = (size_t)(head & ~7u);
	if (oldsz < 8) return 0;
	// Real-HW (2026-07-31 v4, frame ~610): grow-in-place surgery on a chunk
	// whose neighbor metadata is corrupt crashed dlmalloc INSIDE SceLibc
	// (data abort, DFAR 0x96e076b0 = 17.7MB PAST the 192MB mspace end — a
	// corrupt next-size made dlmalloc write the remainder chunk past the
	// heap). Guard: the (free) next chunk must fit ENTIRELY within the heap; a
	// corrupt next size otherwise makes dlmalloc grow into it and write a
	// remainder header past the heap end. If corrupt, return 0 and let
	// user_realloc take the malloc+copy+park move path, which does no dlmalloc
	// metadata surgery on the victim chunk.
	uintptr_t next_sz_addr = mem + oldsz - 4;
	if (next_sz_addr + 4 > base + span) return 0;
	uint32_t next_head = *(uint32_t *)next_sz_addr;
	size_t next_sz = (size_t)(next_head & ~7u);
	if (next_head & 2u) return 0; // next chunk in use -> dlmalloc moves
	if (next_sz_addr - 4 + next_sz > base + span) {
		char buf[192];
		sceClibSnprintf(buf, sizeof(buf),
			"[VITA] realloc GROW CHECK: NEXT PAST HEAP p=%p oldsz=%u next_head=0x%08x next_sz=%u next=%p\n",
			p, (unsigned)oldsz, (unsigned)next_head, (unsigned)next_sz, (void *)(next_sz_addr - 4));
		sceClibPrintf("%s", buf); vita_log_write(buf);
		return 0;
	}
	size_t nb = (n + 11) & ~(size_t)7;
	if (nb < 16) nb = 16; // MIN_CHUNK_SIZE
	return nb <= oldsz + next_sz;
}

// Hybrid user_realloc — PHASE-SPLIT BY g_antifrag_active:
//
// BOOT / FILESYSTEM PHASE (g_antifrag_active == 0):
//   Canonical native mspace_realloc. This is exactly the committed a0d7128c
//   behavior that boots cleanly: CUtlSymbolTableMT, CSearchPath destructors
//   and the VPK loader all work. The unconditional malloc+copy+park rewrite
//   corrupted CPathIDInfo* (garbage m_PathIDInfos[i]) -> instant data abort
//   at the second AddVPKFile. Native realloc fixes that immediately.
//
// RUNTIME PHASE (g_antifrag_active == 1, set after map load):
//   BISECT RESULT (2026-07-31): the v1/v2 runtime rewrite (shrink-keep + strict
//   mspace_can_grow_inplace + malloc+copy+park) crashed on real HW at frame
//   ~180-200 with a use-after-free of a live CNetworkStringTable inside
//   CNetworkStringTableContainer::Lock (data abort DFAR 0x1520193, PC
//   0x81402f1e). Mechanism: DFQ-parked freed blocks made in-place growth the
//   RARE case, so malloc+copy+park constantly moved CUtlStableHashtable /
//   CUtlVector element buffers while Valve subsystems still held interior
//   pointers into the old buffers -> stale pointers dangle -> UAF. The
//   committed native build ran 900+ frames without this crash, so that rewrite
//   was the causal delta. v3 reverted the runtime path to native
//   mspace_realloc and reached 720 frames (heartbeat run) — no UAF — but still
//   OOM'd at frame ~740: dlmalloc moves buffers whenever the next chunk is in
//   use or too small, and each moved-away-from old block lands back in a
//   dlmalloc bin. That ~40-50KB/frame of bin scatter is invisible to the DFQ
//   (dfq stayed 2KB the whole run) and fragments max_free linearly to <32KB by
//   frame ~740, so R_BuildWorldLists' 32KB VisitedSurface malloc returns NULL
//   -> NULL deref in CBitVecT::IsBitSet (bitvec.h:616).
//
//   v4 PARK-AT-MOVE: keep native move FREQUENCY — move only when in-place is
//   impossible (mspace_can_grow_inplace matches dlmalloc's own decision, so no
//   added UAF vs the v3 720-frame-proven native path) — but park the
//   moved-away-from old block in the DFQ instead of letting dlmalloc scatter it
//   into a bin. dfq_reuse() then hands whole parked blocks to OOM'd allocs
//   (e.g. the 32KB VisitedSurface) instead of failing. Shrink/same-size
//   returns p directly (no tail split -> no new free chunk to fragment the
//   heap). DFQ free-parking and the OOM rescue below are RETAINED: they only
//   fire when dlmalloc genuinely cannot satisfy a request, where moving is no
//   worse than returning NULL.
extern "C" void *user_realloc(void *p, size_t n) {
	if (g_num_blocks == 0) ensure_mspace();
	if (g_num_blocks == 0) return nullptr;
	// realloc(NULL, n) == malloc(n)
	if (!p && n > 0) return user_malloc(n);
	int idx = p ? block_index_for_ptr(p) : 0;
	if (p && idx < 0) return nullptr;
	size_t old_usable = 0;
	if (p && idx >= 0) old_usable = vita_chunk_usable(p);
	// realloc(p, 0) == free(p)
	if (n == 0) { user_free(p); return nullptr; }

	// RUNTIME PHASE (g_antifrag_active == 1) — see the park-at-move write-up
	// above. Boot keeps the canonical native mspace_realloc below.
	if (g_antifrag_active) {
		// Shrink or same-size request fits in the current chunk — keep the
		// block. Pointer preserved, no tail split, no new free chunk.
		if (n <= old_usable) return p;
		// Grow that dlmalloc can satisfy in place (next chunk free + big
		// enough, or next == top): let dlmalloc grow — pointer preserved.
		if (mspace_can_grow_inplace(idx, p, n)) {
			void *r = mspace_realloc(g_mspaces[idx], p, n);
			if (r) {
				int _idx = block_index_for_ptr(r);
				if (_idx >= 0) {
					size_t nu = vita_chunk_usable(r);
					g_live_bytes += nu - old_usable;
					big_track_update(p, r, nu, __builtin_return_address(0), NULL);
				}
				return r;
			}
			// Grow-in-place failed anyway — fall through to the move path.
		}
		// dlmalloc would MOVE the buffer here. Do the move ourselves and park
		// the old block in the DFQ instead of letting dlmalloc scatter it into
		// a bin (the frame-loop fragmentation source).
		{
			void *nb = user_malloc(n); // includes OOM rescue (dfq_reuse/drain)
			if (!nb) return nullptr;
			if (nb == p) return nb; // OOM rescue reused our own block
			memcpy(nb, p, old_usable);
			dfq_push(p, old_usable);
			g_realloc_move_parks++;
			return nb;
		}
	}

	// BOOT / FILESYSTEM PHASE — canonical native mspace_realloc (committed
	// a0d7128c behavior). See the comment above for why the runtime rewrite
	// was reverted.
	{
		void *r = mspace_realloc(g_mspaces[idx], p, n);
		if (r) {
			int _idx = block_index_for_ptr(r);
			if (_idx >= 0) {
				size_t nu = vita_chunk_usable(r);
				g_live_bytes += nu - old_usable;
				big_track_update(p, r, nu, __builtin_return_address(0), NULL);
			}
			return r;
		}
		// Native realloc failed (OOM): fall through to the anti-frag OOM
		// rescue below (dfq_reuse / drain / malloc+copy+park).
	}

	// ---- OOM RESCUE (only when dlmalloc cannot satisfy the request) ----
	// Allocate a fresh block, copy, and PARK the old block in the DFQ where it
	// stays available for OOM reuse without fragmenting dlmalloc.
	void *nb = nullptr;
	for (int i = 0; i < g_num_blocks && !nb; i++) {
		nb = mspace_malloc(g_mspaces[i], n);
	}
	// OOM rescue: try an aged DFQ block, then drain the DFQ and retry.
	if (!nb && g_dfq_count > 0) {
		nb = dfq_reuse(n);
		if (nb) {
			char buf[192];
			sceClibSnprintf(buf, sizeof(buf),
				"[VITA] realloc(%u): OOM rescue via DFQ reuse\n", (unsigned)n);
			sceClibPrintf("%s", buf);
			vita_log_write(buf);
		}
	}
	if (!nb && g_dfq_count > 0) {
		size_t held = g_dfq_total_bytes;
		user_dfq_drain_all();
		for (int i = 0; i < g_num_blocks && !nb; i++) {
			nb = mspace_malloc(g_mspaces[i], n);
		}
		{
			char buf[192];
			sceClibSnprintf(buf, sizeof(buf),
				"[VITA] realloc(%u): OOM drained DFQ (%u KB), retry %s, max_free=%uKB\n",
				(unsigned)n, (unsigned)(held >> 10), nb ? "SUCCESS" : "FAILED", (unsigned)(vita_heap_max_free() >> 10));
			sceClibPrintf("%s", buf);
			vita_log_write(buf);
		}
	}
	if (!nb) {
		static int s_realloc_fail_count = 0;
		s_realloc_fail_count++;
		if (s_realloc_fail_count <= 10 || (s_realloc_fail_count & 255) == 0) {
			char buf[256];
			sceClibSnprintf(buf, sizeof(buf),
				"[VITA] user_realloc: NULL for old=%p new_sz=%u (fail #%d) dfq=%d dfq_bytes=%u max_free=%uKB\n",
				p, (unsigned)n, s_realloc_fail_count, g_dfq_count, (unsigned)(g_dfq_total_bytes >> 10), (unsigned)(vita_heap_max_free() >> 10));
			sceClibPrintf("%s", buf);
			vita_log_write(buf);
		}
		return nullptr;
	}
	// Copy the whole old usable block (same as dlmalloc does when it moves),
	// then park the old block for OOM reuse / drain.
	memcpy(nb, p, old_usable);
	dfq_push(p, old_usable);
	int _idx = block_index_for_ptr(nb);
	if (_idx >= 0) g_live_bytes += vita_chunk_usable(nb);
	return nb;
}

extern "C" void *user_calloc(size_t nmemb, size_t size) {
	if (g_num_blocks == 0) ensure_mspace();
	if (g_num_blocks == 0) return nullptr;
	size_t n = nmemb * size;
	if (nmemb != 0 && size != 0 && n / nmemb != size) return nullptr; // overflow
	void *result = nullptr;
	for (int i = 0; i < g_num_blocks; i++) {
		result = mspace_calloc(g_mspaces[i], nmemb, size);
		if (result) {
			if (!vita_ptr_in_heap(result)) {
				mspace_free(g_mspaces[i], result);
				result = nullptr;
				continue;
			}
			break;
		}
	}
	if (result) {
		int _idx = block_index_for_ptr(result);
		if (_idx >= 0) g_live_bytes += vita_chunk_usable(result);
	}
	// OOM recovery: LAST-RESORT anti-fragmentation. Reuse an aged freed block
	// first (zeroed for calloc), then drain the DFQ and retry mspace_calloc.
	if (!result && nmemb > 0 && size > 0) {
		if (g_dfq_count > 0) {
			void *reused = dfq_reuse(n);
			if (reused) {
				int _idx = block_index_for_ptr(reused);
				if (_idx >= 0) {
					size_t usable = vita_chunk_usable(reused);
					g_live_bytes += usable;
					big_track_add(reused, usable, __builtin_return_address(0), NULL);
				}
				sceClibMemset(reused, 0, n);
				result = reused;
				{
					char buf[192];
					sceClibSnprintf(buf, sizeof(buf),
						"[VITA] OOM recovered: calloc(%u x %u) via DFQ reuse\n",
						(unsigned)nmemb, (unsigned)size);
					sceClibPrintf("%s", buf);
					vita_log_write(buf);
				}
			}
		}
		if (!result && g_dfq_count > 0) {
			size_t held = g_dfq_total_bytes;
			user_dfq_drain_all();
			for (int i = 0; i < g_num_blocks && !result; i++) {
				result = mspace_calloc(g_mspaces[i], nmemb, size);
			}
			if (result) {
				char buf[192];
				sceClibSnprintf(buf, sizeof(buf),
					"[VITA] OOM recovered: calloc(%u x %u) via DFQ drain (released %u KB)\n",
					(unsigned)nmemb, (unsigned)size, (unsigned)(held >> 10));
				sceClibPrintf("%s", buf);
				vita_log_write(buf);
			}
		}
	}
	return result;
}

extern "C" void *user_memalign(size_t alignment, size_t size) {
	if (g_num_blocks == 0) ensure_mspace();
	if (g_num_blocks == 0) return nullptr;
	void *result = nullptr;
	for (int i = 0; i < g_num_blocks; i++) {
		result = mspace_memalign(g_mspaces[i], alignment, size);
		if (result) break;
	}
	if (result && !vita_ptr_in_heap(result)) {
		char buf[256];
		sceClibSnprintf(buf, sizeof(buf),
			"[VITA] user_memalign: GARBAGE ptr %p (align=%u sz=%u) outside heap\n",
			result, (unsigned)alignment, (unsigned)size);
		sceClibPrintf("%s", buf);
		vita_log_write(buf);
		int idx = block_index_for_ptr(result);
		if (idx >= 0) mspace_free(g_mspaces[idx], result);
		return nullptr;
	}
	if (result) {
		int _idx = block_index_for_ptr(result);
		if (_idx >= 0) g_live_bytes += vita_chunk_usable(result);
	}
	// OOM recovery: reclaim deferred-freed memory and retry before giving up.
	if (!result && size > 0) {
		if (g_dfq_count > 0) {
			size_t held = g_dfq_total_bytes;
			user_dfq_drain_all();
			for (int i = 0; i < g_num_blocks && !result; i++) {
				result = mspace_memalign(g_mspaces[i], alignment, size);
			}
			if (result) {
				char buf[192];
				sceClibSnprintf(buf, sizeof(buf),
					"[VITA] OOM recovered: memalign(%u) via DFQ drain (released %u KB)\n",
					(unsigned)size, (unsigned)(held >> 10));
				sceClibPrintf("%s", buf);
				vita_log_write(buf);
			}
		}
	}
	return result;
}

extern "C" size_t user_malloc_usable_size(void *p) {
	if (g_num_blocks == 0 || !p) return 0;
	int idx = block_index_for_ptr(p);
	if (idx < 0) return 0;
	return vita_chunk_usable(p);
}

extern "C" void vita_log_startup(void) {
	sceIoMkdir("ux0:data", 0777);
	SceUID fd = sceIoOpen("ux0:data/hl2_vita.log", SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND, 0777);
	if (fd >= 0) {
		char buf[256];
		size_t total = 0;
		for (int i = 0; i < g_num_blocks; i++) total += g_mspace_sizes[i];
		int len = sceClibSnprintf(buf, sizeof(buf),
			"[VITA] Log started (%d blocks, total=%uMB)\n",
			g_num_blocks, (unsigned)(total >> 20));
		sceIoWrite(fd, buf, len);
		sceIoSyncByFd(fd, 0);
		sceIoClose(fd);
	}
}

// Largest single contiguous allocatable chunk (binary search probe).
// Distinguishes "heap genuinely full" from "heap fragmented into small chunks".
extern "C" size_t vita_heap_max_free(void) {
	if (g_num_blocks == 0) return 0;
	size_t lo = 0, hi = 64 * 1024 * 1024;
	while (lo < hi) {
		size_t mid = (lo + hi + 1) / 2;
		void *r = mspace_malloc(g_mspaces[0], mid);
		if (r) { mspace_free(g_mspaces[0], r); lo = mid; }
		else hi = mid - 1;
	}
	return lo;
}

// DFQ held bytes (exposed for heartbeat tracing)
extern "C" size_t vita_dfq_bytes(void) { return g_dfq_total_bytes; }

// Heap stats for engine debug traces
extern "C" size_t vita_heap_used(void) { return g_live_bytes; }
extern "C" size_t vita_heap_avail(void) {
	size_t t = 0;
	for (int i = 0; i < g_num_blocks; i++) t += g_mspace_sizes[i];
	return t;
}
extern "C" void *vita_heap_base(void) { return g_num_blocks > 0 ? g_mspace_bases[0] : nullptr; }
extern "C" int vita_in_heap(void *p) { return vita_ptr_in_heap(p); }

// Standard C allocation — route through mspace
extern "C" void *malloc(size_t n) {
	void *p = user_malloc(n);
	if (p) big_track_add(p, n, __builtin_return_address(0), NULL);
	return p;
}
extern "C" void free(void *p) { user_free(p); }
extern "C" void *realloc(void *p, size_t n) {
	void *r = user_realloc(p, n);
	if (r) big_track_update(p, r, n, __builtin_return_address(0), NULL);
	return r;
}
extern "C" void *calloc(size_t nmemb, size_t sz) {
	void *p = user_calloc(nmemb, sz);
	if (p) big_track_add(p, nmemb * sz, __builtin_return_address(0), NULL);
	return p;
}
extern "C" void *memalign(size_t alignment, size_t n) { return user_memalign(alignment, n); }
extern "C" char *strdup(const char *s) {
	size_t len = strlen(s) + 1;
	char *p = (char*)user_malloc(len);
	if (p) memcpy(p, s, len);
	return p;
}
extern "C" char *strndup(const char *s, size_t n) {
	size_t slen = strlen(s);
	size_t len = (slen < n ? slen : n) + 1;
	char *p = (char*)user_malloc(len);
	if (p) { memcpy(p, s, len - 1); p[len-1] = 0; }
	return p;
}

// C++ operator new/delete — route through mspace
void *operator new(size_t n) {
	void *p = user_malloc(n);
	if (!p) {
		sceClibPrintf("[VITA] HALT: operator new(%zu) FAILED from LR=0x%08x\n", n, (unsigned)__builtin_return_address(0));
		char buf[128];
		sceClibSnprintf(buf, sizeof(buf), "[VITA] HALT: operator new(%zu) FAILED from LR=0x%08x\n", n, (unsigned)__builtin_return_address(0));
		vita_log_write(buf);
		while (1) { sceKernelDelayThread(0x7FFFFFFF); }
	}
		big_track_add(p, n, __builtin_return_address(0), NULL);
	return p;
}
void *operator new[](size_t n) {
	void *p = user_malloc(n);
	if (!p) {
		sceClibPrintf("[VITA] HALT: operator new[](%zu) FAILED from LR=0x%08x\n", n, (unsigned)__builtin_return_address(0));
		char buf[128];
		sceClibSnprintf(buf, sizeof(buf), "[VITA] HALT: operator new[](%zu) FAILED from LR=0x%08x\n", n, (unsigned)__builtin_return_address(0));
		vita_log_write(buf);
		while (1) { sceKernelDelayThread(0x7FFFFFFF); }
	}
		big_track_add(p, n, __builtin_return_address(0), NULL);
	return p;
}
void operator delete(void *p) noexcept { user_free(p); }
void operator delete[](void *p) noexcept { user_free(p); }
void operator delete(void *p, size_t) noexcept { user_free(p); }
void operator delete[](void *p, size_t) noexcept { user_free(p); }

// Newlib reentrant variants — route through mspace
extern "C" void *_malloc_r(struct _reent *r, size_t n) { (void)r; return user_malloc(n); }
extern "C" void _free_r(struct _reent *r, void *p) { (void)r; user_free(p); }
extern "C" void *_calloc_r(struct _reent *r, size_t nmemb, size_t sz) { (void)r; return user_calloc(nmemb, sz); }
extern "C" void *_realloc_r(struct _reent *r, void *p, size_t n) { (void)r; return user_realloc(p, n); }
extern "C" void *_memalign_r(struct _reent *r, size_t align, size_t n) { (void)r; return user_memalign(align, n); }
extern "C" char *_strdup_r(struct _reent *r, const char *s) {
	(void)r;
	size_t len = strlen(s) + 1;
	char *p = (char*)user_malloc(len);
	if (p) memcpy(p, s, len);
	return p;
}

// SDL memory — route through mspace
extern "C" void *SDL_malloc(size_t n) { return user_malloc(n); }
extern "C" void *SDL_calloc(size_t nmemb, size_t size) { return user_calloc(nmemb, size); }
extern "C" void *SDL_realloc(void *p, size_t n) { return user_realloc(p, n); }
extern "C" void SDL_free(void *p) { user_free(p); }

// Bump-allocator helpers (no longer needed, kept for compat)
extern "C" int user_malloc_init(void) { return 0; }
extern "C" int user_malloc_finalize(void) { return 0; }
extern "C" int user_malloc_for_tls_init(void) { return 0; }
extern "C" int user_malloc_for_tls_finalize(void) { return 0; }
extern "C" void *user_malloc_for_tls(size_t n) { return user_malloc(n); }
extern "C" void user_free_for_tls(void *p) { user_free(p); }
extern "C" void *user_reallocalign(void *p, size_t alignment, size_t size) {
	(void)alignment;
	return user_realloc(p, size);
}

// ========== C++ RTTI stubs ==========
namespace __cxxabiv1 {
	class __class_type_info {
	public:
		virtual ~__class_type_info();
		virtual bool __do_catch(const std::type_info *thr_type, void **thr_obj, unsigned outer) const;
		virtual void __do_upcast(const __class_type_info *target, const void *obj, void *&result) const;
	};
	class __si_class_type_info : public __class_type_info {
	public:
		virtual ~__si_class_type_info();
	};
	class __vmi_class_type_info : public __class_type_info {
	public:
		virtual ~__vmi_class_type_info();
	};
}

using namespace __cxxabiv1;

__class_type_info::~__class_type_info() {}
bool __class_type_info::__do_catch(const std::type_info *, void **, unsigned) const { return false; }
void __class_type_info::__do_upcast(const __class_type_info *, const void *, void *&) const {}

__si_class_type_info::~__si_class_type_info() {}
__vmi_class_type_info::~__vmi_class_type_info() {}

// ========== At-exit handlers ==========
#define ATEXIT_MAX_FUNCS 256
static struct { void (*func)(void*); void *arg; void *dso; } atexit_funcs[ATEXIT_MAX_FUNCS];
static size_t atexit_count = 0;

extern "C" int __cxa_atexit(void (*func)(void*), void *arg, void *dso) {
	if (atexit_count >= ATEXIT_MAX_FUNCS) return -1;
	atexit_funcs[atexit_count].func = func;
	atexit_funcs[atexit_count].arg = arg;
	atexit_funcs[atexit_count].dso = dso;
	atexit_count++;
	return 0;
}

extern "C" int __aeabi_atexit(void *arg, void (*func)(void*), void *dso) {
	return __cxa_atexit(func, arg, dso);
}

// ========== Init array runner ==========
extern "C" void __libc_init_array(void) {
	__attribute__((visibility("hidden"))) extern void (*__init_array_start[])(void);
	__attribute__((visibility("hidden"))) extern void (*__init_array_end[])(void);
	__attribute__((visibility("hidden"))) extern void _init(void);

	_init();

	size_t init_count = __init_array_end - __init_array_start;
	for (size_t i = 0; i < init_count; i++) {
		__init_array_start[i]();
	}
}

// ========== BSS zeroing at runtime ==========
// FW 3.65 does NOT zero-fill BSS from LOAD segment headers (p_memsz > p_filesz).
// The kernel maps BSS pages but writes nothing — constructor(0) runs before ALL
// other constructors (including CClockSpeedInit at priority 101) and clears BSS.
//
// CRITICAL: ALL THREE changes below are needed for constructor(0) to work:
// 1. __attribute__((visibility("hidden"))) — WITHOUT this, GCC generates GOT-based
//    access for extern symbols (ldr rx,[pc,#N]; add rx,pc; ldr rx,[rx,#M]). At
//    constructor(0) time the kernel has NOT yet processed SCE_RELA → GOT entries
//    contain file offsets in RX → data abort.
// 2. Simple byte loop instead of sceClibMemset — sceClibMemset is in SceLibKernel;
//    calling across module boundaries at constructor(0) may fail before imports
//    are fully resolved.
// 3. constructor(0) priority — runs before ALL other constructors (CClockSpeedInit
//    at 101, mspace at 101, etc.) so BSS globals are zeroed before first use.
__attribute__((visibility("hidden"))) extern unsigned char __bss_start[];
__attribute__((visibility("hidden"))) extern unsigned char _end[];

__attribute__((constructor(0))) static void force_zero_bss(void) {
	unsigned char *start = __bss_start;
	unsigned char *end = _end;
	if (start < end) {
		unsigned long size = end - start;
		while (size--) {
			*start++ = 0;
		}
	}
	// vita_setup_main_tls() — no-op stub (CP15 TPIDRURW blocked on Vita3K)
	vita_setup_main_tls();
}



// ========== Module loader ==========
__attribute__((constructor(1000))) static void _vita_load_modules(void) {
	{
		char _b[192];
		sceClibSnprintf(_b, sizeof(_b), "[VITA] __bss_start=%p _end=%p bss_size=%d\n",
			&__bss_start, &_end, (int)((uintptr_t)&_end - (uintptr_t)&__bss_start));
		sceClibPrintf("%s", _b); vita_log_write(_b);
		sceClibSnprintf(_b, sizeof(_b), "[VITA] mspace heap: base=%p mspace=%p size=%uMB\n",
			g_mspace_base, g_mspace, (unsigned int)(g_mspace_size >> 20));
		sceClibPrintf("%s", _b); vita_log_write(_b);
	}
}

// ========== vitaGL shader cache path init ==========
// vgl_shader_cache_path is defined in custom_shaders.c (HAVE_SHADER_CACHE only).
// Only write to it if the symbol exists in the linked libvitaGL.a.
#if defined(HAVE_SHADER_CACHE)
extern "C" char vgl_shader_cache_path[256];
__attribute__((constructor(1001))) static void init_shader_cache_path(void) {
	sceClibSnprintf(vgl_shader_cache_path, sizeof(vgl_shader_cache_path),
		"app0:shader_cache");
	sceClibPrintf("[VITA] vgl_shader_cache_path='%s'\n", vgl_shader_cache_path);
	char _b[128];
	sceClibSnprintf(_b, sizeof(_b), "[VITA] vgl_shader_cache_path='%s'", vgl_shader_cache_path);
	vita_log_write(_b);
}
#endif

// ========== SceShaccCg module enumeration ==========
// Lists all loaded modules (READ-ONLY — does NOT load anything).
// Loading happens at runtime from vitashark's shark_init().
__attribute__((constructor(1002))) static void list_loaded_modules(void) {
	char buf[256];

	// List all loaded modules (diagnostic)
	SceUID uids[256];
	SceSize num = 256;
	int ret = sceKernelGetModuleList(0, uids, &num);
	sceClibSnprintf(buf, sizeof(buf),
		"[VITA] modules: %d loaded (ret=%d):", (int)num, ret);
	sceClibPrintf("%s\n", buf); vita_log_write(buf);
	for (SceSize i = 0; i < num && i < 16; i++) {
		SceKernelModuleInfo info;
		memset(&info, 0, sizeof(info));
		info.size = sizeof(info);
		if (sceKernelGetModuleInfo(uids[i], &info) >= 0) {
			sceClibSnprintf(buf, sizeof(buf),
				"[VITA] modules[%d]: modid=%d '%s'", i, (int)uids[i], info.module_name);
			sceClibPrintf("%s\n", buf); vita_log_write(buf);
		}
	}
}

// ========== SceShaccCg detection ==========
// SceShaccCg NOT available on real HW FW 3.65 without libshacccg.suprx loaded.
// Calling sceShaccCg* stubs directly causes PC=0 prefetch abort (unpatched IAT).
// Detection removed. is_shark_online stays GL_FALSE (shark_init returns -1).

// ========== Process exit ==========
static void *g_exit_caller = nullptr;

extern "C" void _Exit(int status) {
	char buf[256];
	if (g_exit_caller) {
		sceClibSnprintf(buf, sizeof(buf),
			"[VITA] _Exit(%d) from exit() caller LR=%p\n",
			status, g_exit_caller);
	} else {
		sceClibSnprintf(buf, sizeof(buf),
			"[VITA] _Exit(%d) from LR=%p (direct call)\n",
			status, __builtin_return_address(0));
	}
	vita_log_write(buf);
	sceKernelExitProcess(status);
	while (1) { sceKernelDelayThread(0x7FFFFFFF); }
}

extern "C" void _exit(int status) {
	g_exit_caller = __builtin_return_address(0);
	_Exit(status);
}
extern "C" void exit(int status) {
	g_exit_caller = __builtin_return_address(0);
	_Exit(status);
}

extern "C" void Sys_Error(const char *fmt, ...) {
	char buf[512];
	va_list args;
	va_start(args, fmt);
	sceClibVsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	vita_log_write("[VITA] Sys_Error: ");
	vita_log_write(buf);
	vita_log_write("\n");
	_Exit(100);
}

extern "C" void abort(void) {
	void *caller = __builtin_return_address(0);
	sceClibPrintf("[VITA] ABORT called from %p\n", caller);
	char buf[128];
	sceClibSnprintf(buf, sizeof(buf), "[VITA] ABORT called from %p\n", caller);
	vita_log_write(buf);
	_Exit(1);
}

// ========== HID stubs ==========
extern "C" int sceHidKeyboardEnumerate(void *info, int count) {
	(void)info; (void)count;
	return 0;
}

extern "C" int sceHidMouseEnumerate(void *info, int count) {
	(void)info; (void)count;
	return 0;
}

extern "C" int sceHidControllerEnumerate(void *info, int count) {
	(void)info; (void)count;
	return 0;
}

// ========== NEON math stubs (referenced by libvitashark.a, not provided by any SDK lib) ==========
extern "C" void matmul4_neon(float *a, float *b, float *c) { (void)a; (void)b; (void)c; }
extern "C" void sincosf_c(float a, float *b, float *c) { (void)a; if(b)*b=0; if(c)*c=0; }
extern "C" void normalize3_neon(float *a) { (void)a; }
extern "C" void normalize4_neon(float *a) { (void)a; }
extern "C" float tanf_neon_hfp(float a) { return 0; }
extern "C" void *sceDmacMemcpy(void *d, const void *s, unsigned int n) { unsigned char *dst=(unsigned char*)d; const unsigned char *src=(const unsigned char*)s; for(unsigned int i=0;i<n;i++) dst[i]=src[i]; return d; }

// ========== Pthread mutex wrappers ==========
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/error.h>
#include <errno.h>

#define MAX_MTX 256
static SceUID mtx_uids[MAX_MTX];
static void *mtx_keys[MAX_MTX];
static SceUID mtx_owner[MAX_MTX];
static int mtx_rec[MAX_MTX];
static int mtx_count = 0;

static int mtx_find_idx(void *key) {
	for (int i = 0; i < mtx_count; i++)
		if (mtx_keys[i] == key) return i;
	return -1;
}

static SceUID mtx_find(void *key) {
	int i = mtx_find_idx(key);
	return (i >= 0) ? mtx_uids[i] : -1;
}

static int mtx_add(void *key, SceUID uid) {
	if (mtx_count >= MAX_MTX) return -1;
	int i = mtx_count++;
	mtx_keys[i] = key;
	mtx_uids[i] = uid;
	mtx_owner[i] = 0;
	mtx_rec[i] = 0;
	return i;
}

extern "C" int __wrap_pthread_mutex_init(void *mutex, const void *attr) {
	(void)attr;
	SceUID uid = sceKernelCreateMutex("pthr_mtx", 0, 0, NULL);
	if (uid < 0) return ENOMEM;
	mtx_add(mutex, uid);
	return 0;
}

extern "C" int __wrap_pthread_mutex_destroy(void *mutex) {
	int i = mtx_find_idx(mutex);
	if (i >= 0) {
		sceKernelDeleteMutex(mtx_uids[i]);
		mtx_keys[i] = NULL;
		mtx_uids[i] = -1;
		mtx_owner[i] = 0;
		mtx_rec[i] = 0;
	}
	return 0;
}

extern "C" int __wrap_pthread_mutex_lock(void *mutex) {
	int i = mtx_find_idx(mutex);
	if (i < 0) {
		SceUID uid = sceKernelCreateMutex("pthr_mtx", 0, 0, NULL);
		if (uid < 0) return EINVAL;
		i = mtx_add(mutex, uid);
		if (i < 0) return EINVAL;
	}
	SceUID tid = sceKernelGetThreadId();
	if (mtx_owner[i] == tid) {
		mtx_rec[i]++;
		return 0;
	}
	int res = sceKernelLockMutex(mtx_uids[i], 1, NULL);
	if (res == 0) {
		mtx_owner[i] = tid;
		mtx_rec[i] = 1;
	}
	return (res == 0) ? 0 : EINVAL;
}

extern "C" int __wrap_pthread_mutex_trylock(void *mutex) {
	int i = mtx_find_idx(mutex);
	if (i < 0) {
		SceUID uid = sceKernelCreateMutex("pthr_mtx", 0, 0, NULL);
		if (uid < 0) return EBUSY;
		i = mtx_add(mutex, uid);
		if (i < 0) return EBUSY;
	}
	SceUID tid = sceKernelGetThreadId();
	if (mtx_owner[i] == tid) {
		mtx_rec[i]++;
		return 0;
	}
	int res = sceKernelTryLockMutex(mtx_uids[i], 1);
	if (res == 0) {
		mtx_owner[i] = tid;
		mtx_rec[i] = 1;
	}
	return (res == 0) ? 0 : EBUSY;
}

extern "C" int __wrap_pthread_mutex_unlock(void *mutex) {
	int i = mtx_find_idx(mutex);
	if (i < 0) return EINVAL;
	SceUID tid = sceKernelGetThreadId();
	if (mtx_owner[i] == tid && mtx_rec[i] > 1) {
		mtx_rec[i]--;
		return 0;
	}
	int res = sceKernelUnlockMutex(mtx_uids[i], 1);
	if (res == 0) {
		mtx_owner[i] = 0;
		mtx_rec[i] = 0;
	}
	return (res == 0) ? 0 : EINVAL;
}

// ========== pthread_create / pthread_join wrappers ==========
// Vita3K CP15 TPIDRURW is blocked in user mode. Newlib pthread TLS requires
// per-thread data via vitasdk_get_tls_data(), but a shared static buffer causes
// cleanup handler corruption (pte_callUserDestroyRoutines crash).
// Solution: run thread functions synchronously in the calling thread.
// This eliminates ALL threading — everything runs single-threaded on main thread.
// pthread_cond_timedwait/sem_wait etc still work because they're called from
// the same thread context.

extern "C" int __real_pthread_create(void *thread, const void *attr,
	void *(*start_routine)(void *), void *arg);

extern "C" int __wrap_pthread_create(void *thread, const void *attr,
	void *(*start_routine)(void *), void *arg)
{
	// Don't create a real thread — Vita3K can't do per-thread TLS.
	// Return success so the engine proceeds without background threads.
	(void)attr; (void)start_routine; (void)arg;
	if (thread) *(unsigned int *)thread = 0xDEAD;
	return 0;
}

extern "C" int __real_pthread_join(void *thread, void **retval);

extern "C" int __wrap_pthread_join(void *thread, void **retval)
{
	if (retval) *retval = nullptr;
	return 0;
}

// ========== SDL GL wrappers ==========
// On Vita, vitaGL handles all GL state internally via vglInitExtended.
// SDL's OSMesa GL driver is not available, so __real SDL_GL_CreateContext
// always returns NULL.  We bypass __real entirely and return a dummy context
// that satisfies the engine's checks.  SDL_GL_MakeCurrent returns success
// without calling __real (vitaGL doesn't need MakeCurrent — it's implicit).
// gGL->glXxx function pointers are initialized via vglGetProcAddress (not SDL).
// SDL_GL_SwapWindow calls vglSwapBuffers directly.

static int s_vita_gl_context = 0x474C5F56;  // "GL_V" magic marker

extern "C" void *__wrap_SDL_GL_CreateContext(void *window) {
	// Do NOT call __real — OSMesa not available on Vita.
	// vitaGL manages GL state internally after vglInitExtended.
	vita_log_write("[VITA] SDL_GL_CreateContext: returning vitaGL context\n");
	return (void*)&s_vita_gl_context;
}

extern "C" int __wrap_SDL_GL_MakeCurrent(void *window, void *ctx) {
	// Do NOT call __real — vitaGL doesn't need explicit MakeCurrent.
	// GL state is managed internally by vitaGL after vglInitExtended.
	if (!ctx) return 1;
	return 0;  // success
}

extern "C" void __wrap_SDL_GL_SetAttribute(int attr, int value) {
}

extern "C" int __wrap_SDL_GL_GetAttribute(int attr, int *value) {
	return 0;
}

extern "C" void __wrap_SDL_GL_SwapWindow(void *window) {
	(void)window;
	vglSwapBuffers(0);
}

extern "C" int __wrap_SDL_GL_SetSwapInterval(int interval) {
	return 0;
}

extern "C" int __wrap_SDL_GL_GetSwapInterval(void) {
	return 0;
}

extern "C" void __wrap_SDL_GL_DeleteContext(void *context) {
}
