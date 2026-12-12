# Session 2026-12-11/12 addendum: TCC grant test (appended; main notes in SESSION_NOTES_2026-12-11.md)
- Owner decision: try TCC.db grant for kTCCServiceMotion with locked bundle; keep Cargo.lock + --locked workflow (branch
  surya-m2v-locked, not yet merged to surya); document the post-rollback DeviceLost as unexplained but non-fatal.
- Unexplained, non-fatal (observation): after the first locked-build rollback, backboardd 443 logged 719 DeviceLost (texture/buffer/
  commandBuffer refused after ~3 sync submits); SpringBoard stayed up 2:09, no crash. A second respring (backboardd 563) was clean.
  Likely leftover crash-loop state (GUESS, unverified).
- TCC.db: /var/mobile/Library/TCC/TCC.db (WAL mode, owner mobile). No sqlite3 on phone -> copied to PC, edited there, WAL
  checkpointed (TRUNCATE) into one file, pushed back with tccd stopped (kill -STOP, remove -wal/-shm, copy, chown mobile, kill -9;
  launchd respawned tccd on demand). Phone-side backup: /var/root/TCC.mobile.pre-tcc.bak (orig TCC.db/-wal/-shm; 36 rows).
  Added rows: kTCCServiceMotion for com.apple.springboard and com.apple.SpringBoard (client_type 0, auth_value 2, auth_reason 4,
  auth_version 1, csreq NULL; copied from the existing com.apple.Health Motion row). Both present in the live DB (38 rows). STILL IN PLACE.
- Test: backup slot /var/root/HakiosMetal.bundle.cabd902-0200-pre-tcc.bak (baseline), locked bundle installed, backboardd kill -9.
  RESULT: still crashes. SpringBoard[755] and [768] EXIT status 0x6 reason ns 11, but problem_key is now
  NSHomeKitUsageDescription (was NSMotionUsageDescription in [377],[399]). => the Motion grant took effect; SpringBoard then trips
  the same abort for HomeKit. The abort is generic (any service SpringBoard asks tccd about without a usage description / allow).
  Rolled back at once (live = baseline hashes), SB 803/backboardd 799 stable, 0 crashes, 0 DeviceLost.
- Caution: the log's "STR ..." lines are strings scanned from memory near the crash, not a stack; the CoreMotion symbol there is
  not proof of the caller. Use the .ips frames (/var/mobile/Library/Logs/CrashReporter; phone clock is 1969-based so `ls -t` order lies).
- Open: WHY does SpringBoard ask tccd for Motion/HomeKit only with fresh builds? Not answered. Plan C (Info.plist usage strings) would be
  whack-a-mole per service and risks the code signature. Logger bj39gv22l (logs/m2v-locked-install.txt) still running.
## Baseline vs locked first-20s diff (PC-side from logs/m2v-locked-install.txt + 2 pulled .ips; one baseline-only phone test)
- Windows: locked SB 377/399/755/768 (all TCC abort), baseline SB 447/565/803 (stable). Launch order, tccd start (~100-125 lines after SB exec in
  both), PosterBoard etc. do NOT separate them (locked windows just die before the baseline's later milestones). Baseline test with tccd killed
  then respring: tccd re-exec'd 126 lines after SB exec, SB 1215 stable (NB TCC.db now has the SB Motion grant, so this does not prove baseline
  SB makes no Motion request).
- OBSERVATION (7/7 vs 0): kernel line `CODE SIGNING: cs_invalid_page(0x..): p=<pid>[<proc>] final status 0x22000000, allowing (remove VALID) page`
  occurs for backboardd 375, 753 and SpringBoard 377, 399, 410, 755, 768 = exactly the processes that ran with a FRESH bundle (locked); never for any
  baseline process in the whole log. (SB 410 was a locked-bundle SB killed by my rollback before it crashed.) Addresses: 377/768 0x10c800000,
  755 0x10a800000, 399 0x103628000, 410 0x1068e4000.
