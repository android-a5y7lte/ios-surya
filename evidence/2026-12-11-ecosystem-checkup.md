# Ecosystem check-up (2026-12-11), delta since the Dec 8 survey

Read-only: `gh api` (finite calls), `git fetch` of the local clone `~/hakios-xnu-kernel`. Nothing was built or run.
"Works" = what that repo claims. Cut-off for "new": commit date > 2026-12-08.

## a. yavuzhanozyer/hakios-xnu-kernel (HakiOS surya / POCO X3 NFC)

**Correction to the brief:** this repo is not new to the radar. The Dec 8 survey already covered it (sections A and B), and it
has **no commits since Dec 8**: GitHub `pushed_at` 2026-11-22T10:37Z; all branches end on 11-19..11-22 (`main` ae9af139,
`devices` bf358dc0, `common` 14d2d061, `ccr-2bcb1e3b-mgqaxl` 7699414a). Last Wi-Fi commit: 7699414a 11-19 (bad-size board data skipped).
The hakios-developers.com listing (2026-11-17) was not fetched.

Status as `devices/surya/device.conf` records it (this matches the brief; dates are first seen on the phone):
display works (UEFI fb, CPU-drawn, 11-02); touch/buttons/cpu (OSM clocks 1804/2304 MHz) work; audio **works**, both TAS2562s
via ADSP + TERT MI2S, iOS playback and volume (11-03); thermal works; GPU **partial** (A618 steps 1-6 only, GMU/HFI/3D core
not done; hakios-metal targets 642L and does not run on surya); cellular partial: modem up via TZ PAS, GLINK + QRTR,
**39 services**, TFTP + registry (11-03), no IPA/SIM; Wi-Fi partial up to WMI SERVICE READY (11-05); haptics, camera, BT missing.
Note: `devices/surya/README.md` lags device.conf (it still says only the right speaker was heard).

### What they have that ios-surya does not
| Area | Theirs | Ours |
|---|---|---|
| `drivers/` | audio, bluetooth, camera, core, gpu, haptic, input, modem, net, power, storage, wifi (common HakiOS) | shim (touch, audio bit-bang test, UFS), xnu patch series 0001-0158 |
| Modem | `drivers/modem/hakios.mpss.c` (262 KB): SCM PAS `INIT_IMAGE (2,1)` / `MEM_SETUP (2,2)` / `AUTH_AND_RESET (2,5)` / `SHUTDOWN (2,6)` with pas-id 4 (mpss) and 15 (IPA fws), MSA `MP_ASSIGN (0xc,0x16)`; plus `hakios.qmi.c`, `hakios.ipa.c`, `hakios.cell.c`, `hakios.nas.c`; boot-args `modem_sm7150=1 modem_step=10 modem_keep=1 ufs=2` | PAS only for the GPU zap shader (0125-0129). No modem, SMP2P, GLINK, QRTR, TFTP/rmtfs |
| Wi-Fi | `devices/surya/drivers/wifi/hakios.wcn3990.c` (2074 lines, `wcn3990=1..5`), common `drivers/wifi/` (wlfw, wifi, apple80211, sta, lx) + `wifi/lx` Linux shim | none |
| Audio | `devices/surya/drivers/audio/hakios.tas256x.c` + `drivers/audio/hakios.adsp.c` (ADSP up, APR) | `shim/surya_audio.c` bit-bang test, 0090/0092 silent stub |
| `hakios-metal/` | 227 files, C++ Metal driver for Adreno 7c+ Gen3 (642L), with its own msm-style BO/submit layer; **not for A618** | vayu-derived HakiosMetal bundle + Turnip (cabd902) on our SweetGPU/sgu kernel side; working UI |
| `socs/` | only README; the SM7150 facts live in `devices/surya/soc/` (`soc.conf`, `configs/sm7150.config`) | in patches/DT handling |
| Firmware | `devices/surya/pull-firmware.sh`: adb (Android or OrangeFox root adb) pulls touch fw (picks Tianma/Huaxing by the panel on the cmdline), `a630_sqe.fw`/`a618_gmu.bin`/`a615_zap.*`, mounts the FAT `modem` partition read-only itself if needed, pulls `adsp.*`, `modem.*`, `bdwlan.*`, the whole `image/` (jsn registry, `wlanmdsp.mbn`, modem_pr) minus other DSPs, and finds surya's own `bdf_j20g.bin` | ad hoc; `~/surya-backup` partition dumps |

