# Session notes 2026-12-06 (Metal fence-sync on the cabd902 bundle)

Stopped for the night at the user's call. Nothing was installed after the last revert.

## Phone state (left untouched at the end)
- Live bundle: cabd902, `HakiosMetal` 16094960 bytes, `libvulkan_freedreno.dylib` 17276816 bytes. UI works, with
  the known dock black blobs and Settings cutout/ghost-text glitches.
- Kernel: 0197, from `shim/out/shim-boot-surya-test5-cpu8.img` (CI run 47694593006), as stated by the user.
- Backup: `/var/root/HakiosMetal.bundle.cabd902-pre-fence.bak`. Do not touch. An older
  `/var/root/HakiosMetal.bundle.vayu-cabd902.bak` also exists.
- `/var/local/mtl2-env` = `SWEET_MTL2_MAX_INFLIGHT=2` (the reverted bundle ignores it; harmless).
- `/var/local/mtl2-tu-debug` = `noubwc,flushall`.
- Staged on the phone, unused: `/var/root/HakiosMetal` and `/var/root/libvulkan_freedreno.dylib`
  (the fence-sync-WITHOUT-0200 build, 16095280 / 17276816 bytes). Do not install these; they are the black-screen build.

## What we learned
Observed:
- Fence-sync build (cabd902 + a9a21fa fence-sync port, no 0200) gave a black screen in both configs:
  `SWEET_MTL2_MAX_INFLIGHT=0` and `=2`. Reverted each time with the backup; UI came back.
- The surya kernel has no 0x7e (HAKIOS_SURFACE): 0170 says "Not yet: HAKIOS_SURFACE (0x7e)", SURYA_NOTES
  says "0x7e not implemented yet", and `externalMethod`'s `default:` returns `kIOReturnUnsupported` (0xe00002c7).