- OBSERVATION: SpringBoard itself maps HakiosMetal (.ips usedImages: SB 377 base 0x10d75c000 size 0xeec000; SB 755 base 0x10b75c000). For both,
  invalid page = HakiosMetal base - 0xF5C000 (same delta twice); not inside any listed image. Reading of that (page 0 of the mapping?) is a GUESS.
- OBSERVATION: on-disk code signatures verify: every 4K page hash matches for baseline/locked/control/reserve HakiosMetal and libvulkan (tool
  scratchpad/csverify.py). Mach-O layouts baseline vs locked identical except tiny unwind_info/eh_frame offsets; libvulkan __text differs by 0xa8 B.
  Phone whole-file hashes of the staged locked files matched the PC. So the invalid page arises at runtime/page-in, not from a bad file.
- HYPOTHESIS (unproven): invalid page => process loses CS_VALID => tccd no longer honours SpringBoard's entitlements/identity => request that
  normally passes becomes prompt-needed => TCC privacy-violation abort, moving from service to service (Motion, then HomeKit once Motion granted).
  Fits: why a Motion grant only moved the crash; why backboardd 375/753 also logged it but has no TCC dependence.
- Next candidates: (1) kernel patch to log vnode path + page index in cs_invalid_page (needs kernel CI build); (2) userland on phone: mmap
  HakiosMetal and compare page contents vs read(); (3) check whether baseline SB also maps HakiosMetal (e.g. force a baseline SB crash report).
- Page-level check attempt (ON PHONE): copied baseline and locked HakiosMetal to /var/root/pagetest/{base,locked} and ran
  `DYLD_INSERT_LIBRARIES=<copy> /bin/sleep 1`. INCONCLUSIVE: dyld ignores DYLD_INSERT_LIBRARIES here (a nonexistent path gave no error, exit 0),
  so nothing was loaded and the kernel logged no cs_invalid_page. Scratch dir removed; live bundle untouched (baseline). No local iOS SDK/clang
  on the PC (~/swift gone) so no custom probe binary can be built locally. Options: probe tool via CI (macOS runner), or kernel patch to log
  vnode path + page index in cs_invalid_page, or use an existing signed test binary that dlopen()s by path (vktest/m2vtest next to a library).
## Page probe (CI 48887376915, branch surya-page-probe @ 0b5b0be, tools/pageprobe/pageprobe.c; binary ~/ios-vayu-fence/out/pageprobe/pageprobe/pageprobe, sha 81738a4c)
- Probe maps a file PROT_READ|PROT_EXEC, touches each 16K page, compares to pread(), prints csops status; has dlopen mode. Run on phone from scratch
  copies in /var/root/pagetest (removed afterwards; live bundle never touched, still baseline 599b66a3).
- RESULTS (all OBSERVATIONS): baseline AND locked HakiosMetal copies: whole-file exec mmap = 983 pages, 0 content differences, 0 faults, process stays
  CS_VALID (0x26000001); dlopen of both by absolute path succeeds, still VALID; no cs_invalid_page on console. Note: the mapping length 0xf5c000 equals the
  size of the odd mapping at SB's invalid-page address, so that mapping is probably a whole-file mapping of a HakiosMetal-sized file.
- STALE-SIGNATURE HYPOTHESIS (in-place cp over a file whose old signature the kernel still has attached -> invalid pages): fits the history (every
  fresh install was an in-place cp over the live file while SB/backboardd had the old one mapped; rollbacks restore the original contents, which match
  the attached signature) but two scratch reproductions (map -> overwrite in place -> map again, without and with an fd held open) did NOT trigger it.
  NOT confirmed, NOT refuted: the real case has the old image mapped in running processes.
- Decisive live test (not yet run, needs owner OK): install the locked bundle with a NEW INODE (cp to temp name in the bundle dir, then mv over) or reboot
  after the copy, respring, and see whether cs_invalid_page and the TCC abort disappear. Alternative: kernel patch logging vnode path + page index.
