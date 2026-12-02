/*
 * sweetgpu-test: the first GPU work submitted from user space on surya (patch 0168's SweetGPUUserClient).
 *
 * Runs the same three draws as the kernel's G12-G14 (tools/g12gen's SweetG12Stream.h: hakios-metal's encoder,
 * tri_flat / tri_color / tri_tex), but from a process: each buffer comes from Alloc and is mapped here with
 * IOConnectMapMemory64, every address in the stream and the state table that points into one of the kernel's
 * buffers is moved to this process's buffer, then Submit and Wait, and the target is checked pixel by pixel.
 *
 *   sweetgpu-test        all three        sweetgpu-test 0|1|2   one of them
 *   sweetgpu-test loop N  all three N times, every buffer freed and allocated again (0169): a TLB that kept
 *                         an old page would show up as wrong pixels in a later round
 *   sweetgpu-test msm [loop N | 0|1|2]   the same draws through 0170's HakiosGPU service and the msm_drm struct
 *                         ABI that hakios-metal and Turnip's Darwin KMD speak: GET_PARAM, GEM_NEW + GEM_INFO(IOVA),
 *                         map, GEM_SUBMIT (bos + one CMD_BUF), WAIT_FENCE, GEM_CLOSE
 *
 * Freestanding (built on Linux like suryablur: tools/sweetgpu-test/build.sh), ad-hoc signed.
 */
#include <stdint.h>
#include <stddef.h>

typedef int kern_return_t;
typedef unsigned int mach_port_t;
typedef mach_port_t io_object_t, io_service_t, io_connect_t;
typedef const void *CFDictionaryRef;
typedef uint64_t mach_vm_address_t, mach_vm_size_t;

extern int printf(const char *, ...);
extern mach_port_t mach_task_self_;
extern CFDictionaryRef IOServiceMatching(const char *name);
extern io_service_t IOServiceGetMatchingService(mach_port_t mainPort, CFDictionaryRef matching);
extern kern_return_t IOServiceOpen(io_service_t service, mach_port_t owningTask, uint32_t type, io_connect_t *connect);
extern kern_return_t IOServiceClose(io_connect_t connect);
extern kern_return_t IOConnectCallScalarMethod(io_connect_t connection, uint32_t selector, const uint64_t *input,
    uint32_t inputCnt, uint64_t *output, uint32_t *outputCnt);
extern kern_return_t IOConnectMapMemory64(io_connect_t connect, uint32_t memoryType, mach_port_t intoTask,
    mach_vm_address_t *atAddress, mach_vm_size_t *ofSize, uint32_t options);
extern kern_return_t IOConnectUnmapMemory64(io_connect_t connect, uint32_t memoryType, mach_port_t fromTask,
    mach_vm_address_t atAddress);
extern kern_return_t IOObjectRelease(io_object_t object);
extern kern_return_t IOConnectCallStructMethod(io_connect_t connection, uint32_t selector, const void *input,
    size_t inputSize, void *output, size_t *outputSize);

/* msm_drm UAPI (linux include/uapi/drm/msm_drm.h); the selector is the ioctl number */
struct msm_timespec { int64_t sec, nsec; };
struct msm_param { uint32_t pipe, param; uint64_t value; uint32_t len, pad; };
struct msm_gem_new { uint64_t size; uint32_t flags, handle; };
struct msm_gem_info { uint32_t handle, info; uint64_t value; uint32_t len, pad; };
struct msm_submit_bo { uint32_t flags, handle; uint64_t presumed; };
struct msm_submit_cmd { uint32_t type, submit_idx, submit_offset, size, pad, nr_relocs; uint64_t relocs; };
struct msm_gem_submit {
	uint32_t flags, fence, nr_bos, nr_cmds;
	uint64_t bos, cmds;
	int32_t fence_fd;
	uint32_t queueid;
	uint64_t in_syncobjs, out_syncobjs;
	uint32_t nr_in_syncobjs, nr_out_syncobjs, syncobj_stride, pad;
};
struct msm_wait_fence { uint32_t fence, flags; struct msm_timespec timeout; uint32_t queueid; };
struct drm_gem_close { uint32_t handle, pad; };

#include "SweetG12Stream.h"

struct buf { uint64_t handle, gpuva, size; volatile uint32_t *cpu; };

static io_connect_t conn;
static int verbose = 1;
static int msm = 0;                     /* 1: HakiosGPU + msm_drm struct calls */

static kern_return_t scall(uint32_t sel, void *io, size_t size)
{
	size_t out = size;
	return IOConnectCallStructMethod(conn, sel, io, size, io, &out);
}

