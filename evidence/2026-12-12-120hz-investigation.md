# 120 Hz investigation (read-only, 2026-12-12)

No builds, no phone changes, no code changes. Phone state during this work: Vec-reserve bundle live (not rolled back; the brief's
"[baseline / vec-reserve]" was an unfilled template slot).

Sources: LineageOS/android_kernel_xiaomi_surya @ lineage-22.2 (NOT the sm6150 tree, which has no surya); local `dtb/surya/surya-boot.dtb`;
`SURYA_NOTES.md`; local clone of Jagaimozito/ios-vayu (a9a21fa, upstream is newer: 02ca0a5 2026-12-10); public repo
nomorecoolnicknames/hackios-xnu-kernel-vayu (docs t120*, S8 patch, vayu_vsync.c). Downloaded copies are in the session scratchpad only.

## 1. Panel (OBSERVED in the Lineage surya kernel)
- Huaxing NT36672C: `arch/arm64/boot/dts/qcom/dsi-panel-nt36672c-huaxing-fhd-video.dtsi`. Tianma variant is identical in timing (same file layout).
- ONE timing node, `timing@0`: 1080x2400, h-front 73, h-back 40, h-pulse 12, v-front 32, v-back 30, v-pulse 2, `panel-framerate = <120>`.
  htotal 1205, vtotal 2464 (uncompressed counts; with DSC the INTF numbers are in compressed pixels), line period 3.382 us, frame 8.333 ms.
- `dsi_video_mode`, `non_burst_sync_event`, 4 lanes, 24 bpp, DSC 1.1 (1 encoder, slice 540x20, 8 bpp compressed), `qcom,cont-splash-enabled`.
  No `panel-clockrate`: the driver derives the DSI bit clock from the timing.
- `qcom,mdss-dsi-pan-enable-dynamic-fps`, `qcom,mdss-dsi-pan-fps-update = "dfps_immediate_porch_mode_vfp"`, `qcom,dsi-supported-dfps-list = <120 90 60>`.
- Derived (arithmetic, not measured): 90 Hz = vtotal 3285 (vfp 853), 60 Hz = vtotal 4928 (vfp 2496); line rate and clock unchanged.
- Display node `dsi_nt36672c_huaxing_fhd_video_display` (sdmmagpie-sde-display.dtsi:352), DSI ctrl 0, phy 0. MDP at 0x0ae00000;
  `qcom,sde-intf-off = <0x6b000 0x6b800 0x6c000 0x6c800>` (types dp, dsi, dsi, dp), so DSI0 = INTF1 = 0x0ae6b800.

## 2. Does the panel controller need a mode-switch command? (OBSERVED in the driver)
- No. `dsi_display.c`: `dsi_display_dfps_update()` only calls `dsi_ctrl_async_timing_update()` on the DSI HOST controller(s); the porch calc
  (`dsi_display_dfps_calc_front_porch`, comment "Keep clock, other porches constant") stretches VFP. No DCS write to the panel.
- The mode list is built by copying the single timing and changing `refresh_rate` per entry of the dfps list (120, 90, 60 = three modes of one timing).
- The panel's on-command sequence is not rate specific (it is inside the only timing node). Contrast: the OnePlus 7 Pro (guacamole, command-mode AMOLED)
  needed DCS 0x53 for 90 Hz; that mechanism does not apply to this video-mode LCD.
- So: no panel command for 120 Hz. The panel is already programmed with the only timing it has, 120 Hz.

## 3. What our tree does today (OBSERVED)
- The bootloader (ABL) does the display bring-up (`cont_splash_region@9c000000`, 0x1800000; `dfps_data_region@9e300000` also reserved). We never program MDSS/DSI;
  README: "continuous splash from ABL, no refresh kick needed". SURYA_NOTES lists the active panel as 120 Hz (source of that table not recorded).
- Our kernel presents by CPU/GPU copy into the ABL framebuffer. `AppleCLCD` vsync is a software timer `SWEET_FB_VSYNC_US 16667` (patch 0046) with a
  copy throttle `sweetfb_hz` (0056). iOS therefore sees a 60 Hz display (FBSDisplayMode "60Hz" in earlier logs). Nothing reads the panel's real timing.