- dyld ignores DYLD_INSERT_LIBRARIES on this phone; relative paths do not work with dlopen.
## NEW-INODE INSTALL OF THE LOCKED BUNDLE: WORKS (2026-12-12)
- Backup slot /var/root/HakiosMetal.bundle.cabd902-0200-pre-newinode.bak (baseline 599b66a3/bc1aa14c/CR c78337e3). Installed CI 48875524707 bundle (HM 05812bd2,
  VK 90adb7c8, CR ebaf4483, Info 2e12e119) by copying each file to a dot-temp name in the bundle dir, verifying sha256, then mv -f over the live name
  (HakiosMetal inode 654285->691667, libvulkan 654286->691668), then backboardd kill -9.
- RESULT (observations): SpringBoard 1674 stable 2:07 with ZERO cs_invalid_page lines and NO TCC abort (the same bundle aborted 4/4 when installed with in-place cp).
  First backboardd (1669) logged 719 DeviceLost after ~3 submits (same pattern/count as baseline backboardd 443 once before); a second respring (backboardd 1776,
  SB 1778) was clean: 0 DeviceLost, GPU waits normal (swaps 98, waited 9, mean 10.6 ms), 0 crashes. Locked bundle is LIVE on the phone now.
- CONCLUSION: the "fresh build crash-loops SpringBoard" problem was the INSTALL METHOD. cp over the live file keeps the same inode while SB/backboardd have the old
  image mapped; the kernel then reports cs_invalid_page, SB loses CS_VALID, tccd stops honouring it, TCC abort (Motion, then HomeKit). Stale-signature mechanism is
  inferred (scratch reproductions did not trigger it); the install-method effect itself is observed. Earlier "build differences" theories (crates, 9001, cache,
  toolchain) were chasing a non-problem; the locked Cargo.lock/--locked workflow is still harmless protection.
- INSTALL RULE from now on: never overwrite bundle files in place; cp to temp name + mv (new inode), or reboot after copying. Always do two respring cycles
  before judging GPU health (first backboardd after a swap may show a one-off DeviceLost burst; cause unknown, not tied to the bundle).
- Leftovers to decide: TCC.db Motion grants for SpringBoard (not needed now; backup /var/root/TCC.mobile.pre-tcc.bak), re-test of m2v-reserve (Vec reserve) and
  m2v-control bundles with new-inode install, merge surya-m2v-locked (Cargo.lock, glslang release, toolchain fingerprint) into surya, commit notes.
## Vec-reserve (m2v-reserve, CI 48414745248, bda5382) installed with the new-inode method (2026-12-12)
- Live now: HM 7427c51e (UUID 37b3aae4), VK 86bb8bdb, CR c54d0bfa, Info 2e12e119. Backup of the previous live (locked build) in
  /var/root/HakiosMetal.bundle.locked-pre-reserve.bak (05812bd2/90adb7c8/ebaf4483). Stage: /var/root/stage-m2v-reserve2 (hashes verified vs PC).
  Inodes 691667/691668 -> 693582/693583.
- Result: SB 1957 + backboardd 1955 stable 2:02 after the FIRST respring; 0 cs_invalid_page, 0 SB crashes, 0 DeviceLost, GPU waits normal (swaps 19, waited 3,
  mean 8.7 ms). This is the build that crash-looped when installed with in-place cp. Awaiting owner's scroll eye-test.
- Baseline restore path: /var/root/HakiosMetal.bundle.cabd902-0200-pre-newinode.bak (baseline cabd902+0200). Use temp+mv for any rollback.
## End of day 2026-12-12 / plan for tomorrow
- Phone: Vec-reserve bundle LIVE (HM 7427c51e), stable. Backups: .cabd902-0200-pre-newinode.bak (baseline), .locked-pre-reserve.bak (locked build). TCC.db still has the
  two SpringBoard Motion rows (backup /var/root/TCC.mobile.pre-tcc.bak). Logger stopped (last log logs/m2v-locked-install.txt).
- Open: decide which bundle stays live (suggested: baseline cabd902+0200, via temp+mv); revert TCC rows; merge surya-m2v-locked into surya; commit notes/evidence;
  120 Hz line: next step = read-only INTF1 (0x0ae6b800) timing/frame-count read on the unit (see evidence/2026-12-12-120hz-investigation.md).