static kern_return_t call(uint32_t sel, const uint64_t *in, uint32_t nin, uint64_t *out, uint32_t nout)
{
	uint32_t n = nout;
	return IOConnectCallScalarMethod(conn, sel, in, nin, out, &n);
}

static int alloc(uint64_t size, struct buf *b)
{
	kern_return_t kr;
	if (msm) {
		struct msm_gem_new gn = { size, 0, 0 };
		kr = scall(0x42, &gn, sizeof(gn));
		if (kr != 0) {
			printf("  GEM_NEW(%llu) failed: 0x%x\n", (unsigned long long)size, kr);
			return -1;
		}
		struct msm_gem_info gi = { gn.handle, 1 /* GET_IOVA */, 0, 0, 0 };
		kr = scall(0x43, &gi, sizeof(gi));
		if (kr != 0) {
			printf("  GEM_INFO(IOVA) failed: 0x%x\n", kr);
			return -1;
		}
		b->handle = gn.handle;
		b->gpuva = gi.value;
		b->size = (size + 0x3fffu) & ~(uint64_t)0x3fffu;
	} else {
		uint64_t in[1] = { size }, out[3] = { 0, 0, 0 };
		kr = call(1, in, 1, out, 3);
		if (kr != 0) {
			printf("  Alloc(%llu) failed: 0x%x\n", (unsigned long long)size, kr);
			return -1;
		}
		b->handle = out[0];
		b->gpuva = out[1];
		b->size = out[2];
	}
	mach_vm_address_t at = 0;
	mach_vm_size_t len = 0;
	kr = IOConnectMapMemory64(conn, (uint32_t)b->handle, mach_task_self_, &at, &len, 1 /* kIOMapAnywhere */);
	if (kr != 0 || len < b->size) {
		printf("  map of buffer %llu failed: 0x%x (len %llu)\n", (unsigned long long)b->handle, kr, (unsigned long long)len);
		return -1;
	}
	b->cpu = (volatile uint32_t *)(uintptr_t)at;
	return 0;
}

static void release(struct buf *b)
{
	if (b->cpu == 0) return;
	IOConnectUnmapMemory64(conn, (uint32_t)b->handle, mach_task_self_, (mach_vm_address_t)(uintptr_t)b->cpu);
	kern_return_t kr;
	if (msm) {
		struct drm_gem_close cl = { (uint32_t)b->handle, 0 };
		kr = scall(0x09, &cl, sizeof(cl));
	} else {
		uint64_t in[1] = { b->handle };
		kr = call(4, in, 1, 0, 0);
	}
	if (kr != 0) printf("  Free(%llu) failed: 0x%x\n", (unsigned long long)b->handle, kr);
	b->cpu = 0;
}

/* the kernel's buffers of one case, and where this process put them */
struct reloc { uint32_t from, size; uint64_t to; };

static uint32_t relocate(uint32_t w, const struct reloc *r, int n)
{
	for (int i = 0; i < n; i++) {
		if (w >= r[i].from && w - r[i].from < r[i].size) {
			return (uint32_t)(r[i].to + (w - r[i].from));
		}
	}
	return w;
}