### Build system
HakiOS: `make surya_defconfig` -> `make kernel && make loader` -> `make phone SECS=120` (`mkxnuimg.py` + `xl` take the device from
`CONFIG_DEVICE`), after building a Mu-Silicium UEFI (`devices/surya/uefi/apply.sh`, `build_uefi.py -d surya`). Boot chain:
UEFI -> xnuloader -> XNU 8796.121.2; features by boot-args. Ours: ABL -> `fastboot boot` of a shim image (shim loads XNU,
UFS reads itself), XNU 8796.141.3 + patch series built on GitHub Actions, Metal bundle built by `metal-surya` CI and installed
over USB-net. Porting their code means replacing what their loader provides (UEFI block I/O for UFS, cmd-db/SMEM addresses
as boot-args, their SMMU setup).

### Verdict
- **ready-to-port (as reference):** `hakios.mpss.c` PAS + MSA sequence (same phone, same pas ids, same TZ) and
  `pull-firmware.sh` (pattern; adapt to read from our partition backups instead of adb since Android may be gone).
- **worth-watching:** `hakios.wcn3990.c` (stalled at WMI SERVICE READY / SMMU global fault since 11-06; no activity since 11-19).
- **not-useful for us:** `hakios-metal` (642L only); their UEFI/loader build.

## b. Sweep, commits after 2026-12-08

| Repo | New since Dec 8 |
|---|---|
| Jagaimozito/ios-vayu | 11 commits 12-08..12-10. Wi-Fi-relevant: **ed7615b (12-09) patch 0016 Apple80211 RSN_IE/AUTH_TYPE fix**, WCN3998 LEA2 disabled in ADT. 796ad1a patch 0017 WCD934x GPIO 143 reset + BT defaults. f127be3 CI moved to macos-15 ARM64 (note: our arm64 runners were unavailable 12-08). Rest: diagnostics tools (vayu-diag.py, JSC_useJIT=0 helper) |
| android-a5y7lte/ios-vayu (ours) | pushed 12-09 (our own `surya-m2v-reserve` work); nothing external |
| minhtritt1996/UniXNU-picasso | none (last push 12-01) |
| oosexgang/hakios-xnu-kernel | **299 commits** (164 on 12-09, 36+ on 12-10, 1 on 12-11). Mostly a restructure: `hakios-metal` renamed **Arcturus Engine** (`/arcturus`), Linux-style tree, OpenCore/OpenDuet boot, zh docs. Possibly relevant to our speed work: 0988e7a (no per-draw timer traps, backboardd QoS raised, skip clean VS texture syncs), 62d1e07 (MiniIOMobileFramebuffer frame pacing), 7a9002b (gpuWait backoff reduced, 192 MB BO pool), 0e2b332 (register protection from command buffers, as Linux), 4169059 `gpuhang.py`, frames.py/sbtree.py SpringBoard long-turn tools. Wi-Fi/BT: WCN6750 only (not our chip) |
| oosexgang/hakios-sm7325 | none (12-01) |
| superboyyy/hakios-arm64e-dada | none (10-31) |
| qdizax-w/hakios-sm7125 | none (11-12) |
| HeliumStudio-Dev/hakios-xnu-kernel | does not exist (404); `hackios-xnu-kernel` last push 10-27 |
| dipa-studio/ios-sweet, yavuzhanozyer/ios-sweet | none (10-23, 10-25) |
| nomorecoolnicknames/hakios-sm8150, hackios-xnu-kernel-vayu | none (11-30) |
| coreycusick/ios-guacamole | 59eafe8 (12-11): project continues as "Project Relish" |
| defixoff/hakios-onyx | none (12-07) |