- Measured copy cost today: ~3.0-3.6 ms a frame (6 copy threads in the fbthread kernel), against an 8.33 ms budget at 120 Hz.
- From this session: SpringBoard scroll on stock baseline / locked / Vec-reserve all feel the same; waited-frame share 69-71 % under activity, max waits 28-138 ms.

## 4. How the ecosystem does it (OBSERVED, public repos)
- vayu (POCO X3 Pro, also a 120 Hz video-mode LCD, NT36672C/CSOT-Huaxing): the bootloader already leaves the panel at 120.0 Hz; their `vayu_vsync.c`
  (read-only, `vayu_vsync=1`) reads the MDP INTF timing registers (VSYNC_PERIOD_F0, FRAME_COUNT, LINE_COUNT) and counted 3600 frames in 30 s.
  Nothing in their 120 Hz work writes DSI/MDP timing or sends a panel command.
- Their 120 Hz work is software only (docs `t120-scroll-120hz.md`, S8 patch, TEST24 105-121 fps): kernel tells iOS a 120 Hz mode (`SyncRate = 120 << 16`,
  `fb_120=1`) and ticks refresh every panel frame; copy path crops 1125x2436 onto 1080x2400 with 6 threads, 3 queued swaps; touch sampled at 240 Hz
  (`touch_hz`); userland: QuartzCore overrides `CA_FORCE_120HZ=1`, `CA_ENABLE_ALL_FRAME_RATES=1`, `CA_ENABLE_HIGH_FRAME_RATE_RESTRICTION=0`,
  `CADisableMinimumFrameDuration(OnPhone)` true, `-[UIScreen maximumFramesPerSecond]` = 120, display links asked for >=60 answered 120.
  Their docs say: it needs the GPU renderer; the software renderer cannot fill 120 frames. Their offsets are for iOS 16.5 20F66 (ours: 20H392): not reusable.
- Not 120 Hz related: ios-vayu NOTES "90 Hz works" is the OnePlus 7 Pro command-mode panel (DCS 0x53 0x30). `vayu_vsync=2` in ios-vayu NOTES is only a plan item.
- Not looked at: hakios-xnu-kernel (yavuzhanozyer) and lopro104 sunfish for display code.

