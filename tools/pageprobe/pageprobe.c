/*
 * pageprobe: does mapping a signed Mach-O make the kernel call cs_invalid_page, and for which page?
 *
 *   pageprobe FILE            map FILE PROT_READ|PROT_EXEC, touch every page, compare with pread()
 *   pageprobe FILE ro         same, PROT_READ only
 *   pageprobe FILE dlopen     dlopen(FILE) like the Metal loader does (runs the image's initialisers)
 *
 * Prints this process's code-signing status (csops CS_OPS_STATUS) before and after, so a lost CS_VALID is visible,
 * plus the mapping address: the kernel's "CODE SIGNING: cs_invalid_page(0xADDR)" console line minus the base is the
 * offset into the file.
 */
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

extern int csops(pid_t pid, unsigned int ops, void *useraddr, size_t usersize);
#define CS_OPS_STATUS 0
#define CS_VALID 0x00000001u
#define CS_HARD 0x00000100u
#define CS_KILL 0x00000200u
#define CS_RESTRICT 0x00000800u
#define CS_ENFORCEMENT 0x00001000u
#define CS_REQUIRE_LV 0x00002000u
#define CS_GET_TASK_ALLOW 0x00000004u
#define CS_PLATFORM_BINARY 0x04000000u

static sigjmp_buf jb;
static volatile sig_atomic_t in_probe;
static void on_sig(int s) { if (in_probe) siglongjmp(jb, s); _exit(128 + s); }

static void cs_status(const char *tag)
{
	uint32_t st = 0;
	int r = csops(getpid(), CS_OPS_STATUS, &st, sizeof st);
	printf("csops[%s]: r=%d errno=%d status=0x%08x%s%s%s%s%s%s%s\n", tag, r, r ? errno : 0, st,
	       st & CS_VALID ? " VALID" : " not-VALID", st & CS_KILL ? " KILL" : "", st & CS_HARD ? " HARD" : "",
	       st & CS_ENFORCEMENT ? " ENFORCEMENT" : "", st & CS_REQUIRE_LV ? " REQUIRE_LV" : "",
	       st & CS_GET_TASK_ALLOW ? " GET_TASK_ALLOW" : "", st & CS_PLATFORM_BINARY ? " PLATFORM" : "");
	fflush(stdout);
}

int main(int argc, char **argv)
{
	if (argc < 2) { fprintf(stderr, "usage: %s FILE [ro|dlopen]\n", argv[0]); return 2; }
	const char *path = argv[1];
	int mode_ro = argc > 2 && !strcmp(argv[2], "ro");
	int mode_dl = argc > 2 && !strcmp(argv[2], "dlopen");
	setvbuf(stdout, NULL, _IOLBF, 0);
	printf("pageprobe pid %d file %s mode %s pagesize %ld\n", getpid(), path, mode_dl ? "dlopen" : mode_ro ? "ro" : "rx", (long)getpagesize());
	cs_status("start");

	if (mode_dl) {
		void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
		printf("dlopen -> %p %s\n", h, h ? "" : dlerror());
		cs_status("after-dlopen");
		return h ? 0 : 1;
	}

	int fd = open(path, O_RDONLY);
	if (fd < 0) { printf("open: %s\n", strerror(errno)); return 1; }
	struct stat sb;
	fstat(fd, &sb);
	size_t size = (size_t)sb.st_size, pg = (size_t)getpagesize();
	size_t maplen = (size + pg - 1) / pg * pg;
	unsigned char *ref = malloc(size);
	size_t got = 0;
	while (got < size) { ssize_t n = pread(fd, ref + got, size - got, (off_t)got); if (n <= 0) break; got += (size_t)n; }
	printf("size %zu (0x%zx) read %zu, %zu pages of %zu\n", size, size, got, maplen / pg, pg);

	int prot = PROT_READ | (mode_ro ? 0 : PROT_EXEC);
	unsigned char *m = mmap(NULL, maplen, prot, MAP_PRIVATE, fd, 0);
	if (m == MAP_FAILED) { printf("mmap(prot %d): %s\n", prot, strerror(errno)); cs_status("after-failed-mmap"); return 1; }
	printf("mapped at %p len 0x%zx prot %d\n", (void *)m, maplen, prot);

	signal(SIGBUS, on_sig); signal(SIGSEGV, on_sig); signal(SIGILL, on_sig);
	size_t bad = 0, faults = 0, shown = 0;
	for (size_t i = 0; i < maplen / pg; i++) {
		size_t off = i * pg, len = (size > off ? size - off : 0);
		if (len > pg) len = pg;
		int sig = 0;
		if (!(sig = sigsetjmp(jb, 1))) {
			in_probe = 1;
			volatile unsigned char c = m[off];
			(void)c;
			int diff = len && memcmp(m + off, ref + off, len) != 0;
			in_probe = 0;
			if (diff) { bad++; if (shown++ < 40) printf("PAGE %zu (file off 0x%zx, addr %p) CONTENT DIFFERS from pread\n", i, off, (void *)(m + off)); }
		} else {
			in_probe = 0;
			faults++;
			if (shown++ < 40) printf("PAGE %zu (file off 0x%zx, addr %p) SIGNAL %d\n", i, off, (void *)(m + off), sig);
		}
		if (i == 0 || i == 1) { char t[32]; snprintf(t, sizeof t, "after-page-%zu", i); cs_status(t); }
	}
	printf("done: %zu pages, %zu content-differs, %zu faulted\n", maplen / pg, bad, faults);
	cs_status("end");
	return 0;
}