static int run(uint32_t c)
{
	const struct g12_case *k = &g12_cases[c];
	const char *name = c == 0 ? "flat triangle" : c == 1 ? "interpolated colours" : "textured quad";
	if (verbose) printf("case %u (%s): %u stream words\n", c, name, k->nstream);
	struct buf vs = {0}, fs = {0}, table = {0}, target = {0}, stream = {0}, tex = {0};
	int result = 1;
	if (alloc(0x1000, &vs) || alloc(0x1000, &fs) || alloc(0x2000, &table) || alloc(0x4000, &target) ||
	    alloc(k->nstream * 4u, &stream) || (k->kind == 2 && alloc(0x1000, &tex))) {
		goto out;
	}
	struct reloc r[5] = {
		{ k->vs_va, 0x1000, vs.gpuva }, { k->fs_va, 0x1000, fs.gpuva }, { k->table_va, 0x2000, table.gpuva },
		{ k->target_va, 0x4000, target.gpuva }, { G12_TEX_VA, 0x1000, k->kind == 2 ? tex.gpuva : 0 },
	};
	const int nr = k->kind == 2 ? 5 : 4;
	unsigned moved = 0;
	for (uint32_t i = 0; i < k->nvs; i++) vs.cpu[i] = k->vs[i];
	for (uint32_t i = 0; i < k->nfs; i++) fs.cpu[i] = k->fs[i];
	for (uint32_t i = 0; i < k->ntable; i++) {
		uint32_t w = relocate(k->table[i], r, nr);
		moved += w != k->table[i];
		table.cpu[i] = w;
	}
	for (uint32_t i = 0; i < k->nstream; i++) {
		uint32_t w = relocate(k->stream[i], r, nr);
		moved += w != k->stream[i];
		stream.cpu[i] = w;
	}
	if (k->kind == 2) {
		for (uint32_t i = 0; i < sizeof(g12_texwords) / 4u; i++) tex.cpu[i] = g12_texwords[i];
	}
	if (verbose) printf("  buffers: vs 0x%08llx fs 0x%08llx table 0x%08llx target 0x%08llx stream 0x%08llx; %u addresses moved\n",
	    (unsigned long long)vs.gpuva, (unsigned long long)fs.gpuva, (unsigned long long)table.gpuva,
	    (unsigned long long)target.gpuva, (unsigned long long)stream.gpuva, moved);

	uint64_t seq = 0, fence = 0;
	kern_return_t kr;
	if (msm) {
		/* every buffer the draw touches goes in the BO list; the stream is the one CMD_BUF */
		struct buf *all[6] = { &vs, &fs, &table, &target, &tex, &stream };
		struct msm_submit_bo bos[6];
		uint32_t nb = 0;
		for (int i = 0; i < 6; i++) {
			if (all[i]->cpu == 0) continue;
			bos[nb].flags = 3; /* READ | WRITE */
			bos[nb].handle = (uint32_t)all[i]->handle;
			bos[nb].presumed = all[i]->gpuva;
			nb++;
		}
		struct msm_submit_cmd cmd = { 1 /* CMD_BUF */, nb - 1u, 0, k->nstream * 4u, 0, 0, 0 };
		struct msm_gem_submit gs = { 0 };
		gs.nr_bos = nb;
		gs.nr_cmds = 1;
		gs.bos = (uint64_t)(uintptr_t)bos;
		gs.cmds = (uint64_t)(uintptr_t)&cmd;
		gs.fence_fd = -1;
		kr = scall(0x46, &gs, sizeof(gs));
		if (kr != 0) {
			printf("  GEM_SUBMIT failed: 0x%x\n", kr);
			goto out;
		}
		seq = gs.fence;
		struct msm_wait_fence wf = { gs.fence, 0, { 2, 0 }, 0 };
		kr = scall(0x47, &wf, sizeof(wf));
		struct msm_param tp = { 0, 5 /* TIMESTAMP */, 0, 0, 0 };
		scall(0x40, &tp, sizeof(tp));
		fence = tp.value;
	} else {
		uint64_t in[2] = { stream.gpuva, k->nstream };
		kr = call(2, in, 2, &seq, 1);
		if (kr != 0) {
			printf("  Submit failed: 0x%x\n", kr);
			goto out;
		}
		uint64_t win[2] = { seq, 2000 };
		kr = call(3, win, 2, &fence, 1);
	}
	if (verbose || kr != 0)
		printf("  Submit -> seq %llu; Wait -> 0x%x, fence %llu\n", (unsigned long long)seq, kr, (unsigned long long)fence);
	if (kr != 0) {
		goto out;
	}
	const uint32_t npx = 64u * 64u;
	uint32_t lit = 0, first = 0, other = 0, steps = 0, intex = 0, used = 0;
	for (uint32_t i = 0; i < npx; i++) {
		uint32_t v = target.cpu[i];
		if (v == 0) continue;
		lit++;
		if (first == 0) first = v;
		if (v != first) other++;
		if ((i % 64u) != 0 && v != target.cpu[i - 1]) steps++;
		for (uint32_t t = 0; t < 16u; t++) {
			if (v == g12_texels[t]) { intex++; used |= 1u << t; break; }
		}
	}
	int pass;
	if (k->kind == 0) {
		pass = lit == 2016u && other == 0;
		if (verbose || !pass) printf("  lit %u/4096, one colour 0x%08x, %u other\n", lit, first, other);
	} else if (k->kind == 1) {
		pass = lit == npx && steps > 1000u;
		if (verbose || !pass) printf("  lit %u/4096, %u colour changes along rows, corners 0x%08x 0x%08x 0x%08x 0x%08x\n", lit, steps,
		    target.cpu[0], target.cpu[63], target.cpu[63 * 64], target.cpu[npx - 1]);
	} else {
		uint32_t nused = 0;
		for (uint32_t t = 0; t < 16u; t++) nused += (used >> t) & 1u;
		pass = lit == npx && intex == lit && nused >= 4u;
		if (verbose || !pass) printf("  lit %u/4096, %u are texels, %u/16 texels used\n", lit, intex, nused);
	}
	for (uint32_t cy = 0; verbose && cy < 8u; cy++) {
		char line[17];
		for (uint32_t cx = 0; cx < 16u; cx++) {
			uint32_t v = target.cpu[(cy * 8u + 4u) * 64u + cx * 4u + 2u];
			line[cx] = v == 0 ? '.' : "0123456789abcdef"[((v >> 4) ^ (v >> 12) ^ (v >> 20)) & 15u];
		}
		line[16] = 0;
		printf("  |%s|\n", line);
	}
	if (verbose || !pass) printf("  %s\n", pass ? "PASS - drawn by the GPU from user space" : "FAIL - see the lines above");
	result = pass ? 0 : 1;
out:
	release(&vs); release(&fs); release(&table); release(&target); release(&stream); release(&tex);
	return result;
}