### New to the radar (not in the Dec 6/8 surveys)
- **lopro104/hakios_kernel_google_sunfish** (branch `sunfish-27`) + **lopro104/hakios_device_google_sunfish**: Pixel 4a,
  **SM7150** (same SoC family as surya), iOS 27.2 on xnu-12377. Last push 12-04 (so no post-12-08 commits; created 11-19,
  missed by earlier surveys). README claims: **Wi-Fi works** (modem + WCN3990: scan, WPA2 from Settings, DHCP, Safari, SSH;
  modem stop hangs, `mpss_no_shutdown=1`), **Bluetooth works** (WCN3990 UART, A2DP), **GPU: A618 + Metal plug-in
  (`HAKIOS_METAL_CHIP=618`), Liquid Glass/blur**, speaker via ADSP (+ amp protection fw 12-03), sensors via sensors DSP
  (accel/gyro/ALS: auto-rotate, auto-brightness), video decode (venus). Files: `drivers/board/sm7150_mpss.c` (285 KB),
  `mpss.c`, `wlfw.c`, `wifi.c` (186 KB), `sm7150_wlan_util.c`, `apple80211.c`, `BoardWLAN.cpp`, `kernel/lx/src/lx_80211.c`,
  `sm7150_adsp.c`, `sm7150_rpmh.c`, `sm7150_venus.c`, `adreno_a618.c` (138 KB), `bt_uart.c`/`bt_host.c`.
  Seen through `teamdevds/hakios-miatoll` (created 12-07, SM7125, README copied from the sunfish branch; its own commits:
  "gpu: A618 on miatoll, the SMMU hang fix").
- Pistachio-Project/hakios-davinci (Redmi K20, SM7150-AA, last 12-09): touch/buttons/battery only; sound, Wi-Fi, GPU not started.
- filipdanielisbackagain-art/HakiOS-27-Lacika (Moto G60 hanoip, SM7150): README stub only (12-07).
- hellagarage/ios-sweet-pixel (Pixel 4a on ios-sweet base, 11-06): Wi-Fi probe stub only, no GPU.
- `gh search repos hakios` page 1: ~25 other device repos (klee, beryllium, pgp110, alioth27, thyme, r8q, fajita x4, S20, ...),
  none SM7150/SM7125; not inspected.

## c. Flags
| Item | Flag | Why |
|---|---|---|
| lopro104 sunfish `sm7150_mpss.c` + `wlfw.c` + `wifi.c` + `sm7150_wlan_util.c` | **ready-to-port (best Wi-Fi reference)** | Same SoC and Wi-Fi chip, claims full scan/WPA2/DHCP. Darwin 27 / HakiOS loader base: adapt, not drop-in. Needs the modem first |
| lopro104 sunfish `adreno_a618.c` + Metal plug-in for 618 | **worth-watching (high)** | A618 Metal with Liquid Glass; a second reference for our GPU speed work (different stack from our Turnip/vayu bundle) |
| yavuzhanozyer `hakios.mpss.c` PAS/MSA | ready-to-port (reference) | Surya-proven modem start, 39 services |
| yavuzhanozyer `pull-firmware.sh` | ready-to-port (pattern) | Clean vendor-firmware extraction incl. `bdf_j20g.bin` |
| lopro104 sunfish sensors (`fastrpc=1 sns=2`) | worth-watching | Same SoC family; ADSP sensor path is what surya uses |
| oosexgang 0988e7a / 62d1e07 / 7a9002b | worth-watching | Ideas for backboardd frame pacing/GPU wait, our current slowness topic |
| Jagaimozito/ios-vayu 0016 Apple80211 RSN_IE/AUTH_TYPE | worth-watching | Only matters once we have a radio driver |
| oosexgang Arcturus rename, OpenCore boot, guacamole -> Relish, davinci, Lacika, other hakios-* | not-useful (now) | Different chips or no relevant code |