## 5. Dependency order (PROPOSED, nothing done)
0. Measure first (read-only): the unit's real refresh. Options: read INTF1 (0x0ae6b800) TIMING_ENGINE_EN / VSYNC_PERIOD_F0 / FRAME_COUNT from our kernel
   (needs a physmap read helper like vayu's `ml_io_map(0x0ae6b000, 0x2000)`), or just count frames from the registers over 1 s.
   Expected: VSYNC_PERIOD_F0 = htotal_compressed x 2464 and ~120 frames/s. If it reads 60 Hz, ABL chose another rate and a host VFP write would be needed (see 2).
1. Kernel `AppleCLCD`: report a 120 Hz mode to iOS (the IOMFB mode/timing reply; exact selector fields for iOS 16 still to be found by RE), vsync notification
   every 8.333 ms (or from FRAME_COUNT). Keep the 60 Hz path selectable by boot-arg.
2. Kernel copy path: 6 threads at a 8.33 ms budget (copy 3.0-3.6 ms is OK), queue depth, crop vs scale.
3. Touch: Novatek SPI at the panel rate (ours is a different driver than vayu's; surya `novatek,NVT-ts-spi`).
4. Userland: QuartzCore overrides for OUR cache (find CA_* table, the restriction bytes, CADisableMinimumFrameDuration) and UIScreen maximumFramesPerSecond;
   display-link rates in backboardd/SpringBoard.
5. GPU: A618 render budget 8.33 ms. Not a given: A640 (vayu) is stronger; our frames today are not close (scroll waits 10-30+ ms).
- No DSI/MDSS programming, no panel DCS, no PMIC/backlight change is expected; the Qualcomm display driver is not involved because iOS never loads it.

## 6. MEASURED: the panel is scanned at 60 Hz (not 120)

Probe: patch 0200 (branch `surya-vsync-probe` 49bd781, CI 48981267050), image `shim-boot-surya-test5-cpu8-vsyncprobe.img` (fbthread config +
`surya_vsync=1`), RAM boot by `fastboot boot`. Log: logs/vsync-probe-session.txt (git-ignored). INTF1 at 0x0ae6b800, 32-bit reads only, four rounds 30 s apart.

- TIMING_ENGINE_EN=1, HSYNC_CTL=0x01e5000c (htotal 485 compressed pixels, pulse 12), VSYNC_PERIOD_F0=2390080 = 485 x 4928, in all four rounds.
- FRAME_COUNT: 59.969 to 59.977 Hz. LINE_COUNT wraps (independent): 59.990 to 60.011 Hz.
- DISPLAY_V 15520..1179519 = lines 32..2431 (2400 active), so VFP = 4928 - 2432 = 2496: the 60 Hz DFPS entry (porch stretch) of section 1.
- INFERENCE: 120 Hz needs vtotal 2464 (VSYNC_PERIOD_F0 = 1195040, VFP 32) plus a timing flush; pixel clock already fits (485 x 2464 x 120 = 143.4 MHz,
  same as 485 x 4928 x 60). No panel command expected (section 2). Not tried: no register was written.
- Scope: this is the state ABL leaves on a `fastboot boot` path, which is the path iOS uses here. Android boot path not measured.
- This contradicts the assumption taken from the vayu port that the bootloader leaves the panel at 120.

## 7. MEASURED: switch to 120 Hz works (patch 0201)

Branch `surya-fps120` 1fdc031, CI 49004703016, image `shim-boot-surya-test5-cpu8-fps120.img`, RAM boot 21:41:56. Log: logs/fps120-run2.txt (git-ignored).

- Before: the expected 60 Hz state (59.968 Hz). Only CTL0 had INTF1 active. DSI0 TOTAL 0x133f01e4, ACTIVE_V 0x09800020.
- Write: DSI0 TOTAL 0x099f01e4 (timing double buffer), INTF1 VSYNC_PERIOD_F0 1195040, INTF1 CTL flush; all within lines 108..111.
- After: 119.870 Hz, then 119.937 / 119.935 / 119.948 Hz over about 65 s; line counter 1..2464, ~119.97 Hz. The restore path did not run.
- DSI STATUS 0x00002008 before and after. FIFO_STATUS 0x11111310 before, 0x00001310 after (not decoded).
- Not measured: picture quality (owner's observation pending), long-run stability, display off/on at 120, power draw.
- iOS still renders at 60: the software vsync (SWEET_FB_VSYNC_US 16667) and the iOS-side refresh rate are unchanged.

## 8. MEASURED: software vsync at 120 Hz (patch 0202)

Branch `surya-fps120` 2456186, CI 49018472628, image `shim-boot-surya-test5-cpu8-vsync120.img`, RAM boot 22:54:58. Log: logs/vsync120-run1.txt
(split from fps120-run2.txt, where the still-running previous logger wrote it).

- Panel switch as before (119.875 Hz); software vsync then 119.99 to 120.02 Hz in the 5 s windows. No panic or GPU error lines matched.
- Frames: three busy 5 s windows after the switch: swaps/s median 15, max 20; wait for GPU median of window means 28.4 ms.
- Comparison, earlier 60 Hz scroll sessions (content not controlled): m2v-reserve median 19 swaps/s, wait 19.5 ms; m2v-locked 14 (1 window), 33.7 ms.
- INFERENCE: scrolling is limited by rendering (tens of ms of GPU wait per frame), not by vsync; 120 Hz vsync did not visibly raise the frame count.
  Light content before the switch reached 59 swaps/s with 2.9 ms wait; no such load was seen after it, so "does iOS go above 60" is still open.
- Owner's observation of smoothness: pending.
- Owner's observation (vsync120 run): "a bit better - crisper motion, more responsive, but not 2x smoother"; no visible stutter or wrong-speed animations.
  Subjective, not a blind comparison. Fits the numbers: frames are still limited by rendering; 120 Hz scan-out and vsync cut display-side delay.