int main(int argc, char **argv)
{
	if (argc > 1 && argv[1][0] == 'm') {            /* msm ...: the rest as usual, through HakiosGPU */
		msm = 1;
		argc--;
		argv++;
	}
	io_service_t svc = IOServiceGetMatchingService(0, IOServiceMatching(msm ? "HakiosGPU" : "SweetGPU"));
	if (svc == 0) {
		printf(msm ? "no HakiosGPU service (kernel without 0170, or the GPU chain did not reach G10)\n"
		           : "no SweetGPU service (kernel without 0168, or the GPU chain did not reach G10)\n");
		return 2;
	}
	kern_return_t kr = IOServiceOpen(svc, mach_task_self_, 0, &conn);
	IOObjectRelease(svc);
	if (kr != 0) {
		printf("IOServiceOpen failed: 0x%x\n", kr);
		return 2;
	}
	uint64_t info[6] = { 0, 0, 0, 0, 0, 0 };
	if (msm) {
		static const uint32_t ids[] = { 1, 3, 2, 6, 5, 0x10, 0x12, 0x13 };
		static const char *names[] = { "GPU_ID", "CHIP_ID", "GMEM_SIZE", "GMEM_BASE", "TIMESTAMP",
		                               "HIGHEST_BANK_BIT", "UBWC_SWIZZLE", "MACROTILE_MODE" };
		int bad = 0;
		for (int i = 0; i < 8; i++) {
			struct msm_param p = { 0, ids[i], 0, 0, 0 };
			kr = scall(0x40, &p, sizeof(p));
			printf("HakiosGPU: GET_PARAM %-16s 0x%x -> 0x%llx\n", names[i], kr, (unsigned long long)p.value);
			bad |= kr != 0;
		}
		struct msm_param p = { 0, 1, 0, 0, 0 };
		scall(0x40, &p, sizeof(p));
		if (bad || p.value != 618u) {
			printf("FAIL: GET_PARAM\n");
			return 2;
		}
		info[0] = 1;
	} else {
		kr = call(0, 0, 0, info, 6);
		printf("SweetGPU: Info 0x%x: ready %llu chip 0x%08llx window 0x%08llx (%llu KiB) free %llu KiB fence %llu\n", kr,
		    (unsigned long long)info[0], (unsigned long long)info[1], (unsigned long long)info[2],
		    (unsigned long long)info[5] / 1024u, (unsigned long long)info[3] / 1024u, (unsigned long long)info[4]);
		if (kr != 0 || info[0] != 1) {
			return 2;
		}
	}
	int failed = 0, ran = 0;
	if (argc > 1 && argv[1][0] == 'l') {             /* loop N */
		uint32_t rounds = 0;
		for (const char *p = argc > 2 ? argv[2] : "10"; *p >= '0' && *p <= '9'; p++) rounds = rounds * 10u + (uint32_t)(*p - '0');
		verbose = 0;
		for (uint32_t r = 0; r < rounds; r++) {
			int f = 0;
			for (uint32_t c = 0; c < G12_NCASES; c++) {
				f += run(c);
				ran++;
			}
			failed += f;
			if (!msm) call(0, 0, 0, info, 6);
			printf("round %u/%u: %s, window free %llu KiB, fence %llu\n", r + 1, rounds, f ? "FAIL" : "pass",
			    (unsigned long long)info[3] / 1024u, (unsigned long long)info[4]);
		}
	} else {
		for (uint32_t c = 0; c < G12_NCASES; c++) {
			if (argc > 1 && (uint32_t)(argv[1][0] - '0') != c) continue;
			failed += run(c);
			ran++;
		}
	}
	printf("%s: %d of %d draws from user space passed%s\n", failed ? "FAIL" : "ALL PASS", ran - failed, ran,
	    msm ? " (HakiosGPU msm_drm)" : "");
	IOServiceClose(conn);
	return failed ? 1 : 0;
}