- Surya imports IOSurfaces through 0x7b (0174 takes the pages from the caller's page tables). Turnip patch 0200
  made Turnip try 0x7b first for every import, with 0x7e as fallback.
- 932ebad dropped 0200 ("redundant", on the assumption that vayu's 0x7d from a9a21fa replaces it). cabd902 has no
  0x7d, so any cabd902 Turnip built after 932ebad has no working IOSurface import path on surya.
- The live HakiosMetal differs from the 12-02 CI build (22e6ddf, which had 0200) by only 80 bytes.
- 0x7d aliases 0x7b with the same 24-byte struct (0197), so the alias itself is layout-compatible.
- Surya `sgu_hk_submit` (0170): validates each BO handle/owner, fences only BOs with READ/WRITE flags. Cache
  maintenance on imported buffers is OFF unless boot-arg `sweetgpuflush=1` (0178; it made commit-to-complete 1.8 s mean).

Inferred, NOT verified:
- That the a9a21fa failure (`BoImport failed 0xe00002c7`, "HostMemory NotRepresentable") was IOSurface imports going to
  0x7e, not host memory. It fits all the code, but was not seen directly in a log with the new-process lines isolated.
- That the fence-sync black screens were the same missing-0200 problem and say nothing about the fence-sync logic.
  The fence-sync code only ran in a build that cannot import surfaces, so it is untested on surya.
- That the live Turnip dylib contains 0200 (byte comparison of the dylib was inconclusive).

Retractions: my earlier ctc comparisons and "0 failures in the log" claims used `tail -500` windows that mostly held the
previous process's lines (only about 34 lines were from the new process). Do not rely on them. Filter by the new pid.

## Build state
- CI run 47708534543 (metal-surya, dispatched on `surya` @ 603b803, vayu_ref = cabd902155f059c2c22358024c8a3c098b1e2560,
  default repo Jagaimozito/ios-vayu, bundle=true): **success**. The log shows the checkout at cabd902 and
  `0200-surya-hakios-host-memory-import.patch` copied into the Turnip patches.
- Artifacts downloaded, NOT installed: `~/ios-vayu-fence/out/cabd902-plus-0200/metal-surya/HakiosMetal.bundle/`
  (`HakiosMetal` 16094960, `libvulkan_freedreno.dylib` 17276816 bytes).
- Earlier run 47706388607 (fence-sync, no 0200): success as a build; black on the phone. Artifacts in `~/ios-vayu-fence/out/metal-surya/`.

## Repo state
- origin/surya = 603b803: ca222de (workflow `vayu_repo` input) + restored 0200 (from 22e6ddf, unchanged). 932ebad (0197, no 0200) is its ancestor.
- Fork android-a5y7lte/ios-vayu: branch `cabd902-fence-sync` at 9456269 (fence-sync port, source only). Its default branch is a small tree, not a mirror of vayu.
- Worktrees: `~/ios-surya` stale and diverged (local 18df16b vs origin/surya; left as is), `~/ios-surya-wf` (workflow/0200 edits, branches
  metal-vayu-repo-input and metal-0200-restore), `~/ios-vayu-fence` (fence-sync), `~/ios-vayu` clean.
- The Turnip port was regenerated against Mesa 85fda3b3 + UniXNU patches in the session scratchpad, not in the repo.

## Next-session options, in order
a. Install the plain cabd902+0200 build (the artifacts above); expect the UI to return to the known glitchy baseline.
   If it differs from the live bundle (black, or new errors), that tells us what 0200 really does.
b. Then build cabd902 + 0200 + fence-sync (vayu_repo=android-a5y7lte/ios-vayu, vayu_ref=945626923cd9ce94293b4db05ff1b9a705215648;
   0200 now ships from origin/surya) and retest for glitch reduction. Check that 0200 applies on top of the regenerated 0102 (it applied on plain cabd902's).
c. If (b) still goes black: check whether the fence-sync's extra BOs need `sweetgpuflush=1` for the kernel cache maintenance
   to fire. Beware: it flushes per submit under the lock and was disabled for 1.8 s commit-to-complete.
Always: install via staging, re-read the backboardd pid from `ps` right before the kill (phone has no `awk`), and use finite
log slices filtered by the new pid.

## Wi-Fi survey headline (separate track, read-only research; details were in the chat)
- Surya/ios-sweet have no Wi-Fi code and no `/dev/pmem` kernel patch (guacamole's 0138 + `sweetpmem=1`); only a Bluetooth/WCN3990 groundwork note.
- The working lineage is `wland` (userland WCN3990 bring-up through the modem): NWylynko/ios-flame (Pixel 4) -> coreycusick/ios-guacamole
  (OnePlus 7 Pro) -> Jagaimozito/ios-vayu (README: joins work). Needs on surya: 0138-style pmem + RPMh patch, modem PAS boot, rmtfs/modem firmware from the
  phone's own partitions, device-tree/board-data work (WCN3998 board data not checked).
- minhtritt1996/UniXNU-picasso (SM7250, WCN399x SNOC/ath10k) has a separate in-kernel Linux-ath10k port with its own docs; the closest non-wland reference.
  Mainline `ath10k/snoc.c` binds `qcom,wcn3990-wifi`; no WCN3998-specific ath10k code was found.

## 2026-12-08: option (a) done
- RAM-booted shim-boot-surya-test5-cpu8.img; installed plain cabd902+0200 (CI 47708534543), checksums verified, respring.
- Eye test (user): homescreen up; dock still shows some fast glitches. Settings not reported. Log since respring: no refusals/DeviceLost.
- This confirms 0200 is required: cabd902 without it was black, with it the UI is back.
- Backup of the previous bundle: /var/root/HakiosMetal.bundle.cabd902-plus-0200-prev.bak (.cabd902-pre-fence.bak untouched).
- The fence-sync port (9456269) must NOT be built as is: its dw_surf_register sits on the 0x7e path, which 0200 bypasses
  (0x7b returns first), so the Turnip half is dead code on surya. Surya's submit also ignores flags=0 extra BOs.
- Eye test addendum (user): Settings also shows the same fast flicker; not worse than before, not gone.
- 2026-12-08: built shim/out/shim-boot-surya-test5-cpu8-syncsubmit.img = current image's cmdline + sweetmtlsyncsubmit=1,
  0197 kernel from CI 47694593006. Method verified: same args reproduce the current image except mkadt's 64-byte random seed.
  Built in a scratch copy; shim-boot-surya-test5-cpu8.img untouched. NOT booted yet.
- 2026-12-08: sweetmtlsyncsubmit=1 boot (switch confirmed active in the log): flicker UNCHANGED (user).
- Source finding (read, not yet tested): live cabd902 flushSurfaces() skips any surface whose IOSurface seed is unchanged,
  and it is used both at commit (clean) and in finish() (invalidate), so the post-GPU invalidate is normally skipped and a
  surface written without a seed bump is never cleaned again. Newer vayu (a9a21fa, SWEET_MTL2_FLUSH comment) flushes
  every surface every time by default (mode 0) and notes the seed shortcut can stripe Settings' icons. Kernel flush off (0178).
- User: syncsubmit boot felt the same as baseline (no slowdown or speedup).
- 2026-12-08: flush test built: fork branch cabd902-flush-all @ ea2d4a3 (plain cabd902 + flush every surface every time;
  SWEET_MTL2_SEED_SKIP=1 restores old), CI 48089669100 success, artifacts ~/ios-vayu-flush/out/flush-all/. Staged on phone at
  /var/root/stage-flush-all/, backup /var/root/HakiosMetal.bundle.flush-test-prev.bak. NOT installed yet.
- 2026-12-08: flush test installed and confirmed active: flicker UNCHANGED, and it felt SLOWER (user). Frontend surface
  flushing as the flicker cause: not supported. Reverted from .flush-test-prev.bak; live HakiosMetal = cabd902+0200 (sha256).
- Re-read the 12-06 glitch photos (older 0191 build): hard-edged rectangles; Settings shows two scroll positions side by side.
  GUESS: surface read/presented while the GPU is still rendering its tiles. Not tested. syncsubmit only waited for "scheduled".
- 2026-12-08: applied TU_DEBUG sysmem (noubwc,flushall,sysmem; old line saved in /var/local/mtl2-tu-debug.pre-sysmem), respring. Eye test pending. (The "unchanged, slower bit" reply before this was on the restored baseline.)
- 2026-12-08: sysmem result (user, correcting): a bit WORSE, black patches, slightly slower. Reverted to noubwc,flushall, respring.
- DIFF (source reading, no build): vayu's running kernel = github.com/nomorecoolnicknames/hackios-xnu-kernel-vayu @ 60f6707,
  xnu/lines/ios27. A-K8b "fence-to-present": SUBMIT stores the fence in each named surface (SweetSurface::gpuFence);
  sweet_fb_vayu_gpu_ready() waits up to 50 ms for it before flip/CPU copy (else frame not shown), then dc ivac for a copy.
- surya: AppleCLCD::swap() only records the frame (0056); the vsync timer CPU-copies it with NO GPU fence check; SwapWait
  is a no-op (0046). 0170 sgu_hk_submit already has a seqno retired by CACHE_FLUSH_TS. Surya imports via 0x7b, so buffers
  are not tied to surfaces. Proposed (not built, awaiting OK): kernel-only wait in present() for the last seqno at swap()
  time, run with sweetmtlsyncsubmit=1 so the submit reaches the kernel before SwapEnd (to verify).
- 2026-12-08: patch 0198 written (xnu/patches/0198-surya-fb-wait-for-gpu-before-copy.patch), branch surya-0198-fbwait @ 469bf77
  (not merged into surya). Local compile with system clang 18 clean, symbols link. CI xnu run 48097653609. Boot with
  sweetmtlsyncsubmit=1; sweetfbwait=0 turns the wait off. Supporting finding: live frontend 0243 comment skips the GPU wait
  in backboardd because "the kernel's swap already waits for the GPU". backboardd swaps surfaces 2/3 (not the panel surface).
- 2026-12-08: arm64 macOS runners unavailable (48097653609 failed twice, never acquired). Built on macos-15-intel: CI
  48104089941 success. Image shim/out/shim-boot-surya-test5-cpu8-fbwait.img (0198 kernel + syncsubmit cmdline). NOT booted.
- 2026-12-08: fbwait image (0198) booted, no panic; first waits 7.2/3.1/0.4 ms (frames the GPU had not finished). Eye test
  (user): glitches LESS (first test that changed them), and SLOW. 600-frame summary not printed yet. GPU "done-after" mean
  was already ~50 ms on the unpatched syncsubmit boot (approximate stat). The wait runs on the vsync timer thread, so it
  stretches the vsync period (likely part of the slowness; not measured).
- 2026-12-08: user, after more scrolling: starts less glitchy, drifts back to about baseline; scrolling slow throughout.
  Kernel log: GPU done-after mean climbed ~57 -> 117 ms (max 333 ms), no panic/timeouts. 600-frame summary never printed
  (too coarse). FLAW in 0198: after 3 late frames it waits 0 ms until a frame is already done, so with >50 ms jobs it can
  stay not waiting (likely cause of the drift; from code, not from counters). vayu has no such rule (late frame = not shown),
  waits on the timer thread too, and has no SwapWait. Proposed 0198 v2 (awaiting go): own present thread, wait the frame's
  job (long cap), drop the 3-strike rule, stats every 5 s incl. surfaces re-swapped while waiting/copying.
- 2026-12-08: 0198 v2 (own present thread + panel lock against the power-off fade, wait up to 1000 ms then copy anyway,
  5 s stats), surya-0198-fbwait @ 2549bf1, CI 48153243415 (macos-15-intel) success. Image
  shim/out/shim-boot-surya-test5-cpu8-fbthread.img. NOT booted yet.
- 2026-12-08: owner: glitches GONE with fbthread, no creep-back, screen off/on fine, still slow. 0198 + SURYA_NOTES.md handoff pushed to origin/surya. GPU speed work not started (checklist in SURYA_NOTES.md).
- 2026-12-08: GPU speed test 1: mtl2-tu-debug noubwc,flushall -> noubwc (saved .pre-noflushall), respring; kernel log mark line 5216 in logs/fbthread.txt. No errors at start. Eye test pending.
- Speed test 1 result (numbers; no eye report given): flushall off: busy 17.7 fps (was 14.4), mean wait 21.5 ms (was 36),
  done-after 27 ms (was 48), 4 busy windows; same-surface 18/355. Samples are small and the content not controlled.
- 2026-12-08: speed test 2: mtl2-tu-debug emptied (saved .pre-noubwc = noubwc), respring; kernel log mark 6827. Eye test pending.
- 2026-12-08: speed test 2 (owner): both TU_DEBUG flags off: no glitches (dock, Settings, icons), speed same as flushall-off alone.
- 2026-12-08: 0199 (GPU per-submission timing, measurement only) branch surya-0199-timing @ 9a22582 (not merged), CI
  48161637013 (macos-15-intel) success. Image shim/out/shim-boot-surya-test5-cpu8-gputiming.img (fbthread cmdline). NOT
  booted. Workload for comparisons: 60 s scrolling Settings, then 60 s swiping home pages.
- 2026-12-08: 0199 routine result recorded in SURYA_NOTES.md (origin/surya).
- 2026-12-08: CPU sample while scrolling (62 s): backboardd 75 % of a core (one thread ~73 %), ~19 frames/s => ~39 ms CPU/frame; GPU 50 % busy, 16 ms/job. vmd (VisualVoicemail) spins 97 % of a core at priority 4; launchd 31 %. SpringBoard/Preferences ~20 %. logs/cpu-scroll-sample.txt
- 2026-12-09: tsample built (branch surya-tsample, CI 48168600050), on phone at /var/root/tsample, attaches to backboardd. Report script in session scratchpad. Waiting for the 30 s scroll sample.
- 2026-12-09: tsample profile result in SURYA_NOTES.md; raw samples logs/tsample-backboardd-scroll.txt.
- 2026-12-09: six-core image shim/out/shim-boot-surya-test5-cpu6-gputiming.img built (0199 kernel, cpus=6 only change). NOT booted. Topology comparison: ours = vayu = one SMP cluster, cluster-type 0 for all 8; hakios keeps ADT flat too but pairs slow cores in the scheduler (small_cores) and sets clocks via OSM (1804/2304 MHz); surya iOS has no CPU clock control.
- 2026-12-09: session ended. dd probe on /dev/rufsroot0 panicked the phone. Handoff pushed to SURYA_NOTES.md (origin/surya).
- 2026-12-09: probe 0201 (CI 48330760293): render thread tid 1215 on A55 94%, A76 6% (logs/coreprobe-scroll.txt). cpumask alone forced cpus=1 by SWEET opt-in -> patch 0202 (surya-coreprobe e338d19, CI 48405328984). Image shim/out/shim-boot-surya-test5-cpumask-c1-coreprobe.img (cpumask=0xc1, no cpus=, probe on). Kernel copy work/kernels/kernel-0202-e338d19.sweet. NOT booted.
- 2026-12-09: cpumask=0xc1 boot OK (nproc 3, no panic, boot ~2x slower). Scroll 60 s: render thread tid 696 on-cpu 36-85%, A76 share 64% (logical 0/1/2: 601/578/498). GPU jobs per 5 s 68-172 (8-core scroll runs: ~80-200), run mean 8-26 ms, queued 0.2-29 ms. No clear gain in the numbers. logs/cpumask-c1-scroll.txt. Awaiting owner feel.
- 2026-12-10: owner: cpumask same speed. Vec-reserve patch surya-m2v-reserve bda5382, bundle CI 48414745248 running at stop. Handoff pushed.