## Next day: 120 Hz step 1 (register probe)
- Booted kernel = CI 48153243415 (branch surya-0198-fbwait @ 2549bf1), image shim/out/shim-boot-surya-test5-cpu8-fbthread.img.
- New branch surya-vsync-probe @ 49bd781: patch 0200 (read-only INTF1 timing probe, boot-arg surya_vsync=1; rounds at 45 s then every 30 s, 4 rounds).
  Kernel CI 48981267050 (macos-15-intel); output -> xnu/out-vsync-probe/. Next: repack boot image with the fbthread cmdline + surya_vsync=1,
  then fastboot boot (RAM only) after owner says ready. Keep screen on during the first ~3 min. Never flash.
- Owner mentioned a "Settings -> shutdown panic" from the previous evening; not captured (logger was off).
- Note: local branch surya is 1 ahead / 91 behind origin/surya (not touched).
- Repack verified: in scratch worktree (branch surya-vsync-probe, research/ and dtb/ symlinked) `CPUS=8 ARGS="sweetgpu=18 sweetzap=1 sweetusb=2 sweetmtl=1
  sweetgpulevel=7 sweetbwap=1 sweetgpufloor=4 sweetmtlsyncsubmit=1" tools/surya-test4.sh <CI 48153243415 kernel> 5` reproduces the fbthread image except the
  64-byte ADT random seed and the boot header checksum. New image = same with the probe kernel and ARGS + surya_vsync=1.
- Owner: no CI watching and no USB-net logger until told. CI 48981267050 was still in "Deps" (brew) after 30 min (likely source builds; unconfirmed).
  Owner watches https://github.com/android-a5y7lte/ios-surya/actions/runs/48981267050 and says "CI done". Then: download artifact xnu-kernel to
  xnu/out-vsync-probe (sha check), repack in scratch worktree (recipe above + surya_vsync=1), wait for owner's fastboot, start logger only when told.
- CI 48981267050 passed. Kernel in xnu/out-vsync-probe (sha OK, probe strings present). Image packed, NOT booted: shim/out/shim-boot-surya-test5-cpu8-vsyncprobe.img (17682432 B, sha256 17f5409e5e7a4c05...), boot-args = fbthread + surya_vsync=1. Waiting for owner's fastboot + logger OK.
- RESULT (measured): panel scans at 60 Hz (vtotal 4928, frame counter 59.97 Hz); see evidence section 6. Logger stopped. Phone was left running the probe
  RAM image (Vec-reserve bundle). Next (owner decides): a gated INTF1 porch-write patch to 2464 lines, then 8333 us software vsync + iOS-side refresh rate.
- 120 Hz step 2 written: branch surya-fps120 @ 1fdc031, patch 0201 (boot-arg surya_fps120=1; switch at ~65 s after probe-thread start; writes DSI0 timing,
  INTF1 VSYNC_PERIOD_F0, INTF1 CTL flush; writes nothing unless the 60 Hz state matches; restores if frames/s not 115..125). Syntax-checked against stubs
  and applies with fuzz 0; not compiled/booted. CI 49004703016 (owner watches, says "CI done"). Then: download to xnu/out-fps120, pack with fbthread
  args + surya_fps120=1 as shim-boot-surya-test5-cpu8-fps120.img, wait for owner's fastboot; logger only when told (sudo may need the owner).
  Software vsync stays 16667 us, so iOS still renders 60 in this step.
