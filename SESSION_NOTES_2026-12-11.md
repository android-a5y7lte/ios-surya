# Session notes 2026-12-11

- Ecosystem check-up: evidence/2026-12-11-ecosystem-checkup.md. yavuzhanozyer HakiOS surya: no commits since 11-22.
  New to radar: lopro104/hakios_kernel_google_sunfish (SM7150 Pixel 4a; claims Wi-Fi WCN3990, BT, A618 Metal working).
- CI 48414745248 (metal-surya, surya-m2v-reserve bda5382, vayu cabd902 + 0200 + 9001): success; bridge cache miss, rebuilt.
  Artifacts: ~/ios-vayu-fence/out/m2v-reserve/metal-surya/ (HakiosMetal sha256 7427c51e..., libvulkan bundle copy 86bb8bdb...).
- Booted shim/out/shim-boot-surya-test5-cpu8-fbthread.img (RAM). ssh after 50 s. Baseline verified: live HakiosMetal 16094960
  sha 599b66a3 = cabd902+0200, libvulkan bc1aa14c, xnu-8796.141.3, 0198 v2 stats in log, tu-debug empty, SB+bbd up.
- Installed m2v-reserve via /var/root/stage-m2v-reserve; NEW backup /var/root/HakiosMetal.bundle.cabd902-0200-pre-m2v.bak
  (= cabd902+0200, sha verified). Other .bak untouched. Live hashes verified. Respring: kill -9 backboardd 56 -> 403.
- Log mark line 3404 of logs/m2v-reserve-session.txt. RESULT: SpringBoard crash-loops, SIGABRT (status 0x6, reason ns 11):
  405, 426, then 436 running; backboardd 403 stayed up. No SpringBoard crash on the baseline boot before the mark.
  Cause not established (only correlated with the install). NOT rolled back: awaiting owner.
- Rollback (not run): cp the 4 files from the .cabd902-0200-pre-m2v.bak into /System/Library/Extensions/HakiosMetal.bundle,
  verify sha 599b66a3/bc1aa14c, kill -9 backboardd. Phone has no `sync`/`shasum`/`awk`; use sha256sum.
- ROLLED BACK (owner OK): 4 files from .cabd902-0200-pre-m2v.bak -> live, sha 599b66a3/bc1aa14c verified, kill -9 bbd 403
  -> 512, SpringBoard 514 up 2:02+ with 0 crashes/TCC lines (log mark2 = line 11936). Live = cabd902+0200 again.
- SpringBoard crash cause (observed): NOT a Rust panic. ns 11 = OS_REASON_TCC (xnu reason.h). .ips (CrashReporter, uptime
  730, HakiosMetal UUID 37b3aae4 = m2v build): faulting thread queue com.apple.tcc.kTCCServiceMotion, CoreMotion ->
  TCCAccessRequest -> __TCC_CRASHING_DUE_TO_PRIVACY_VIOLATION__ (NSMotionUsageDescription). No HakiosMetal/Rust frames.
  16 SpringBoard crashes in the m2v segment, 0 panics/"capacity overflow"/assertions in the log.
- Same TCC stack found in an older boot's crash loop (uptime 3400-3700 s, ~22 reports), HakiosMetal UUID 23fe8228 =
  ~/ios-vayu-fence/out/metal-surya (fence-sync without 0200, the black-screen build). Never seen with cabd902+0200.
- 9001 review: only Vec::new() -> Vec::with_capacity(len sums) on freshly built Vecs, no unsafe/capacity users of them.
- Confounders: baseline CI 47708534543 linked a CACHED bridge (key 6ddd2abd...); 48414745248 rebuilt it (rust pinned 1.98.0,
  brew llvm etc. unpinned). Turnip inputs identical but libvulkan differs (UUID da77f72d vs 3512b017): builds not reproducible.
- Next (not started, awaiting owner): control build = same workflow with 9001 removed (cache miss forced) to separate 9001
  from the fresh-build effect.
- Control build: branch surya-m2v-control @ d0b1d88 (bda5382 minus 9001; bridge cache key prefixed "-control" to force a
  fresh bridge build), CI 48801586333 dispatched (macos-15-intel, Jagaimozito/ios-vayu @ cabd902, bundle=true). Download to
  ~/ios-vayu-fence/out/m2v-control/ on success; NOT to be installed without owner OK.