- After PC power loss (restart 20:34): CI 49004703016 passed; kernel in xnu/out-fps120 (sha OK); image shim/out/shim-boot-surya-test5-cpu8-fps120.img packed, NOT booted. Phone still on the probe image; host lost 192.168.7.1 (logger restart needs owner's sudo).
- 21:17:57 booted fps120 image. No probe lines captured: host lost 192.168.7.1 to NetworkManager DHCP right as the logger set it (sweet-usbnet.sh sets it
  once). SSH worked 21:28-21:29. Then `dd if=/dev/rufsroot0 skip=27478498` (on-disk sweetlog area) timed out with 0 bytes and the phone stopped answering
  ARP (USB still enumerated). Cause unconfirmed; the read is the likely trigger - do not repeat it from iOS. The log ring is on disk: pull it from
  OrangeFox (fastboot boot recovery/recovery.img + tools/sweet-log-pull.sh) BEFORE booting iOS again, or the next boot overwrites it.
- tools/sweet-usbnet.sh now re-applies 192.168.7.1 while running (uncommitted until seen working). Restart the logger to pick it up. Plan: reboot phone to fastboot, logger to a new file, boot the fps120 image again.
- RESULT: 120 Hz switch works, 119.9 Hz measured for ~65 s (evidence section 7). Logger fix worked far enough to capture the whole run.
  Next (owner decides): picture check; then software vsync 8333 us + iOS refresh rate.
- 120 Hz step 3: patch 0202 (software vsync 8333 us after the confirmed switch, fixed-grid re-arm, logs tick rate) committed 2456186 on surya-fps120, CI dispatched; owner says "CI done". Then pack as before (same args, surya_fps120=1) -> shim-boot-surya-test5-cpu8-vsync120.img; measure ticks and 'SWEET FB: 0198' swaps while scrolling.
- CI 49018472628 passed; kernel xnu/out-vsync120 (sha OK); image shim/out/shim-boot-surya-test5-cpu8-vsync120.img packed (same args as fps120), NOT booted. Log for this run: logs/vsync120-run1.txt.
- RESULT 0202: software vsync 120 Hz confirmed; scroll frames ~15-20/s, same range as 60 Hz sessions -> GPU-bound (evidence section 8).
  Gotcha: `pgrep -f` logger check matched its own shell; use a bracket pattern ('sweet-usbne[t].sh ...'). Owner should Ctrl-C the old run2 logger.
- Owner: 120 Hz + 8333 us vsync feels a bit better (crisper, more responsive, not 2x), no stutter or speed errors. Next candidate: GPU frame time (owner decides).
- Logger fix seen working: at the 22:55:38 reboot enumeration the still-running logger re-added 192.168.7.1 by itself (sudo log). Committing evidence, notes and the fix on surya-fps120 (not pushed).
- Frame time question: already measured (origin/surya SURYA_NOTES.md, 2026-12-08/09): backboardd ~39 ms CPU per frame (mostly metal2vulkan per-draw work),
  GPU job run mean 15.6 ms (26.7 jobs/s, 16 frames/s -> ~26 ms GPU per frame, GPU busy 42 %), 800 MHz while running. Today's ~28 ms fence wait includes
  queueing, not GPU time alone. Today's disk read repeated a panic documented 2026-12-09.
- Re-profile (vsync120 image, Vec-reserve bundle): tsample backboardd 3500 7000 (cut at 2499 by a 150 s timeout; ~60 ms per sample here, not 7). Running-code
  samples (1075): HakiosMetal 48 %, QuartzCore 17 %, malloc 12 %, turnip 12 %, copy/fill 6 %. draw_resident on 53 %; under it settle_draw 8.2, Recording::record
  7.5, instantiate 5.0, itself 4.2, bind 3.7. end_encoding 10 %, commit 3 %, finish_grow 3.1 %. Same shape as 2026-12-09: Vec-reserve changed nothing visible.
  Report: logs/tsample-120hz-report.txt; script logs/tsample-report-masked.py (names Vec-reserve HakiosMetal from the CI 48168600050 dSYM, 98 % matched).
- Closed out 120 Hz: handoff in SURYA_NOTES.md on surya-fps120. Screen off/on at 120 Hz still not tested.
- Screen-off stays lit: images lacked sweetbl=1 (SweetBacklight never started; old logs show it working with it). Packed shim-boot-surya-test5-cpu8-vsync120-bl.img (vsync120 + sweetbl=1), NOT booted; surya-test4.sh now adds sweetbl=1 (uncommitted on surya-fps120 until seen working).
- RESULT: with sweetbl=1 the panel is fully black when off, brightness returns (owner; log shows backlight off/on, no failures). Committed.