- Reads while CI ran:
  1. HakiosMetal.bundle/Info.plist identical in baseline and m2v (2e12e119), CFBundle keys + NSPrincipalClass only. TCC uses
     the host app's plist: SpringBoard.app/Info.plist (stock) has no NSMotionUsageDescription (only NSLocalNetwork...);
     its tcc.allow list has no kTCCServiceMotion (has com.apple.locationd.motion). Any SB TCCAccessRequest(Motion) => abort.
  2. No CoreMotion/CMMotion/DeviceMotion/locationd/TCC strings in HakiosMetal or libvulkan of baseline, m2v or fence-sync;
     linked frameworks identical (CF, Foundation, IOKit, IOSurface, Metal, QuartzCore, libc++, objc, System).
  3. Phone keeps 25 SpringBoard .ips (rotated/throttled: 16 m2v crashes -> 3 reports). TCC reports: 21 fence-sync(black),
     3 m2v, 0 baseline. PC console logs: 10 sessions with SB exits 12-02..12-08 (3 on cabd902+0200), 0 TCC; only today's m2v.
     Fence-sync session has no console log. Fence-sync CI 47706388607 RESTORED the same cached bridge (6ddd2abd) as the
     baseline => fresh-vs-cached bridge cannot be the common cause.
- Control CI 48801586333: success. Log: "no m2v-surya patches", bridge key m2v-bridge-ios-control-X64-6ddd2abd... = baseline's
  input hash (identical bridge inputs), cache miss -> fresh build. Artifacts ~/ios-vayu-fence/out/m2v-control/ (checksums OK
  apart from SHA256SUMS listing itself). NOT installed.
  UUIDs: libvulkan baseline da77f72d / m2v 3512b017 / control ebf74d5c; HakiosMetal dbac2356 / 37b3aae4 / 70bf03ee
  (control sha 4e8f311a / libvulkan 66b8321e). All differ: builds are not reproducible, so binaries cannot separate 9001 from
  rebuild; an on-phone test of control is needed (awaiting owner).
- Control test (owner OK): baseline SB 514 had been up 44:39 with no crash. Backup /var/root/HakiosMetal.bundle.cabd902-0200-pre-control.bak
  (sha verified), control installed (4e8f311a / 66b8321e), respring bbd 512. RESULT: SpringBoard 1270 and 1283 aborted, ns 11
  (TCC), log has NSMotionUsageDescription x4 + isTypeInVehicle x5 (log lines 15581-16750). No new .ips (store full at 25).
  => crash reproduces WITHOUT 9001: 9001 is not the cause; a fresh build of identical inputs is enough.
- Rolled back to cabd902+0200 (599b66a3/bc1aa14c), bbd 1268 -> 1310, SB 1312 up 2:00+, 0 aborts. Live = baseline.
- Open question: what differs in a fresh build of the same inputs (non-reproducible Turnip + bridge; brew llvm etc. unpinned;
  the baseline's bridge cache 6ddd2abd was created 2026-12-02). Nothing new built.
- Mix-and-match (owner OK). Backup slot /var/root/HakiosMetal.bundle.cabd902-0200-pre-mix.bak (baseline, verified).
  CodeResources kept paired with its HakiosMetal (seals libvulkan hash; stale entry in mixes). Live baseline CR on phone is
  c78337e3 (not the PC artifact's 4aeeeea1; it is the pre-today live file, restored each rollback).
  A: baseline HM + control VK (log 18004-65xxx): SB stable 3:09, 0 TCC, BUT 46182 DeviceLost lines (first after 3 submits),
     0198 waited 0 -> mixed pair breaks the GPU; does not isolate TCC.
  B: control HM + baseline VK (log 66491+): SB 1759, 1772, 1779 aborted, NSMotionUsageDescription/isTypeInVehicle, TCC ns 11
     (one reason line), 0 DeviceLost, GPU frames waited -> TCC trigger travels with the fresh HakiosMetal (bridge/frontend).
  Rolled back after each; after B: SB 1813 up 2:07, 0 crashes, 0 DeviceLost, GPU waits normal. Live = baseline (599b66a3/
  bc1aa14c/CR c78337e3).
- Not yet known: what in a fresh HakiosMetal differs (bridge cache 6ddd2abd built 2026-12-02 vs fresh 12-09/12-11); on-disk
  pipeline cache /var/local/m2v-cache/backboardd (pipelines.log, v1/) persists across bundle swaps - untested confound.
- Toolchain diff, Dec 2 cache run 46932857226 (built bridge 6ddd2abd) vs control 48801586333: identical runner image
  (macos-15 20260824.0482.1), Xcode 16.4.0, brew llvm 22.1.8_2, rustc 1.98.0 (88d9e12ae), same RUSTFLAGS (target-cpu=cortex-a76).
- Pipeline-cache test (owner OK): /var/local/m2v-cache/backboardd moved aside, control installed (backup
  .cabd902-0200-pre-control2.bak) -> SpringBoard 2002 TCC abort in ~25 s with an EMPTY cache: cache ruled out. Rolled back;
  original cache restored to backboardd, control's new cache kept at backboardd.control2-new. SB 2054 up 2:07, 0 DeviceLost.
  Note: cache v1/ dirs are content-hashed (control recreated 529a20.. and e76218..).
- Root-cause candidate: bridge wrapper crate has no Cargo.lock and cargo ran unlocked. Upstream metal2vulkan has NO lock
  (.gitignore **/Cargo.lock); work/m2v-src/Cargo.lock was my Dec 9 local one. Cache held only the .a: Dec 2 lock unrecoverable.
  Crates released after Dec 2 17:19Z and picked by later builds: serde/_core/_derive 1.0.228->1.0.230 (12-08), serde_json
  1.0.154->1.0.155..157 (12-06/07), memchr 2.8.3->2.8.4 (12-06) [runtime, linked into HakiosMetal]; cc 1.12.0->1.13/1.14,
  find-msvc-tools 0.1.16->0.1.17/18 [build-time].
- Step 1: branch surya-m2v-locked @ 1ec9d8b (from control d0b1d88, no 9001): userland/m2v-surya/Cargo.lock = reconstructed
  Dec 2 resolution (sha256 c145fbfc...), CI adds --locked (sed, checked), cmp lock after build, cache key m2v-bridge-ios-locked-
  + lock hash. Local: cargo +1.98.0 fetch/metadata --locked OK. (rustup self-updated 1.29.0->1.29.3; 1.98.0 toolchain installed.)
  CI 48813686681 dispatched; download to ~/ios-vayu-fence/out/m2v-locked/, NOT installed.
- CI 48813686681 (surya-m2v-locked) CANCELLED: runner hung in "brew install ... llvm" (Errno::EEXIST /usr/local/var/homebrew/locks,
  brew link overwrite warnings) until the 90 min limit. Infra flake, our changes never ran. Re-dispatched same ref/sha 1ec9d8b:
  CI 48839912967. Waiter has a 110 min deadline. Artifacts -> ~/ios-vayu-fence/out/m2v-locked/ (not installed until checked).
- Stale tasks bsapolkc1 (usbnet logger) / b0vr51ps5 (CI waiter): TaskStop found no such tasks; ps showed no sweet-usbnet/socat/gh
  processes. Nothing to kill. Consequence: no console logger running (logs/m2v-reserve-session.txt stopped growing ~log line 70k+).
- CI 48839912967 (re-run of 1ec9d8b) CANCELLED too: again hung in step 1 "brew install bison flex ninja glslang llvm rustup" until
  the 90 min limit (17:48:39Z-19:19:10Z); "brew link step did not complete". The runner's brew now resolves llvm 23.1.7_1
  (earlier runs 22.1.8_2) => the unpinned brew step is both flaky and drifting. No artifacts; locked build NOT yet verified.
- 2026-12-11 19:52Z: phone not answering ssh (192.168.7.2 timed out; host iface enx02005e77ee01 up). Not touched. Last known
  state: live bundle = baseline cabd902+0200 (599b66a3/bc1aa14c), SB 2054 up 2:07 after rollback.
- Brew hang root cause (Homebrew registry, ghcr manifests): llvm 22.1.8_2 had macOS 14.8/amd64 bottle; llvm 23.1.7_1 has NONE
  (arm64 + Linux only) -> Intel runner compiles LLVM from source. llvm@22 22.1.8 has macOS 14.8/amd64 bottle.
- surya-m2v-locked @ 240523e: brew install --force-bottle ... llvm@22 (timeout-minutes 15), build-m2v-bridge.sh patched to
  `brew --prefix llvm@22` (checked), new "Toolchain fingerprint" step (sw_vers, brew list --versions, Xcode/SDK, rustc/cargo, llvm-as,
  bison/flex/ninja/glslang). CI 48863372623 dispatched; waiter (110 min deadline) downloads to out/m2v-locked/. Not installed.
- Scratchpad (incl. worktrees, lockgen dir) was cleaned between sessions; branches are on origin. Worktree now at
  /tmp/claude-1000/s/010328348717/scratchpad/wt-locked2. Phone: NOT touched; waiting for owner's "ready" (fastboot) before
  fastboot boot of shim-boot-surya-test5-cpu8-fbthread.img + restarting USB-net logger.
- Phone back (owner "ready" in fastboot, ~20:5x UTC): fastboot boot fbthread image OK; USB-net logger restarted as task b73s6rd1j,
  log logs/m2v-locked-session.txt (new file); ssh up after 60 s. Baseline verified: live HakiosMetal 599b66a3 / libvulkan bc1aa14c /
  CodeResources c78337e3 (= cabd902+0200), SB 26 + bbd 56 up, 0198 stats show GPU waits (waited 17), 0 SB crashes, 0 DeviceLost,
  tu-debug empty. Caches: backboardd (original, restored) + backboardd.control2-new. Backups on phone: pre-m2v, pre-control,
  pre-control2, pre-mix (all baseline), plus older ones. CI 48863372623 (locked build) still running; waiter bj21mj4e9.
- CI 48863372623 (240523e) FAILED before any step: "The job was not acquired by Runner of type hosted even after multiple attempts"
  (queued 19:55, gave up 20:10Z; macos-15-intel capacity). Pin/lock untested. Re-dispatched once: CI 48866323161; new waiter
  (110 min deadline). Phone untouched, on baseline; logger task b73s6rd1j still running.
- CI 48866323161 (240523e) FAILED in the brew step after 26 s (--force-bottle). Log: runner image already has llvm@22 22.1.8,
  ninja 1.13.2, rustup 1.29.1 (rust 1.98.0 formula too). `brew install ... rustup` would upgrade rustup to 1.29.3 whose deps include
  llvm 23.1.7_1 => LLVM + ~20 formulae built from source = the 90-min hangs. Homebrew builds no Intel-macOS bottles any more
  ("as of September 2026"; GitHub plans to drop Intel runners in 2027). flex, glslang, rustup have no bottle; bison does.
- Fix 47bb488 on surya-m2v-locked: require llvm@22/rustup/ninja already present (fail otherwise), install only missing bison/flex/glslang
  with HOMEBREW_NO_INSTALL_UPGRADE=1, fail if floating llvm appears, timeout 40 min (flex/glslang/spirv-tools may compile).
  CI 48867627284 dispatched; waiter (110 min deadline) -> out/m2v-locked/. Phone untouched on baseline; logger b73s6rd1j running.
- CI 48867627284 (47bb488) FAILED in brew step (14 s): guard "llvm@22 is not on the image". macos-15-intel serves DIFFERENT IMAGES per
  run: 48866323161 got 20261207.0896.2 (provisioner 20261207.648; llvm@22, ninja, rustup preinstalled); 48867627284 got 20260824.0482.1
  (provisioner 20260819.586; the earlier green runs' image; no llvm@22 preinstalled, but llvm@22 22.1.8 has a macOS 14.8/amd64 bottle).
  => image drift is another non-reproducibility source; fingerprint step logs it.
- Fix 03c1edd: brew step installs llvm@22 --force-bottle if missing, ninja/bison/flex/glslang if missing, rustup via rustup.rs if brew lacks
  it, fails if floating llvm changes. CI 48867883570 dispatched; waiter (110 min). Phone untouched on baseline; logger b73s6rd1j running.
- CI 48867883570 (03c1edd) FAILED: brew step hit the 40 min cap (20:21-21:02Z). Image 20261207.0896.2 again (llvm@22/ninja preinstalled;
  bison poured; flex built in 43 s after a 6 min libunistring upgrade from source). Installing glslang made brew upgrade cmake
  4.4.3->4.5.1 FROM SOURCE (25 min; HOMEBREW_NO_INSTALL_UPGRADE does not cover dependency upgrades), then spirv-tools + glslang
  from source -> timeout. glslangValidator is only used by userland/turnip/build.sh (vktest/v2test shaders); Mesa built with
  -Dllvm=disabled -Dvulkan-layers=.
- Fix 0ecc8aa: glslang 16.7.0 from KhronosGroup release glslang-16.7.0-macos-universal-release.tar.gz (fat binary), sha256
  acda3719606175cb4617ef6b510ddf5048d46b9106c7c4482c377b176cb43972 checked in CI; brew only ninja/bison/flex, timeout 25 min.
  CI 48875524707 dispatched; waiter (110 min). Phone untouched on baseline; logger b73s6rd1j running.
- Owner request: stop all polling/logging while CI 48875524707 runs (owner watches it at
  https://github.com/android-a5y7lte/ios-surya/actions/runs/48875524707 and will say "CI done"/"CI failed").
  Stopped waiter bgbmbjr8g (bwdggu32r already finished) and logger b73s6rd1j; TaskStop only stopped the wrapper, the sudo-owned
  tools/sweet-usbnet.sh (pid 4641) and socat (4643) kept running and were killed by pid; UDP 5140 free, no gh pollers.
  Last log: logs/m2v-locked-session.txt. Phone left booted on baseline (cabd902+0200, SB 26/bbd 56 at last check), untouched.
  Next on "CI done": check log (fingerprint, brew step, glslang sha, Compiling versions, --locked, lock cmp), download artifacts
  to ~/ios-vayu-fence/out/m2v-locked/ (waiter is gone: do it by hand with gh run download 48875524707), compare, then install
  with fresh fastboot+usbnet (owner will provide).
- "CI done" (owner): CI 48875524707 (surya-m2v-locked @ 0ecc8aa) SUCCESS, 21:05-21:38Z, image 20260824.0482.1 (macOS 15.7.9, Xcode 16.4,
  iPhoneOS18.5 SDK, rustc 1.98.0 88d9e12ae, llvm@22 22.1.8 poured, bison 3.8.2, flex 2.6.4, ninja 1.13.2, glslang 16.7.0 sha ok).
  Lock sha256 on runner = branch = c145fbfc...; bridge cache MISS (key m2v-bridge-ios-locked-X64-909dfc3f...), cargo --locked build
  passed, cmp lock unchanged. Compiled: serde_core 1.0.228, serde_json 1.0.154, memchr 2.8.3, cc 1.12.0, find-msvc-tools 0.1.16,
  libc 0.2.191, sha2 0.10.9, ash 0.38.0+1.3.281 (= reconstructed Dec 2 set).
  Artifacts ~/ios-vayu-fence/out/m2v-locked/: HakiosMetal 16094960 sha 05812bd2..., libvulkan 17276816 sha 90adb7c8..., CR ebaf4483,
  Info.plist 2e12e119 (same as baseline). NOT installed. Awaiting owner fastboot+usbnet for the install test.
- LOCKED BUILD TEST (CI 48875524707 bundle, HM 05812bd2 / VK 90adb7c8 / CR ebaf4483): fresh fastboot boot, baseline verified, backup slot
  /var/root/HakiosMetal.bundle.cabd902-0200-pre-locked.bak (baseline 599b66a3/bc1aa14c/CR c78337e3), stage /var/root/stage-m2v-locked,
  installed + backboardd kill -9. RESULT: SpringBoard[377] EXIT status 0x6 reason ns 11 (TCC), CoreMotion isTypeInVehicle ->
  NSMotionUsageDescription, ~20 s after respring; launchd respawned SB 399. SAME failure as m2v-reserve/control. => cargo-lock drift
  hypothesis REFUTED (lock + all crate versions matched reconstructed Dec 2 set, same image 20260824.0482.1/Xcode 16.4/rustc/llvm@22).
  Rolled back immediately (live hashes verified baseline). First backboardd after rollback (443) logged 719 DeviceLost (texture/
  buffer/commandBuffer refused after ~3 submits; SB 447 stayed up 2:09, no crash); second respring (backboardd 563, SB 565) clean:
  0 DeviceLost, 0 SB crashes, FB swaps normal. DeviceLost-after-rollback = observation, cause unknown (maybe state left by crash loop).
  Logger bj39gv22l (logs/m2v-locked-install.txt) still running at time of writing.
