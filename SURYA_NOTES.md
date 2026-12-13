# ios-surya — port notes (POCO X3 NFC, `surya`)

Fork of [dipa-studio/ios-sweet](https://github.com/dipa-studio/ios-sweet). The
upstream `NOTES.md` is the sweet (Redmi Note 10 Pro) history and stays as
reference. **This file is the handoff for the surya port.**

## Target

| | |
| --- | --- |
| Phone | Xiaomi POCO X3 NFC, codename `surya` |
| SoC | Qualcomm SM7150 (Snapdragon 732G), same as sweet |
| Panel | **Huaxing** variant (confirmed by the owner while testing postmarketOS) |
| Dev PC | Linux Mint |

## Handoff 2026-12-13: WiFi reference study (branch `surya-wifi`); nothing patched yet

Read-only study. No code changed, phone not touched. Claims about other ports are theirs, not tested here.

### Where the reference code is
- **Use `lopro104/hakios_kernel_google_sunfish`, branch `ios-sunfish` (12fd53b)**: WiFi as XNU patches 0130-0185,
  `bsd/dev/sweet_mpss.c` + `sweet_wlan_util.c` + `sweet_rpmh.c`, `iokit/Kernel/arm/SweetWiFi.cpp`. xnu-8796; 84 patch
  files are byte-identical to ours (same names, up to 0081). Pixel 4a, started by ABL, iOS 16.5: scan, join from
  Settings, DHCP, traffic. Trial apply: see below.
- Branch `sunfish-27` (c574dca) has the same chain as `drivers/board/sm7150_mpss.c` (Darwin 27). Its
  `drivers/board/wifi.c` and `wlfw.c` are for a **different radio (WCN6750, ath11k)**: not our chip.
- `yavuzhanozyer/hakios-xnu-kernel` (surya, main ae9af13; WiFi also on `ccr-2bcb1e3b-mgqaxl` 7699414a).
- `Jagaimozito/ios-vayu` `xnu/vayu/patches/0016` (Apple80211 AUTH_TYPE case 2, RSN_IE case 46). The iOS 16 sunfish
  patches answer AUTH_TYPE (0171) but no RSN_IE match was found in 0170-0185: likely worth adding.

### Bring-up chain (sunfish)
1. **Firmware on the iOS root** (from the phone itself, never in git):
   `/fw/modem/modem.mdt, modem.bNN` (modem partition `image/`); `/fw/rmtfs/{modemst1,modemst2,fsg,fsc}.img`
   (copies; per-device radio data); `/fw/tftp/wlanmdsp.mbn` (+ carrier mbn configs); board data under `/fw/wlan/`;
   optional `/fw/wlan/net.conf` (SSID + PMK).
2. **Power**: RPMh ARC votes `cx.lvl`, `mss.lvl`; crypto and DDR votes (0131). Radio rails ldoa9 640, ldoc1 1800,
   ldoc2 1304, ldoc10/ldoc11 3312 mV + rfclka2 (0147); AOP `qdss` clock.
3. **Modem loader (TrustZone PAS, id 4)**: SHUTDOWN, INIT_IMAGE(mdt), MEM_SETUP, copy segments, share rmtfs memory
   with the modem (SCM MP 0xc/0x16), AOP `load_state modem on`, AUTH_AND_RESET.
4. **Transport**: SMEM 0x86000000, SMP2P (items 435/428), GLINK over SMEM, channel IPCRTR, QRTR.
5. **Services the host must provide**: rmtfs (writes kept in RAM), TFTP (port 4096), service locator (64).
   The modem then loads `wlanmdsp.mbn` and the WLAN firmware service (WLFW, 69) appears.
6. **WLFW (QMI)**: indications, host capability, MSA info, assign MSA memory, MSA ready, capability, board data in
   6144-byte pieces, calibration report, wait "FW ready", CE/service/shadow config, mode mission.
7. **Host driver, in kernel** (ath10k snoc equivalent): registers 0x18800000; SMMU streams 0x240/0x241 through a
   translating identity bank; copy engines, HTC, WMI-TLV, HTT; 16 MB contiguous pool taken 2 s into boot; WPA2
   handshake in kernel; `en0` + IO80211 parent; Apple80211 ioctls; DHCP by configd.

### What must change for surya
| Item | sunfish | surya |
| --- | --- | --- |
| Modem region | 0x8b000000, 152 MB | 0x8b000000, **132 MB** (check our image's span fits) |
| rmtfs buffer (2 MB) | fixed 0xfde01000 | DT: no fixed address; yavuz uses 0x93900000 (CDSP region, unused) |
| WLAN MSA | 0x98d00000, 2 MB | **0x97500000**, DT asks 1 MB (region 1.5 MB) |
| TrustZone buffers | `kmem_alloc` pages | TZ rejected a PAS buffer above 4 GB here (patch 0129): use low-bank memory |
| Board data | bdwlan-sunfish.bin | `bdf_j20g.bin` (yavuz: reference `bdwlan.*` hears nothing) |
| Rails | as above | same values (yavuz, surya) |

### State of the existing surya port (yavuz)
Further than our 12-08/12-11 notes said: modem up, WLFW complete (chip id 0x30214, WLAN.HL.3.2.2-00650), HTC, WMI
SERVICE READY, and a scan that ran but received no frames with the reference board data. `bdf_j20g.bin` was made the
first choice on 11-12; no result with it is recorded. It passes the SMMU untranslated; sunfish translates.
Its pull script and SERVICE READY work are useful; the sunfish patch stack is the better base for us.

### Proposed order
1. Get the firmware files onto the PC, read-only (`~/surya-backup` has modemst1/2, fsg, fsc; **no modem partition
   image, no wlanmdsp.mbn or bdf_j20g.bin located yet**). Never read raw devices from iOS.
2. Dry-run the sunfish WiFi patches on a scratch tree of our series; list conflicts.
3. Port with a boot-arg stage limit, adapting the table above. One RAM boot per gate: modem authenticated,
   then GLINK/QRTR up, then WLFW "FW ready", then scan, then join.

Read in full: `wlfw.c` (27-branch), and in `sm7150_mpss.c` the modem start, run loop, WLFW exchange and SMMU parts.
Only skimmed: the data path, station join and Apple80211 code; the iOS 16 patches by name, file list and excerpts.


### Trial apply and `super.raw` (2026-12-13, PC only)
Tree: apple-oss `xnu-8796.141.3` + the patch set CI applies (199 apply; 0031/0041 need the HFS staging script, not
run; 4 stock patches are for other releases). On top, sunfish `ios-sunfish` 12fd53b patches 0130-0139, 0147, 0149,
0150, 0152-0154, 0159, 0164, 0165, 0167, 0169-0173, 0175, 0178, 0179, 0181, 0185 (30).
- As they are: 23 apply, 7 reject hunks. `sweet_mpss.c` changes all apply.
- With the `bsd/dev/sweet_rpmh.c` hunks of their 0087 and 0107 applied first: **26 apply**, and every `sweet_rpmh_*`
  function the driver calls is defined.
- Left, all small: 0130 (`sweet_mpss_init` declaration + call in `sweet_ufs.c`; also `bsd/conf/files` in 0130/0139),
  0152 (`int swu_no_ht;` in `sweet_wlan_util.c`), 0170 (`SweetWiFi.cpp` line in `iokit/conf/files.arm64`).
- **Not compiled.** CI skips a patch that does not apply with only a warning, so ported patches must be rebased.
- Surya constants still to change in `sweet_mpss.c`: `MPSS_MEMORY_SIZE`, `RMTFS_ASSIGN_PHYS` and `RMTFS_BUFF_PHYS`
  (0xfde01000, 6 MB there), `WLFW_MSA_ADDR/SIZE`, `WLFW_BDF_PATH`, and the `kvtophys` buffers handed to TrustZone.
- `super.raw` is truncated (8961266 sectors; `vendor` starts at sector 10487808): **no vendor firmware in it**. No
  modem image or vendor ROM for surya was found under the home directory (depth 4).


### Port: patches 0203-0205 (2026-12-13). NOT booted, not yet built on CI
- 0203 RPMh votes; 0204 modem + WCN3990 driver + `SweetWiFi.cpp`, as applied; 0205 surya changes (its header lists them).
- Checked here on the CI build tree of run 49018472628 with `clang-18` (not Apple's clang): the five touched C/C++
  files compile with the CI flags, every symbol they reference is in that kernel or in them, and the whole series
  replays from Apple's xnu-8796.141.3 (same 6 skips as before). `tools/xnu-cc.py` needs `CLANG` and `CI_DXB`
  changed for this repo; that local copy was not committed.
- Nothing runs without boot-arg `mpss=1`. One change applies always: RPMh votes now use TCS 1 (TCS 0 = GPU).
- Gates, one RAM boot each: `mpss=1 mpss_step=1` (TrustZone takes header + place, modem not started);
  `mpss=1` (modem up, firmware service to "FW ready", radio off); `mpss=1 wlanprobe=6` (WMI + scan);
  `wlanprobe=7` (join `/fw/wlan/net.conf`); `wlanprobe=8` (service loop, Settings). `mpss_log=1` for every event.
- Unverified on hardware: TrustZone reading from 0x93b00000; the rmtfs buffer at 0x93900000 (yavuz used it);
  the translating SMMU bank; whether iOS userland needs more (sunfish's `sweet-ifnamer`, not ported).
- **Firmware still needed** on the iOS root (from the phone, never in git): `/fw/modem/modem.mdt` + `modem.b*`,
  `/fw/tftp/wlanmdsp.mbn` (+ carrier mbn configs), `/fw/wlan/bdf_j20g.bin`, `/fw/rmtfs/{modemst1,modemst2,fsg,fsc}.img`,
  optional `/fw/wlan/net.conf` (SSID line, then the PMK as 64 hex digits).


### CI result and firmware (2026-12-13, parked for the night)
- CI run 49033848733 (877a637) passed; the log has "Applying patch" for 0203, 0204 and 0205 (only skips: 4 stock
  patches for other releases; one "blank line at EOF" whitespace warning from 0204).
- Kernel: `xnu/out-wifi/kernel.development.sweet` in the main checkout (untracked), SHA256
  `3bb49a4a21fb04e1143992897f1dd7b29a051ad00aa730072768b03851420a47`. Not packed into an image, not booted.
- **Firmware pulled by the owner**: `~/ios-surya/fw-pull/` (`modem/`, `tftp/`, `wlan/`, `rmtfs/`, `audio-adsp/`,
  `MANIFEST.sha256`; manifest not verified yet). Private: listed in `.git/info/exclude`, never commit it.
  The files 0204/0205 name are there: `modem/modem.mdt`, `tftp/wlanmdsp.mbn`, `wlan/bdf_j20g.bin`, the four
  `rmtfs/*.img`. Nothing copied to the phone yet. `audio-adsp/` is for the audio track.
- Board data: use `bdf_j20g.bin` first (what 0205 loads). Basis: surya is J20 and mainline ath10k uses that file
  (per yavuz); **no successful scan with it is recorded** (sunfish used its own `bdwlan-sunfish.bin`).
  `bdf_j20i.bin` (karna) is the fallback.
- Next session: verify the manifest, check `modem.mdt`'s span fits 132 MB, look at `fsg.img` being 10 MB (sunfish's
  comments assume 2 MB; its write overlay is capped at 2 MB), then `mpss=1 mpss_step=1`.

### Step-1 image packed (2026-12-13); not booted
- `fsg.img` (10 MB): no change to 0205. 0204 reads the rmtfs files from `/fw/rmtfs/` on demand, by sector offset, into the
  2 MB shared window; file size does not matter. Writes are ignored. The "fsg is 2 MB" comment belongs to the write
  overlay in sunfish's `sunfish-27` branch, which is not in our port.
- `modem.mdt` span is 0x8b000000-0x93400000 = exactly 132 MB: fits `MPSS_MEMORY_SIZE`.
- `fw-pull/MANIFEST.sha256` verified (341 OK). `fw-pull/MANIFEST.wifi.sha256` = the 310 entries without `audio-adsp/`.
- Image: `shim/out/shim-boot-surya-test5-cpu8-wifi-step1.img` (main checkout), SHA256 93f95ef6...36534: vsync120 args +
  `mpss=1 mpss_step=1`, kernel 3bb49a4a...0a47.
- The firmware is NOT in the image: the driver reads `/fw/` on the iOS root and waits 300 s for `modem.mdt`. Copy it
  first over USB from the `vsync120-bl` image, then RAM boot the step-1 image.
- Expected at step 1: "mpss_step=1: image in place, the modem is NOT started", then "failed to start" (by design).
- Ecosystem since 12-11: sunfish `ios-sunfish` unchanged; `sunfish-27` added modem restart and QRTR flow-control fixes;
  `Pistachio-Project/hakios-davinci` commit title says Wi-Fi now runs by default (not inspected). No new commits:
  yavuzhanozyer, Jagaimozito/ios-vayu, teamdevds/hakios-miatoll.

### Second reference: davinci (read 2026-12-13; their claims, not tested here)
`Pistachio-Project/hakios-davinci` b86913f is board config only. Driver read: `drivers/board/sm7150_mpss.c` at kernel
commit 870d7723 (cited by its notes; reachable through `lopro104/hakios_kernel_google_sunfish`).
- **PAS_SHUTDOWN before the first load**: davinci skips it by default (`mpss_no_shutdown=1`): the call "never came
  back" early in boot under their Darwin 27 kernel, but answered at once under 16.5. yavuz's surya driver only calls
  it at teardown. Our 0204 always calls it, so step 1 runs it. A hang would end the log at "about to ask TrustZone
  to give up a modem image it may hold".
- SCM "interrupted" resumes: 100 here, 1<<20 there (the modem's authentication ran out). Matters at full `mpss=1`.
- Same as ours: rail/crypto/DDR votes, QMI/rmtfs handler, modem region, 2 MB rmtfs. Theirs: rmtfs from loader low
  memory, plain kernel pages for TrustZone, MSA 0x97d00000, board data by chip board id, no ldoc11 (surya's DT has it).

### Step-1 image repacked with the shutdown skip (2026-12-13); not booted
- 0205 (523569a): no PAS_SHUTDOWN before the first load (`mpss_no_shutdown=0` restores it), 1<<20 SCM resumes.
- CI run 49124639209 passed; 0200-0205 applied (skips: the 4 stock patches). Kernel `xnu/out-wifi2/`, SHA256
  53f605c7...a269 (main checkout, untracked).
- `shim/out/shim-boot-surya-test5-cpu8-wifi-step1.img` now holds it, SHA256 deb2dac0...d07a. The earlier image is
  renamed `...-old-523569a-parent.img`.
- Expect "first load: the shutdown call is left out", then "image in place, the modem is NOT started". If TrustZone
  "does not take the modem's header", add `mpss_no_shutdown=0` to the args.

### STEP 1 PASSED on the phone (2026-12-13 17:48)
- Image `...-wifi-step1.img` (kernel 53f605c7...). Log `logs/wifi-step1.txt` (main checkout, not in git).
- Observed: rail, crypto and DDR votes ok; no PAS_SHUTDOWN; TrustZone took the header (PAS_INIT_IMAGE from 0x93b04000)
  and the region (0x8b000000 + 0x8400000); all segments copied; rmtfs memory (0x93900000) shared with the modem;
  "mpss_step=1: image in place, the modem is NOT started". Phone stayed up (SSH answered). The segment hashes are
  checked only at AUTH_AND_RESET, which was not run.
- `/fw` from the first copy (Boot A, COPY-OK, then Power+VolDown) was GONE in the next boot (mount replayed the HFS
  journal). Cause unknown; guess: writes not yet on flash at the hard reset. The phone has no `sync` or `reboot`.
  It was copied again during the driver's 300 s wait (SHA256 ok, ~90 s). After any reboot check `/fw` exists.
- Next: `shim/out/shim-boot-surya-test5-cpu8-wifi-step2.img` (`mpss=1 mpss_log=1`: modem started, to "FW ready",
  radio off). Packed, not booted.

### STEP 2 PASSED on the phone (2026-12-13 17:51): modem running, WLAN firmware READY, radio off
- Image `...-wifi-step2.img` (`mpss=1 mpss_log=1`). Log `logs/wifi-step2.txt` (main checkout, not in git).
- Observed: AUTH_AND_RESET ok ("TRUSTZONE HAS AUTHENTICATED AND STARTED THE MODEM"), GLINK + IPCRTR up, rmtfs opened
  fs1/fs2/fsg (3 writes ignored, no read errors), TFTP served wlanmdsp.mbn, "THE WLAN FIRMWARE IS READY", then
  "wlanprobe not set: stopping before mission mode". No panic; phone alive past 40 s of modem life.
- Not errors: "MPSS CRASH: SFR Init..." is the modem's start-up text; "TFTP client error 9" carries "End of Transfer".
- `/fw` survived this reboot.
- Board data: inferred loaded (no "no board data" line, and ready was reached). Board/chip id NOT seen.
- **Logging gap**: `mpss_log=1` and `mpss_dump` do not exist in our port (earlier notes were wrong). `ev()` only fills
  the `kern.sweet_mpss_events` sysctl buffer, and the phone has no `sysctl` tool. Before `wlanprobe=6` (scan), make
  `ev()` also printf under `mpss_log=1` (0205, one CI build) or build a small sysctlbyname reader.

### Before the scan: yavuzhanozyer's scan attempts (read 2026-12-13; their observations, from commit messages)
No scan log files are in their repo; the record is in the messages of `devices/surya/drivers/wifi` commits.

| Symptom | Their fix | In our driver |
| --- | --- | --- |
| Channel events, but no scan event, no frame (b7b47c34, e5cdfbde) | scan/requester ids need prefix 0xA000 (c03704ad) | yes |
| All channels scanned, up to 635 000 frames heard, no beacon to host | HTT setup + RX ring (bbf4c239, ab7b525d) | yes |
| Noise floor -117 dBm, no network | chain masks 0x3 (4fc6c462): still deaf | yes |
| Phone hung during scan, three times | HTT ring had been on the audio DSP's image (faecee97) | ours is kernel memory |
| Still deaf: -117/-119 dBm, not one frame | `bdf_j20g.bin` instead of reference `bdwlan.*` (c82aa71c, 11-12) | yes |
| Firmware does its own regulatory (events 0x3a001) | send country (e7e02b7a) | **no** (sunfish scans without it) |

- No result with `bdf_j20g.bin` is recorded (last surya Wi-Fi commit 11-19 is about a bad-size board file).
- Chip gives no board id (0xff), chip id 0x30214.
- Our log at `wlanprobe=6 mpss_log=1`: "scan STARTED", "scan COMPLETED ... channel visits, beacons, BSS", "BSS ..." lines.
  It does NOT print noise floor or frame counts; if deaf, add channel-info logging to tell deaf from a lost data path.
- Fallback to karna's board data needs no rebuild: the path is compiled in, so put `bdf_j20i.bin` on the phone under
  the name `/fw/wlan/bdf_j20g.bin` (keep the original beside it), then reboot.

### STEP 3 PASSED on the phone (2026-12-13 18:08): the scan receives
- Kernel 48700f4 (CI 49130585957, `xnu/out-wifi3/`), image `...-wifi-step3.img` (`mpss=1 wlanprobe=6 mpss_log=1`).
  Log `logs/wifi-step3.txt` (main checkout, not in git; it names neighbouring networks, keep it out of git).
- Observed: board data 26328 bytes (`bdf_j20g.bin`), chip id 0x30214, FW ready, rails voted (all 0 = ok), SMMU bank 60,
  WMI READY, HTT 3.89, passive scan completed: 38 channel visits, 12 beacons, 9 BSS on 2.4 and 5 GHz (-40 to -87 dBm).
  No modem restart, phone stayed up. So `bdf_j20g.bin` works; the j20i fallback is not needed.
- The firmware reports MAC 00:00:00:00:00:00; the driver uses the fixed local address 02:00:5e:77:e0:01.
- Next: join. `tools/wifi-netconf.py` writes `/fw/wlan/net.conf` from the PC (WPA2-PSK only), then
  `...-wifi-step4.img` (`wlanprobe=7`: join, DHCP test). Not booted.
- Seen in all three WiFi boot logs, so not the radio: userland crash reports for AegirPoster, PosterBoard (step 2),
  assetsd and speech services. A lead for the wallpaper backlog item on `surya`.

### STEP 4 on the phone (2026-12-13 18:16): join refused, AP uses a TKIP group cipher
- Image `...-wifi-step4.img` (`mpss=1 wlanprobe=7 mpss_log=1`), log `logs/wifi-step4.txt` (not in git).
- `/fw` and `/fw/wlan/net.conf` survived the reboot. Scan again 9 BSS; net.conf loaded; BSS picked (2.4 GHz, -52 dBm).
- "JOIN: the AP's group cipher is not CCMP: not supported yet" (group type 2 = TKIP). No authentication or
  association was attempted, DHCP not reached. Phone stayed up.
- PC's `nmcli` confirms the owner's AP is WPA+WPA2 mixed, pairwise TKIP+CCMP, group TKIP, on both bands.
- To test the join: set the AP to WPA2 only with AES (CCMP), or use a CCMP-only network; same image and net.conf
  (same name and passphrase). TKIP group support in the driver would be the alternative (kernel work, CI build).

### Plan from 2026-12-13 (owner): usable Wi-Fi in four sessions
- **A (now)**: TKIP group cipher in the driver, then one `wlanprobe=7` join on the owner's unchanged mixed-mode router.
- **B**: Apple80211 and wifid; scan results reach the framework. **C**: Settings -> Wi-Fi lists networks, password
  prompt, join + DHCP, no PC. **D**: polish, auto-join at boot, remembered networks.
- Push each session's work to `surya-wifi`; the owner says "CI done" for each build.
- **Fallback:** if TKIP driver support stalls, the user can switch the router to WPA2/AES-only to test join without the
  TKIP work.

TKIP reference check (read before writing):
- No TKIP in the sunfish, sunfish-27, davinci or yavuzhanozyer WCN3990 drivers.
- `teamdevds/hakios-miatoll` `kernel/lx/src/lx_wpa.c`/`lx_80211.c` (mac80211 shim): 32-byte group key, the two Michael
  keys SWAPPED for a station, MIC-failure countermeasures.
- `Jagaimozito/ios-vayu` `userland/wland/radio.c` (same raw WMI as ours): cipher 2, txmic/rxmic 8, but NO swap. Their
  README claims CCMP only, so that path looks untested. 0205 follows miatoll, wpa_supplicant and ath10k.
- 0205 change: accept group type 2; 32-byte GTK, swapped; install key with cipher 2 and MIC lengths 8; drop frames
  with a Michael error (rx attention bit 28). No trailer to trim in native-WiFi decap. Not done: TKIP countermeasures
  (MIC failure report, 60 s back-off). No rekey change (the access point starts group rekeys; already handled).

What sessions B/C already have (read, not tested): 0204 carries sunfish's `en0`, IO80211 parent, Apple80211 ioctls and
Settings join (the PMK is derived in the kernel; `wlanprobe=8`). Sunfish says join from Settings works. Missing here:
the `wlan` node in `tools/mkadt.py` (wifid's launchd job needs it) and `userland/net/sweet-ifnamer.c` (without it wifid
blocked and SpringBoard never drew, on sunfish: add both together).

### Session A passed (2026-12-13): TKIP join + DHCP on the unchanged WPA/WPA2 mixed router
- Kernel f110f39, CI run 49136542548 (the first run, 49134772397, never got a runner; rerun used `macos-15-intel`).
  Image `shim-boot-surya-test5-cpu8-wifi-step4-tkip.img` (sha256 1faf19c485386711...), RAM boot, `wlanprobe=7 mpss_log=1`.
- Observed: 2.4 GHz BSS, group type 2; auth, assoc, 4-way handshake, pairwise (SEC_IND 6) and group (SEC_IND 4) keys;
  CONNECTED; DHCP lease; router ARP; 3 of 3 pings (2.3-4.6 ms). No panic, USB net still up. Log `logs/wifi-step4-tkip.txt`.
- Inferred, not shown by the log: TKIP group-frame decryption works (router ARPs arrived before the phone had an
  address, so they were very likely broadcasts).
- Not tested: a group rekey, a long-lived link, traffic from iOS itself (`wlanprobe=7` only runs the driver's test).
- Next, session B: add the `wlan` node (`tools/mkadt.py`) and `sweet-ifnamer` together, boot `wlanprobe=8`.

### Session B (wifid): ready to boot 2026-12-13
- No CI build: kernel f110f39 already has `SweetWiFi.cpp`, Apple80211 and the `wlanprobe=8` station loop.
- `tools/mkadt.py`: sunfish's `wlan` node. `userland/net/`: sunfish's `sweet-ifnamer.c` and `sweet-wifi-client.c`,
  unmodified, `build.sh` (theos 16.5 SDK). `tools/surya-netboot.sh` runs the ifnamer at boot; installed on the phone
  (old script kept as `/var/root/bin/surya-netboot.sh.before-wlan`).
- Image `shim-boot-surya-test5-cpu8-wifi-wifid.img` (`wlanprobe=8 mpss_log=1`), packed from this worktree.
- Check after boot: home screen draws, then `ssh root@192.168.7.2 /var/root/bin/sweet-wifi-client` lists networks.
- If SpringBoard stays on the logo: RAM-boot the step4-tkip image (no `wlan` node), which undoes it.

Session B boot result (2026-12-13, log `logs/wifi-wifid.txt`):
- Observed: no panic; `wifid` and SpringBoard running (screen not yet checked by eye). `IO80211Interface` published for
  `en0`. The driver joined `net.conf` by itself (`wlanprobe=8`), DHCP, `en0` up with the lease. `wifid` sends Apple80211
  requests and gets scan results (type 103, `nbss=9`). A few gets return 102 (types 96, 97, 115, 346).
- Not working: `sweet-wifi-client` gets `devices: -1` (NULL from `WiFiManagerClientCopyDevices`), also when signed with
  `com.apple.wifi.manager-access` (theos `ldid` needs `libcrypto.so.1.1`: core18 snap, `LD_LIBRARY_PATH`). Cause unknown.
  Next check: what Settings -> Wi-Fi shows.

- **Settings -> Wi-Fi (owner, same boot):** home screen normal, switch on, neighbours listed with bars and locks, the
  joined network on top with "Weak Security" and a spinner (no tick); detail page renders.
- Then ran sunfish's unmodified `sweet-wlan` once (`userland/net/`, installed in `/var/root/bin`): service for `en0`
  published, default route moved to `en0`. Not at boot yet; effect on the spinner to be reported.

- **Later the same boot (owner):** blue tick on the joined network and the Wi-Fi symbol in the status bar. The capture
  of that window (`logs/wifi-settingsjoin.txt`, 914-1040 s uptime) has no ASSOCIATE (type 20) or DISASSOCIATE from
  `wifid`, so how the state changed is not known yet.

- **Explained (capture at 1042 s):** "Forget This Network" sends DISASSOCIATE (type 22), which the driver accepts and
  ignores; no ASSOCIATE followed. The phone stayed joined and Settings showed the network as current again (tick,
  icon), with no password prompt. "Weak Security" is iOS's label for WPA/TKIP: expected on this router.
  So a password join from Settings is **not tested yet**, and Forget does not disconnect (to fix).
- Test set up: `/fw/wlan/net.conf` renamed to `net.conf.off` (rename it back to restore driver auto-join);
  `surya-netboot.sh` now ends in `sweet-wlan --monitor` (installed). Next boot of the `wifi-wifid` image: join from
  Settings.

### Password join from Settings: failed, cause found (2026-12-13, `logs/wifi-pwjoin.txt`)
- Observed: without `net.conf` the driver stayed disconnected; Settings listed networks and asked for the password;
  "Unable to join". No ASSOCIATE reached the driver. `wifid` aborted 4 times (`CrashReporter/wifid-*.ips`):
  `-[__NSDictionaryM __setObject:forKey:]` with nil. Disassembly: it stores `PRIVATE_MAC_ADDRESS_VALUE` from
  `MGCopyAnswer("WifiAddressData")`, which was nil.
- Fix to test (inferred from sunfish's `mkadt.py`): `/chosen` `mac-address-wifi0` (the driver's 02:00:5e:77:e0:01) and
  `mac-address-bluetooth0`. No CI build: image `shim-boot-surya-test5-cpu8-wifi-wifid-mac.img`. Sunfish notes that
  MobileGestalt derives UniqueDeviceID from these, so a one-time icon rebuild or similar is possible.

### Join refused inside iOS with -3903 (2026-12-13, unified log, `logs/wifi-pwjoin2.txt` boot)
- With the MAC properties: no `wifid` crash; SET 22 and SET 422 reach the driver, no ASSOCIATE. `wifid`'s own log:
  `Attempting to join WPA network` -> `Failed to associate with the home network: -3903` (`isWPA=1`, `Not using Private Mac`).
- Read logs like this: copy `/var/db/diagnostics` (newest `Persist`, `Special`, `timesync`) and `/var/db/uuidtext`,
  then `~/macos-UnifiedLogs/.../unifiedlog_iterator -m log-archive` (clock restarts each boot: use `boot_uuid`).
- Change (inferred; sunfish notes the same error for missing capability bits): 0205 also advertises TKIP (1), TKIP MIC
  (12) and WPA (13) in CARD_CAPABILITIES. Needs a CI build.

### Screen freeze on the MAC-address boot (2026-12-13)
- Owner: home screen stuck half drawn for ~10 min; forced restart.
- Observed (`logs/wifi-pwjoin2.txt`): no panic; from 354 s uptime the GPU stops retiring work (`SWEET GPU: user wait
  for 5807 timed out: fence 5805`, 40 lines). Not in the three earlier Wi-Fi captures. The join taps were at 72-79 s.
- Not established: the cause. It began about when the PC started copying `/var/db/diagnostics` and then the 3.2 GB
  dyld cache off the phone; the image also changes the device ID (MAC addresses). Watch for it on the next boot.

### Password join from Settings works down to the link (2026-12-13, `logs/wifi-wpacaps.txt`)
- Kernel 29e8281, CI run 49151336469; image `shim-boot-surya-test5-cpu8-wifi-wpacaps.img`; no `net.conf`.
- Observed: ASSOCIATE (PMK, kind 6) reached the driver at 214 s; auth, assoc, 4-way, TKIP group key, CONNECTED, DHCP,
  `en0` up. `wifid`: `Completed Apple80211AssociateAsync (0)`, ASSOC END err=0, IPConfigurationBusy cleared; Settings
  logged `new state Associated`. No wifid crash, no GPU stall.
- Open: Settings still showed a spinner.

### Why Wi-Fi does not become primary after a Settings join (2026-12-13, unified log)
- Observed: spinner stays (also after Forget). `en0` routes are `[never] [SCOPED]`. At boot, with no network joined,
  `configd` itself logs `NetIFCopyCurrentWiFiNetwork returned NULL for en0` + `SetInterfaceRank(en0) = Never`; after the
  join `wifid` sets `Default`, but no release by `configd` follows. The boot that showed the tick (driver joined by
  itself before `configd` looked) has no `Never`.
- Inferred: `configd`'s stale `Never` keeps `en0` non-primary, and that causes the spinner. Not proven.
- Tried: `suryanet` now publishes USB with `PrimaryRank Last` (installed, old binary `suryanet.before-rank`), and the
  manual USB default route was deleted on the running phone. Neither moved the primary interface. The netboot script
  still adds that static route at boot.
- `configd` restart (owner approved) did not test it: after `kill`, launchd respawned `configd`, then USB SSH, ping and
  the log stream stopped, and `en0` did not answer from the PC either (cause not established; a guess is that the new
  `configd` cleared the interface addresses). Do not repeat this on a phone with only USB to reach it.

### Auto-join boot: spinner stays with `en0` primary (2026-12-13, `logs/wifi-autotick.txt`)
- `net.conf` restored; driver joined at 12 s; default route on `en0`, `ue0` second; no `Never` rank on `en0` in this
  boot; clock set from the network. Settings (owner): spinner. Settings logged `new state Associated`,
  `isAssociating=0`.
- So the `Never`/primary-interface explanation above does **not** account for the spinner. Cause unknown. No captive
  network evaluation seen in the unified log.
- Next idea: disassemble WiFiKit (needs the 3.2 GB dyld cache off the phone, about an hour) to find what draws it.

### Spinner: cause found via sunfish (2026-12-13)
- sunfish `docs/notes-history.md` (10-29): WiFiKit `-[WFNetworkListController _updateCurrentNetworkIPState]` draws the
  spinner until `WFIPMonitor` sees an IP under the en0 Wi-Fi service of the preferences.
- Ours: `preferences.plist` has `B865BA05-...` for en0, `sweet-wlan` published under sunfish's `4CD8DB21-...`.
  `userland/net/sweet-wlan.c` now reads the en0 service ID from the preferences (installed; old binary
  `/var/root/bin/sweet-wlan.before-svcid`; run once on the live boot). Settings result: awaiting the owner.

### Session D start (2026-12-13)
- Phone state: `com.apple.wifi.plist` has 0 known networks (the owner had used Forget); `wifid` logs
  `GET KNOWN NETWORKS LIST err=2` and, at boot, "device not yet unlocked. Not fetching network list". It did call
  `SecItemAdd` for the password. `net.conf` renamed to `net.conf.off` again.
- Test: join from Settings, wait 5 min (keychain to storage), restart, see whether `wifid` sends ASSOCIATE by itself.
  If not, sunfish's references: `tools/sweet-known-networks.py`, `libhakios-scanage`.
- Open driver item: Forget (DISASSOCIATE, 22) does not disconnect; needs a CI build.
- Ecosystem check: `evidence/2026-12-13-ecosystem-check.md` on branch `surya`.

- Session D boot: after a password join `wifid` flushed 1 known network to the plist. The record
  `State:/Network/Service/<en0 id>/IPv4` disappears after being published (seen with `sweet-scget`, sunfish's, now in
  `userland/net/`). `sweet-wlan --monitor` now republishes when it is gone (installed; one removal seen, then it
  stayed). Spinner result with that: awaiting the owner. USB (`ue0`) is still iOS's primary interface.

- Owner: **blue tick** after closing and reopening Settings. Still no status-bar icon, Safari blank. Observed then:
  default route and `State:/Network/Global/IPv4` on `ue0` (`surya-usb`), `en0` only scoped; the PC was not forwarding
  for 192.168.7.0/24 (no NAT rule), so app traffic had nowhere to go. Inferred: `configd`'s `Never` on `en0` (boot
  without a joined network) keeps USB primary, hence both symptoms. `net.conf` restored for a clean boot.
- Session D not verified yet: the network is in the plist; a restart without `net.conf` with `wifid` joining is untested.

### Safari black page on the clean boot (2026-12-13)
- Observed: `en0` primary, TCP to 1.1.1.1:80/443, apple.com and example.com all connect from a shell; Safari's log
  has a `status 200` right after the NTP step; `example.com` still black/loading for the owner. Certificate
  `TemporalValidity` failures only before NTP (clock 1970 for the first minute).
- Kernel log: `MTL2[com.apple.WebKit.GPU]: not listed (/var/local/mtl2-clients): no Metal device`.
- Test (reversible): added `com.apple.WebKit.GPU` to `/var/local/mtl2-clients` (old list in
  `mtl2-clients.before-webkit`). Result: awaiting the owner.

### Confirmed working by the owner (2026-12-13, clean boot with `net.conf`)
- Blue tick in Settings; Safari renders real pages after `com.apple.WebKit.GPU` was added to
  `/var/local/mtl2-clients` (on the phone only; no script sets it); DHCP, DNS, routing; speedtest.net 35.69 Mbps;
  join at boot without the PC.
- The join at boot is the driver reading `/fw/wlan/net.conf`. `wifid` rejoining a Settings-saved network after a
  restart without that file is **untested**.
- Open: no status-bar Wi-Fi icon (backlog in `SURYA_NOTES.md` on `surya`: investigate with the Settings Wi-Fi
  disassembly); Forget does not disconnect (DISASSOCIATE ignored, needs a CI build); clock is 1970 until NTP, so
  HTTPS certificate checks fail in the first minute.

### Session D: why saved networks were not rejoined (2026-12-13)
- Observed on a boot without `net.conf`: `wifid` auto-join runs after unlock, scans, matches the home network, then
  `SecItemCopyMatching` -25300 -> "No password found ... unsuitable". At join time `securityd` logged
  `ks_crypt: e00002c7 failed to 'oe' item (class 8)`: `AppleKeyStore` selector 10 (wrap_key) was unimplemented
  (261 refused calls per boot), so **no keychain item of any app could be saved**.
- Fix: patch 0206 answers selectors 10/11 the way sunfish's MiniAppleKeyStore does (reversible obfuscation, no
  secret: keychain items are effectively plaintext on flash). CI dispatched; kernel not yet tested.
- Test after install: set `net.conf` aside, join once in Settings with the password, restart, no tapping.
- `net.conf` restored meanwhile (join at boot by the driver; verified `en0` active).

### Parked 2026-12-13 night
Working: scanning, join from Settings, join at boot via `net.conf`, DHCP + DNS + full routing, 35 Mbps real throughput, Safari rendering.
Next, when the owner says "CI done" (do not watch CI): pack run 49168473352 (#190, patch 0206) as a RAM-boot image,
set `net.conf` aside, join once in Settings with the password, wait 5 min, restart, and see whether `wifid` rejoins.
Until then the phone keeps `net.conf`. Backlog: `SURYA_NOTES.md` on branch `surya`.

## Handoff 2026-12-08: composition glitches FIXED (patch 0198); next is GPU speed

**Result (owner, 3+ min of scrolling/typing/swiping and screen off/on):** glitches gone, they do not come back with use,
screen off/on works. Scrolling and app opens are still laggy.

**Root cause.** The surya display path never waited for the GPU. SwapEnd only recorded the frame and the vsync timer
CPU-copied the surface to the panel. HakiosMetal deliberately does not wait in backboardd, because it expects the
kernel's swap to (the 0243 comment in `NativeBridgeMetalFrontend.mm`). Frames were copied while still being drawn.

**Fix (`xnu/patches/0198`).** A present thread, kicked by the vsync timer, waits for the last GPU submission made before
the swap, cleans+invalidates the CPU's view of the surface and copies it. The timer never blocks on the GPU. No give-up
rule: every frame waits up to `sweetfbwait` ms (default 1000, 0 = off), then is copied as is. A panel lock keeps a
late copy from repainting during the power-off fade. Statistics every 5 s (`SWEET FB: 0198 ...`) while frames come.
It waits for all work submitted before the swap (surya's 0x7b imports are not tied to surfaces, unlike vayu's gpuFence).

- The first version waited on the timer thread and stopped waiting after 3 late frames: less glitching, then it crept back.
- Did not change the glitches: `sweetmtlsyncsubmit=1` alone, flushing every IOSurface in the frontend (slower),
  `TU_DEBUG=sysmem` (worse, black patches).
- Not covered: SwapWait is still a no-op, so backboardd can redraw a surface the kernel has not copied yet. Counted as
  "same surface again": 13 of 405 copies in the test boot, with no visible glitch reported.

**Tested configuration.** Kernel: CI xnu run 48153243415 (commit 2549bf1, built on `macos-15-intel`: arm64 runners
were unavailable). Image: `shim/out/shim-boot-surya-test5-cpu8-fbthread.img` (RAM boot only). Metal bundle: plain
vayu cabd902 + `userland/turnip-surya/0200` (CI 47708534543). `/var/local/mtl2-tu-debug` = `noubwc,flushall`.
Build:

    CPUS=8 ARGS="sweetgpu=18 sweetzap=1 sweetusb=2 sweetmtl=1 sweetgpulevel=7 sweetbwap=1 sweetgpufloor=4 sweetmtlsyncsubmit=1" tools/surya-test4.sh KERNEL 5

Keep `sweetmtlsyncsubmit=1`: it makes backboardd's work reach the kernel before its SwapEnd. 0198 was never tried
without it.

**Measured under load** (three busy 5 s windows, 15 s in all, a small sample): 14 frames/s copied, 70 % had to wait,
mean wait 36 ms (max 124 ms, none over the limit), copy 3.9 ms. GPU submit-to-seen-done mean 48 ms (max 148 ms) with
about 24 submissions/s; an earlier boot reached a 117 ms mean. That figure includes queueing and detection delay: it
is NOT the execution time of one job.

### Next session: GPU speed (nothing started)

Observation to explain: in 3 of 5 busy windows the cycle counter read ~800 MHz effective, i.e. the core looked busy
nearly all the time at the top clock (in the other two ~120-130). If the counter is right, clock policy is not the
first limit; the work itself or its memory bandwidth is. Check in this order, one change at a time, using the 0198
statistics plus the owner's eyes:

1. `TU_DEBUG`: drop `flushall`, then `noubwc` (config file + respring, no build). Both are costly debug options added
   against these glitches before the cause was known (section "TU_DEBUG = noubwc,flushall" below).
2. Split queueing from execution: GPU timestamps at the start and end of each submission (kernel patch), and jobs per frame.
3. Confirm the busy figure with a real busy counter; do not rely on the cycle counter alone.
4. Memory bandwidth: is the AP-side RPMh vote (`sweetbwap=1`, 0188) really in effect? The GMU-side DCVS_BW_SETTING is 0
   (0190, as ios-redfin). Measure a fill/copy rate against a Linux or Android figure for this phone.
5. Clock floor/boost (0192-0195), boot-args only: `sweetgpufloor`, `sweetgpuboostms` A/B.
6. Submit path: CP_WAIT_FOR_IDLE per submission, fence waits polling with IOSleep(1), the cost of `sweetmtlsyncsubmit=1`.

### 2026-12-08 later: TU_DEBUG flags removed; speed analysis (no build)

- `/var/local/mtl2-tu-debug` is now **empty**. Owner: no glitches (dock, Settings, icons) with both `flushall` and
  `noubwc` off. This supersedes the section "TU_DEBUG = noubwc,flushall kills the composite glitches" and list item 1.
  Saved lines on the phone: `.pre-noflushall` (noubwc,flushall), `.pre-noubwc` (noubwc).
- Speed: owner felt no further change from dropping noubwc. The kernel figures do NOT show a reliable gain either:
  busy fps / mean wait / done-after were 14.4 / 36 / 48 ms (both on), 17.7 / 22 / 27 ms (flushall off),
  14.5 / 29 / 42 ms (both off). Short samples, uncontrolled content.
- Clock (code reading): levels 7=top asked, floor 4, every submit boosts to top for 1000 ms, IFPC/SPTP off. While frames
  flow the top clock (800 MHz) is already requested: little headroom in boot-args. Not verified that the GMU holds it:
  the floor code skips re-writing an unchanged level.
- Submit path (code reading): no wait of tens of ms found. Per submission two CP_WAIT_FOR_IDLE and a flush of the whole
  32 KiB ring; fence waits poll with IOSleep(1) (~1.15 ms).
- The cycle counter is not a trustworthy busy measure (readings are spread from <200 to 800); the "busy all the time"
  reading above is unconfirmed.
- Proposed next (not built): per-submission GPU counter at start and end -> execution vs queue time and busy share.

### 2026-12-08: GPU timing result (patch 0199, branch `surya-0199-timing` @ 9a22582, not merged)

Boot `shim-boot-surya-test5-cpu8-gputiming.img` (CI 48161637013). Routine: 60 s scrolling Settings + 60 s swiping home
pages. Ten busy 5 s windows (51 s), 1355 jobs, no lost samples, no panic or timeout:

- Every GPU job came from **backboardd**; no other process submitted.
- Run time per job: mean 15.6 ms, max 50 ms, 52 % over 16.7 ms. 26.7 jobs/s, 16 frames/s copied to the panel.
- Queued behind earlier jobs: mean 12 ms, max 137 ms.
- GPU running 42 % of the time (17-71 % per window): idle more than half the time while scrolling.
- Core clock while running 798 MHz: clock settings are not the limit (list items 3 and 5 closed).
- Frontend (log slice): median command buffer 8 render passes, 86 draws, ~9.3 Mpx of pass area (screen is 2.7 Mpx).

So there are two limits: heavy composite jobs (guess: memory bandwidth, not tested), and something outside the GPU that
leaves it idle (not identified).

### 2026-12-09: backboardd profile while scrolling (tsample; branch `surya-tsample`, CI 48168600050)

CPU sample first (62 s): backboardd 75 % of a core (one thread ~73 %) at ~19 frames/s, about 39 ms of CPU per frame.
`vmd` (VisualVoicemail) spins a whole core at priority 4 and launchd used 31 %: not investigated.

3500 samples of that thread (`/var/root/tsample backboardd 3500 7000`): 49 % running code, 51 % in a kernel call.
Of the running samples: 76 % go through our Metal->Vulkan stack. Innermost: HakiosMetal (metal2vulkan runtime) 44 %,
QuartzCore 20 %, Turnip 13 %, malloc 12 %, memory copy/fill 5 %. By stack: drawIndexedPrimitives ->
`RenderCommandEncoder::draw_resident` 45 %, `end_pass` 12 %, commit 4 %. No single hot function (top self 4 %): the
cost is spread over per-draw bookkeeping. vayu measured the same on its phones (build-m2v-bridge.sh) and already builds
the bridge with fat LTO for cortex-a76, as we do. Newer vayu ad88c77 raises Metal threads to user-interactive QoS
(not tried). Which cores the thread runs on is unknown. Next idea: boot CPUS=6 (A55 only) and compare.

### 2026-12-09, end of session: core test prepared, NOT run; a raw disk read panicked the phone

**Never read `/dev/rufsroot0` (or `/dev/ufsroot0`) with dd or anything else from iOS.** An agent's read-only dd probe
for the partition size panicked the kernel (panicked task `dd`, kernel data abort, far 0x102264000; reported by the
owner from the phone, not captured in the PC log). Never probe the partition end; take the size from the partition
table (`fastboot getvar partition-size:userdata`, or the GPT). Read the on-disk log ring only from recovery
(`tools/sweet-log-pull.sh`).
Cause, not verified: `sweet_ufs_strategy` does reject out-of-range reads (EINVAL), so "read past the end" may not be
it. The fault address looks like a user address: the raw (physio) path probably `memcpy`s to the caller's pointer after
`buf_map`, which would make every raw read panic. To be fixed or confirmed before any raw access.

1. Boot core is core 0 (mkadt marks cpu0 `running`; SweetCPU panics unless boot phys_id is 0). So `cpus=6` is cpu0-5,
   the six A55s, per source. `nproc` = 6 on that boot. **Not confirmed from a kernel log**: the `SWEET CPU` lines are
   older than the 64 KiB the USB log replays (`msgbuf=` does not change that: it is a separate ring).
2. The six-core scroll test is **not run**. Image ready: `shim/out/shim-boot-surya-test5-cpu6-gputiming.img`
   (0199 kernel, only `cpus=8` -> `cpus=6` differs from `...cpu8-gputiming.img`).
3. New bug: raw disk read panics the kernel (above).
4. Owner's question "does our scheduler change already prefer fast cores?": not answered in the session. From source
   reading: our patches contain no scheduler change. The "slow cores only when fast ones are taken" entry in the
   comparison was yavuzhanozyer's separate HakiOS port (`hakios-xnu-kernel`), which also boots on core 7; neither
   applies to our build. All 8 cores are one SMP cluster (cluster-type 0) in our device tree, and we have no CPU clock
   control. Where XNU actually places backboardd on our build has not been measured.

### 2026-12-09: second backboardd profile (tsample, 8 cores, scrolling Settings)

Observation: 1000 samples at 7000 us of the busiest thread (#5, 81% of a core over 1 s; the first profile had 73%).
73% of samples running user code, 27% inside kernel calls. Running, by library: HakiosMetal 47.5%, QuartzCore 16.7%,
malloc 13%, turnip 10.4%. `RenderCommandEncoder::draw_resident` is on the stack in 48% of running samples (46% in the
first profile). Next frame in from draw_resident: settle_draw 15%, Recording::record 13.5%, bind::graphics::instantiate
9.7%, binding::bind 6.9%, command_uses 4.6%. No function above 5.5% of running time. 18-26% of malloc time comes from
`RawVec::finish_grow` (Vecs growing without reserved capacity). Raw data: scratchpad only; reproduce with
`tsample backboardd 1000 7000` and the report script.
Reading (guess): the render thread is CPU-bound in the Rust Metal-to-Vulkan layer (per-draw bookkeeping), not GPU-bound.
Which core that thread runs on is NOT known: nothing on the phone reports a thread's core (no `pth_curcpu` in this
XNU, `thread_info` has none, no sysctl/top/spindump). Options: add `thread->last_processor->cpu_id` to the kernel
sampler in `bsd/dev/sweet_sample.c` (needs a CI kernel build), or run the six-core image (`cpus=6`, cores 0-5 per
source) and compare.

### 2026-12-09: backboardd's render thread runs on the A55s (core probe, patch 0201)

Patch 0201 (branch `surya-coreprobe` 26e0d2d, on top of 0199; CI 48330760293) adds boot-arg `sweetcoreprobe=<process>`:
every 20 ms it notes the CPU each thread of the process is on, printing `SWEET CORE:` lines every 5 s. Image
`shim/out/shim-boot-surya-test5-cpu8-coreprobe.img` (8 cores, timing args + `sweetcoreprobe=backboardd`). No panic.
Observation, 60 s scrolling Settings: the render thread (tid 1215, the tsample "busy thread") was on a CPU in 43-90%
of each 5 s window; of its 1193 on-CPU samples, cores 0-5 (A55) 94.0%, cores 6-7 (A76) 6.0%
(per core 284 237 183 206 130 82 39 32). An even spread would give the A76 25%. Raw lines: logs/coreprobe-scroll.txt
(untracked). Next: steer it to cores 6/7 (cpumask boot-arg or big-first rotation masks as in vayu) and compare.

### 2026-12-09/10 handoff: fast cores don't help; Vec-reserve bundle building

- **cpumask test** (patch 0202 on `surya-coreprobe` e338d19, CI 48405328984: `cpumask=` alone now picks the cores; before,
  the SWEET opt-in forced cpus=1). Image `shim/out/shim-boot-surya-test5-cpumask-c1-coreprobe.img` (core 0 + the two
  A76s, probe on). Booted fine (nproc 3, no panic, boot ~2x slower). Observation: render thread on the A76s 64% of
  its on-CPU time (was 6% with 8 cores); GPU jobs per 5 s 68-172 vs ~80-200 on 8 cores. **Owner: same speed.**
  So core placement is not the limit; the per-draw CPU cost in metal2vulkan is.
- **Vec-reserve patch** (branch `surya-m2v-reserve` bda5382): `userland/m2v-surya/9001-surya-reserve-per-draw-vecs.patch`
  (capacity only, in bind_buffers, command_uses, graphics instantiate) and a metal-surya.yml step copying
  `userland/m2v-surya/*.patch` into the bridge patches. Ceiling: Vec growth is 3.9% of the render thread (first
  profile, 67/1704 running samples), so expect at most a few %, likely not felt. `cargo check` passes locally.
  Bundle CI **48414745248** (vayu_ref cabd902155f0..., default repo, bundle=true, macos-15-intel) was still running
  at the stop; result not checked. Next: check it, install like the cabd902+0200 bundle (backup first), respring,
  scroll test + tsample.
- Runtime source for reading/patching: `work/m2v-src` (steelbrain/metal2vulkan 720ef1c + vayu bridge patches, commit
  6f8ac06 = baseline; untracked). Saved kernel: `work/kernels/kernel-0202-e338d19.sweet`.
- Bigger wins need the per-draw path itself (draw_resident ~47% of running samples: settle_draw, Recording::record,
  instantiate, bind; per-field Vec<u8> allocations in instantiate; per-key Vec in EncoderUses::record).
- Phone at stop: RAM-booted from the cpumask image; `sweet-usbnet.sh` PID 11522 was still running on the PC.

## Status

- **2026-10-24 12:28 — 🎉 SSH INTO iOS ON SURYA: `ssh root@192.168.7.2` → `iPhone:~ root#`.**
  Root image = `ios16-root.img` + `tools/surya-add-ssh.py` (Elucubratus OpenSSH 8.4,
  bash, coreutils; `sshd` alias of `_sshd`; key-only root login; launchd job
  com.openssh.sshd) → `ios16-root-ssh.simg`, flashed with owner approval
  (`fastboot -S 512M flash userdata …`); kernel 10 (0091), `sweetusb=2`.

- **2026-10-24 09:31 — 🎉 USB live log + network work on surya** (upstream 0072-0081,
  `ARGS="... sweetusb=2"`): the PC sees CDC-ECM `enx02005e77ee01`,
  `tools/sweet-usbnet.sh logs/live-N.txt` (run from the repo, `sudo true` first) streams
  the kernel console live (touch events visible), `ping 192.168.7.2` ~1 ms, 0 % loss.
  No more recovery round-trips except after a panic/hang. Standard boot now:
  `CPUS=8 ARGS="sweetbattery=1 sweetbl=1 sweetusb=2" tools/surya-test4.sh KERNEL 5`.

- **2026-10-24 00:08 — 🎉 FIRST SOUND: a test beep from the bottom speaker** (shim step A5,
  no ADSP/LPASS: TAS2562 over I2C + I2S generated by the CPU on gpio53-55).

- **2026-10-23 ~18:50 — real battery level works** with `ARGS="sweetbattery=1"`
  (upstream's read-only PM6150 polling, SID0 0x10-0x13/0x48): status bar showed 49%;
  log `SWEET BATTERY: PM6150 / estimated SOC, 48% 3844mV external=1 charging=1`.
  Voltage-based estimate (no fuel-gauge calibration); upstream's 5020 mAh nominal is
  sweet's, surya is 5160 mAh (cosmetic). Test 6 log also shows PosterBoard still
  crashes on every boot (see Wallpaper section). Owner OK with replacing the dead
  Ubuntu Touch recovery by LineageOS recovery: flashed to `recovery` 2026-10-23 ~19:00, Power+VolUp now boots it (log pulls no longer need `fastboot boot`).

- **2026-10-23 ~18:22 — cpus=8 + sweetfb_hz=60 boots fine** (`CPUS=8 FBHZ=60
  tools/surya-test4.sh KERNEL 5`, A76s at MPIDR 0x600/0x700 via upstream patch 0078);
  owner: scrolling "a bit better". Still CPU-rendered. Open UI issues reported by the
  owner: brightness slider has no effect (no `/backlight` service; PM6150L WLED driver
  needed), no auto-brightness (no ALS), Today View / App Library show a plain white
  background (no wallpaper: PosterBoard crashes with sig 5 at start — under
  investigation), page swipes not fluid. Dark/light mode switch works.

- **2026-10-23 ~18:08 — 🎉🎉 MILESTONE: iOS HOME SCREEN ON SURYA, UNLOCKED BY TOUCH.**
  CI `xnu #2` (commit `fb711be`, patch 0082) kernel, `tools/surya-test4.sh KERNEL 5`
  (cpus=6, `sweettouch=2`, firmware as `TouchFW` blob), `fastboot boot`. The owner swiped
  up on the lock screen and reached the home screen (photo
  `evidence/2026-10-23-HOMESCREEN-touch-unlock.jpg`: 4:02, charging icon, two "Waiting…"
  widgets, Photos / App Store / Settings, search pill, dock Phone / Safari / Messages
  with a badge). Swiping down from the top opens the notification view (iOS 16 shows it
  as the lock screen) — normal iOS behaviour. Novatek touch works end-to-end in XNU.

- **2026-10-23 17:36 — 🎉 TOUCH WORKS on surya (shim step 3c).** After the dummy-byte
  fix: `NVT BOOT ok=1`, `FWINFO valid=1 max_xy=0438 0960`, then the 60 s loop drew
  the owner's strokes across the **whole panel with 5 fingers at once** (finger 1 white,
  2 green, 3+ yellow), coordinates matching the drawing position (1080×2400, no
  rotation/flip needed). Sample `TOUCH XY x=0x22? y=0x74A`, `x=0x251 y=0x70D`.
  Photo: `evidence/2026-10-23-touch-3c-WORKING-multitouch.jpg`. Only remaining touch
  work: port into XNU (step 3d).

- **2026-10-23 ~17:07 — cpus=6 works.** `CPUS=6 tools/surya-test4.sh KERNEL 5` →
  `shim-boot-surya-test5-cpu6.img`, `fastboot boot`: owner reports it reached the lock
  screen much faster ("like a real iPhone") than the ~15 min cpus=1 boot. Default for
  further surya boots: cpus=6. (Exact time not measured.)
- **Touch firmware located:** `sm7150-mainline/firmware-xiaomi-surya` (commit `971dfbf9`)
  `usr/lib/firmware/qcom/sm7150/xiaomi/surya/novatek_ts_huaxing_fw.bin`, 139264 bytes,
  SHA256 `4e519856…6aab` (Tianma variant alongside). Kept out of git (vendor blob).

- **2026-10-23 16:57 — persistent log pulled (Test 5 boot).** `fastboot boot` of the
  official LineageOS Recovery for surya (`recovery.img`, nothing flashed), Advanced →
  Enable ADB gives `uid=0(root)`; `tools/sweet-log-pull.sh logs/test5.txt` read
  `/dev/block/sda16` (userdata, 112556126208 bytes): `# version 1, ring 4194304,
  total 315852 bytes, flush #154`, 4738 lines (log kept out of git: `logs/`). Findings:
  - `SWEET UFS: "userdata" on LUN 0: first block 0x284a18, 107341 MiB, read-write`.
  - `SWEET KEYS: arb=0x50000000 apids=512 pon-apid=200 gpio4-apid=241 ...` — SPMI arbiter
    and both APIDs found exactly as on sweet. Events: key=0 power (HID 0x30), key=1
    vol-up (PM6150L GPIO2, HID 0xe9), key=2 vol-down (PON resin, HID 0xea) — all three
    deliver HID events to backboardd.
  - `SWEET TOUCH: disabled (sweettouch=0)`; `SweetHIDTouch open by IOHIDEventServiceUserClient`.
  - `SWEET FB: backboardd sel 12` (RequestPowerChange) on the power press; 6000 swaps logged.
  - Only 2 crashes: `driverkitd` sig 9 (no DriverKit; harmless) and `PosterBoard` sig 5
    (lock-screen wallpaper renderer; likely why the wallpaper is a plain gradient).
  - Log ends with Power+Vol-down held → `exec sosd` (iOS Emergency SOS / power-off UI)
    just before the forced reset into fastboot — expected.

- **2026-10-23 ~16:35 — 🎉 MILESTONE: iOS 16.7.16 LOCK SCREEN ON THE POCO X3 NFC (surya).**
  Same Test 5 boot (cpus=1), roughly 15 min from `fastboot boot`. Photos:
  `evidence/2026-10-23-test5-LOCKSCREEN-1.jpg`, `-2.jpg` (clock advances 4:16 → 4:17, so
  SpringBoard/backboardd keep rendering), `-boot-10-console.jpg` (Skywalk/identityservices
  console lines just before). Observed: "Wednesday, December 31" (no RTC → epoch date),
  charging battery icon (static IOPMPowerSource), **iPhone X gesture layout** (home
  indicator bar, camera button, no Home button → /product identity from d22ap.adt works),
  CPU rendering on the Huaxing panel. Touch not expected (sweettouch=0).
- **Power button works on surya (patch 0060 key driver, unchanged).** Press 1: lock UI
  removed, wallpaper only (`evidence/2026-10-23-test5-power-press-off.jpg`) — iOS display
  off; the 0079 fade-to-black does not switch the LCD backlight (PM6150L WLED), so
  "off" stays lit — cosmetic TODO. Press 2: lock screen back at 4:21 with charging icon
  and a new blue status icon (`-power-press-wake.jpg`).
- **Volume up/down work** (owner: iOS volume HUD appears on each press) → PM6150L GPIO2
  vol-up and PON resin vol-down match sweet. Home indicator bar does the normal
  "swipe up" hint animation. Blue status icon under the battery still unidentified
  (check the log). Photo: `evidence/2026-10-23-test5-lockscreen-4-23.jpg`.

- **2026-10-23 16:20** — **Test 5: iOS userland boots on surya — Apple logo.**
  `fastboot -S 512M flash userdata ios16-root.simg` (24/24 OKAY, 377 s; owner approved
  the erase — Ubuntu Touch gone). ABL hung on the next `fastboot boot` ("Sending"),
  fixed by unplug + Power+VolDown ~15 s (same Xiaomi ABL quirk as sweet). Then
  `fastboot boot shim/out/shim-boot-surya-test5.img` (SHA256 `450da8e9…38a5`).
  Photos `evidence/2026-10-23-test5-boot-01..09.jpg`. Observed:
  - Kernel as in Test 4, then HFS root from userdata, launchd and system daemons
    (`exec` xpcproxy, budd, clipserviced, contactsd, bluetoothd, fairplayd.H2, geod,
    powerd, lsd, nsurlsessiond, …), SWEET AKS selector traffic, Sandbox stand-in.
  - backboardd: `open AppleCLCD`, `SWEET FB: backboardd sel 57/15/22/29/33/79 -> 0x0`,
    `IODeviceTree:/product -> IOPlatformDevice` (iPhone X identity present),
    `MobileGestaltHelper sel 0/28 -> 0x0`, `open SweetHIDTouch` / `SweetHIDButtons`.
  - IOAcceleratorES matching -> 0 found (no GPU, expected: software rendering).
  - `CRASH driverkitd reason ns 1 code 0x7` (not fatal; boot continued).
  - Screen: **Apple logo** rendered by iOS on the Huaxing panel.

- **2026-10-23 15:48** — **Test 4b PASSED: kernel UFS driver reads userdata on surya.**
  `tools/surya-test4.sh KERNEL 4b` (adds `rd=ufsroot0`, still no `ufsrw`), image SHA256
  `8e68658a…938d`, `fastboot boot`. Photos: `evidence/2026-10-23-test4b-*.jpg`. Observed:
  - `BSD root: ufsroot0, major 1, minor 0` → kernel UFS driver attached and exposed userdata.
  - `hfs_ValidateHFSPlusVolumeHeader: unknown Volume Signature : e0`,
    `hfs_mountfs returned error=22`, `cannot mount root, errno = 19`, `mount(N) failed`,
    retried in a loop (N up to 13+) → HFS read the ext4 bytes at the volume-header offset
    and rejected them. Expected: userdata is still Ubuntu Touch ext4.
  - Bonus: `SWEET USB: DWC3 GEVNTADR ... GHWPARAMS0 0x4020400a`, `SWEET USB: QUSB2
    PLL_STATUS 0x17171717 ...` → USB controller registers respond (relevant to the
    optional USB live log, patches 0072–0077).
  - No writes possible (driver EROFS without `ufsrw`); phone returned to Ubuntu Touch.

- **2026-10-23 15:43** — **Test 4 PASSED: XNU boots on surya.** Image
  `shim/out/shim-boot-surya-test4.img` (SHA256 `a9f09650…f682`) built on the owner's
  PC with `tools/surya-test4.sh` from CI kernel `xnu #1` (unchanged upstream patches),
  `fastboot boot`, nothing flashed, UFS writes disabled. Photo:
  `evidence/2026-10-23-test4-xnu-kernel-boot.jpg`. Observed:
  - `SWEET CPU: requested=1 selected=1 (limit=8)`, `cpu=0 mpidr=0x0 came alive; SGI1 OK`,
    `1/1 CPUs initialized, SGI1 verified` → GICv3, timer, scheduler OK.
  - `SWEET FB: AppleCLCD 1080x2400 stride 4320 at 0x9c000000 ... presented as 1125x2436`.
  - `SWEET WDT`, `SWEET SURF: IOCoreSurfaceRoot registered`, `SWEET HID: buttons registered`,
    `SWEET HID: touch registered` (service only; `sweettouch=0`), `SWEET BATTERY: static fallback`.
  - BSD init: MAC framework, SWEET AMFI + permissive Sandbox, `SWEET HFS: hfs-627.100.6
    registered`, mbinit, Skywalk self-tests PASSED, lo0/gif0/stf0 attached.
  - Final: `Waiting on <dict>...IOProviderClass IOMedia ... Content Apple_HFS</dict>` —
    the expected stop: no root device given (no `rd=ufsroot0`), no HFS root exists yet.

- **2026-10-23 15:12** — **Test 3 PASSED.** `fastboot boot shim/out/shim-boot-surya.img`
  (SHA256 `7c9048e2…28c9`, nothing flashed). Photo:
  `evidence/2026-10-23-test3-shim-ufs-probe.jpg`. Observed on screen:
  - Red console with readable white/yellow text, correctly aligned → framebuffer
    `0x9c000000`, 1080×2400, stride 4320, a8r8g8b8 is **correct on surya** (same as sweet).
  - `INITRD lo=856FE000 hi=856FE045`, `LOADER no SWEETXNU payload` (expected: empty ramdisk).
  - Own UFS driver works read-only: `ver=00000210` (UFS 2.1), `cap=1587031F`,
    TUR/CAP/READ rc=0, LUN0 `lastlba=01CB97FF blk=00001000` (~123 GB, 128 GB model).
  - GPT read: minidump, cust (ext4), recovery, cache (ext4), exaid, super (8 GiB),
    **userdata lba=0x00284A18, 0x1A34D MiB (~105 GiB), ext4**.
  - Ends with `UFS probe done, reset in ~3 min` (shim then resets via PSCI).

- **2026-10-23** — Test 1 done: live DT + iomem read from the phone under
  Ubuntu Touch (read-only). Board layer matches sweet except touch (see table).

- **2026-10-22** — Feasibility check done (read-only, nothing built, nothing
  run on the phone). Verdict: realistic. The SoC core is shared with sweet; the
  board layer must change, and the touch driver is the main new work.

## Rules for this port

- The upstream `AGENTS.md` approval to erase `userdata` was given by the sweet
  owner for sweet. **It does not apply here.** Every destructive step on surya
  (flashing `userdata`, anything beyond `fastboot boot`) needs explicit
  approval from the surya owner first, with the risk explained.
- Never boot or flash a sweet image on surya.
- Back up `persist`, `modemst1`, `modemst2`, `fsg`, `fsc`, `boot`, `dtbo`,
  `vbmeta` before any install step. Keep dumps out of git (`backup/`, `dtb/`
  are already ignored).
- Go one step at a time; record observed results here and keep them separate
  from guesses.

## Live hardware map (2026-10-23, from this phone)

Source: `/sys/firmware/fdt` and `/proc/iomem` read under Ubuntu Touch (Halium
kernel, ABL-provided DT). The dump itself stays out of git (it contains the
serial number); only values are recorded here.

| Item | Surya value (observed) | Same as sweet? |
| --- | --- | --- |
| Board | `qcom,msm-id = <0x16d 0>`, `qcom,board-id = <0x22 0>`, `hwname=surya` | — |
| RAM (`/memory`) | `0x80000000` + 2 GiB, `0x1_00000000` + `0xfcc00000` | Yes |
| Upper bank | iomem: System RAM `a1600000-1fcbfffff`, no carve-outs above 4 GiB | Yes (`--highmem` range fits) |
| Low carve-outs | `0x85700000` … `0x9f800000+0x1e00000` (all below `0xb0000000`) | Same layout pattern |
| Splash framebuffer | `cont_splash_region@9c000000`, size `0x1800000` | Same address (sweet `FB_SIZE` 0x1700000 fits) |
| Active panel | `msm_drm.dsi_display0=dsi_nt36672c_huaxing_fhd_video_display` | Different panel |
| Panel mode | `dsi_video_mode`, DSC v1.1, 1080×2400 (`0x438`×`0x960`), 120 Hz, panel bpp 24 | Video + DSC like sweet; size same |
| GIC | GICD `0x17a00000`/0x10000, GICR `0x17a60000`/0x100000, stride 0x20000 | Yes |
| Timer | `arm,armv8-timer`, PPIs 1/2/3/0, 19.2 MHz (`0x124f800`) → vtimer INTID 19 | Yes |
| CPUs | 8 cores, MPIDR `0x000`…`0x700` | Yes |
| PS_HOLD | `restart@c264000` | Yes (`shim/shim.c` PSHOLD) |
| Restart reason | `qcom,msm-imem@146aa000` + `restart_reason@65c` → `0x146aa65c` | Yes |
| UFS | `ufshc@1d84000`, `androidboot.bootdevice=1d84000.ufshc` | Yes |
| Power key | PM6150 PON (`kpdpwr`/`resin`) | Yes |
| Volume up | `gpio-keys` → PM6150L (SID 4) GPIO 2, code 115 | Yes (sweet patch 0060 reads the same block) |
| Touch | `spi@0x880000` (`qcom,spi-geni`, QUP0 SE0, IRQ SPI 0x259) → `novatek,NVT-ts-spi` @CS0, 8 MHz, reset GPIO 8, irq GPIO 9; supplies vddio + LAB/IBB (in-cell, shared with panel) | **No** (sweet: Goodix I²C) |
| Debug UART | `earlycon=msm_geni_serial,0x4a90000` in cmdline | Unknown if reachable (test pads) |

Takeaway: apart from touch, every address the shim, `mkadt.py` and patch 0060
hard-code matches surya. Still unknown: splash pixel format/stride (sweet:
a8r8g8b8, stride 4320) and the stock `boot.img` header — both checked next.

## Verified: sweet vs surya (mainline DT)

Sources: ios-sweet tree at fork time, and
[sm7150-mainline/linux](https://github.com/sm7150-mainline/linux) commit
`fd78d179` (`arch/arm64/boot/dts/qcom/`).

| Subsystem | sweet (what ios-sweet uses) | surya | Port impact |
| --- | --- | --- | --- |
| GIC, timer, PSCI | GICD `0x17a00000`, GICR `0x17a60000`, vtimer INTID 19, PSCI via SMC (`shim/shim.c`, `tools/mkadt.py`) | Same SoC (`sm7150.dtsi`) | Expected reusable; confirm from live DT |
| UFS host | `ufshc@1d84000` (`tools/mkadt.py`) | Same node in `sm7150.dtsi` | Expected reusable |
| Panel | Samsung `ams667yr01` AMOLED, DSC video mode, 1080×2400 (`sm7150-xiaomi-sweet.dts`, `NOTES.md`) | Huaxing LCD with Novatek in-cell touch, 1080×2400 | Framebuffer address and panel mode must be checked on the phone |
| Framebuffer | ABL splash at `0x9c000000`, a8r8g8b8, stride 4320 (`shim/console.h`) | Unknown | Read `cont_splash`/`splash` region from live DT |
| Touch | Goodix GT9896, **I²C** `i2c7`, SE at `0xa84000`, addr `0x5d`, avdd L11C (`0060`, `0062`, `0063` patches; sweet dts) | Novatek `nt36xxx-spi` on **SPI** `spi0` (`0x880000`), vio L18A (`sm7150-xiaomi-surya.dtsi`) | **New driver**: GENI SPI + Novatek protocol + power |
| Touch GPIOs | reset GPIO 8, irq GPIO 9 | reset GPIO 8, irq GPIO 9 | Same pins |
| Buttons | PMIC PON + volume via SPMI (`0060` patch) | PM6150/PM6150L; `KYPD_VOLP_N` on pm6150l gpio2 | Probably small; verify volume wiring |
| RAM | upper bank `0x100000000` + `0xfcc00000` (`tools/mkadt.py --highmem`) | Unknown for this unit | Read memory + reserved-memory from live DT |

## Build (surya)

- `shim/build-surya.sh` builds the shim with clang/lld (`--target=aarch64-linux-gnu`,
  plus `-fno-jump-tables`, `-fno-builtin-strcmp` and `shim/compat.c` so the
  no-absolute-relocation rule still holds) and packs it with
  `tools/mkbootimg_v2.py` (pure-Python boot.img v2). Output:
  `shim/out/shim-boot-surya.img`. Tested: boot.img round-trips through
  `tools/unpack_bootv2.py` with the kernel byte-identical.
- Stock surya boot header (owner's `boot` partition, 2026-10-23): v2, page 4096,
  kernel 0x8000, ramdisk 0x1000000, tags 0x100, dtb 0x1f00000, dtb size 0x612f7
  at file offset 0x145f000 — identical offsets to sweet's `shim/build.sh`.
- Needs `dtb/surya/surya-boot.dtb` (the DTB section of that boot.img; gitignored).
- Test 2 done 2026-10-23: owner holds read-only backups of persist, modemst1/2,
  fsg, fsc, boot, dtbo, vbmeta, vbmeta_system with SHA256SUMS on his PC.

## Test 4 prep (2026-10-23)

- CI run `xnu #1` on branch `surya` (commit `3a227cc`): **success**, 12m36s,
  artifacts `xnu-kernel` + `xnu-buildtree`. Kernel unchanged from upstream
  (board addresses identical, see table).
- `tools/surya-test4.sh KERNEL` runs on the owner's PC: `mkadt.py --highmem`
  (no /product needed for a kernel-only boot), `mkpayload.py` with
  `cpus=1 sweettouch=0 sweetkeys=0 sweetlog=0` and **no `ufsrw`** (kernel UFS
  driver stays read-only), then `shim/build-surya.sh`.
- Pass criterion: kernel log scrolls on screen; expected stop at waiting for root.

## Test 5 prep (2026-10-23, owner's PC)

- IPSW `iPhone10,3,iPhone10,6_16.7.16_20H392_Restore.ipsw` (SHA1 `5606c298…0193`,
  6,171,035,648 bytes) from updates.cdn-apple.com; OS `087-86698-044.dmg`,
  SystemOS `087-86593-047.dmg`, AppOS `087-86715-047.dmg`.
- apfs-fuse built from source (not in Mint repos).
- `mkiosroot.sh` → `~/ios-ipsw/ios16-root.img` (16G, fsck OK) →
  `sweet-root-tweaks.py` (7 _PanicOnCrash renamed, 2 CommCenter jobs removed;
  warning: no mobileactivationd system container, data ark skipped) →
  `ios16-root.simg` (12G) SHA256 `e2555a15…dbf8`.
- `tools/surya-test4.sh KERNEL 5` = README boot-args with `cpus=1 sweettouch=0`
  (buttons on, log ring on). Writes userdata — boot only after the flash.

## Touch plan (research 2026-10-23)

Hardware (live DT): `spi@0x880000` `qcom,spi-geni` = QUP wrapper 0 SE0 (wrapper
`qupv3_0_geni_se@0x8c0000`), clocks `se-clk`/`m-ahb`/`s-ahb` (GCC phandle 0x27, ids
0x44/0x67/0x68), IRQ SPI 0x259, GPI DMA available but not required; pins
`qupv3_se0_spi_active`: gpio49–52, function `qup00`; device `novatek,NVT-ts-spi` CS0,
8 MHz, reset GPIO 8, irq GPIO 9 (falling), `novatek,swrst-n8-addr = 0x3f0fe`,
`novatek,spi-rd-fast-addr = 0x3f310`; supplies vddio + LAB/IBB (panel rails, already on).

Reference driver: `sm7150-mainline/linux` (HEAD `fd78d179`)
`drivers/input/touchscreen/nt36xxx_{core,spi}.c`, `nt36xxx.h`:
- SPI framing (`nt36xxx_spi.c`): page select `ff XX YY` (addr bits 23..16, 15..7) as one
  write, then read = `addr&0x7f` byte followed by data; write = `(addr&0x7f)|0x80` + data.
  SPI mode 0, 8-bit, ≤ 8 MHz.
- Chip ID (`trim_id_table`): NT36675-class map for ids `xx xx xx 75 66 03` and
  `0C xx xx 72 66 03`; memory map `nt36675_memory_maps` (event buffer `0x22D00`,
  boot-ready `0x3F10D`, `SWRST_N8 0x3F0FE`, `SPI_RD_FAST 0x3F310`, eng reset `0x7FFF80`).
- **Firmware is host-loaded at every power-on**: `request_firmware(firmware-name)` →
  `_nt36xxx_boot_download_firmware` (ILM/DLM partitions parsed by `nvt_bin_header_parser`,
  HW CRC check). Blob: `novatek_ts_huaxing_fw.bin` (see above).
- Reports: `nt36xxx_report` reads `POINT_DATA_LEN` (65) bytes from the event buffer,
  10 fingers.

XNU side (sweet patch 0060 `bsd/dev/sweet_touch.c`): one polling kernel thread, GENI
register access through `ml_io_map`, GCC clock vote + TLMM GPIO setup, delivers
`sweet_hid_touch(finger, down, x, y)` to the existing SweetHIDTouch digitizer service
(0062/0063 add RPMh rail + Goodix packing). A surya driver can reuse the thread, GENI
helpers and `sweet_hid_touch`, replacing the bus (I²C → SPI on SE0) and protocol
(Goodix → Novatek incl. firmware download).

Steps:
- 3a read-only shim probe: GCC SE0/wrapper clock status, SE0 `GENI_FW_REVISION`
  (protocol: 1 = SPI expected), TLMM gpio8/9/49–52 config — no writes.
  Implemented: `shim/surya_touch.c` (`-DSURYA_TOUCH_PROBE`, only in build-surya.sh),
  runs on the no-payload path before the UFS probe. GCC: vote `0x5200c` bits 6–10,
  CBCRs `0x17004/08/0c/14/30` (from `drivers/clk/qcom/gcc-sm7150.c`); skips SE reads if
  the QUP0 AHB clocks report CLK_OFF.
  **Result 2026-10-23 17:24** (`evidence/2026-10-23-touch-3a-spi-probe.jpg`):
  GCC vote `0x5200c=0x41000000` (APPS votes none of QUP0 bits 6–10); CBCRs m_ahb=0,
  s_ahb=0, core=0x4220, core2x=0x4220 (all running, voted by someone else), **SE0 CBCR
  0x80004220 = CLK_OFF** (SE clock gated); QUP0 hw_ver 0x20000000 (v2.0 → SPI
  oversampling 1); **SE0 FW revision 0x101 → protocol 1 = SPI, firmware loaded**;
  status 0, if_dis 0, m_clk_cfg 0x11, clk_sel 0, cpha/cpol 0, word_len 0 (unconfigured),
  demux 3, DMA off, FIFOs empty, HW_PARAM 0x20102964 / 0x20104800. Userdata fs "other"
  (HFS iOS root intact). ⇒ Need: vote SE0 clock + set RCG, configure SPI regs; no
  firmware load for the SE.
- 3b SPI chip-ID read from the shim (first IC transaction; reads only).
  Implemented (`SURYA_TOUCH_STEP=2 shim/build-surya.sh`): GCC vote |= bits 6–10, SE0 RCG
  `0x17034` → XO/1 19.2 MHz (or stop if DFS level 0 isn't XO), TLMM gpio49–52 (west tile
  `0x3500000`) func 2 = qup00, 6 mA; SE0 FIFO mode, mode 0, CS0, 8-bit, clk div 4
  (4.8 MHz), packing 0x7f8fe/0xffefe (geni_se_config_packing 8/4/MSB); full-duplex
  M_CMD 3. Reads: chip ID at `0x1F64E` (6 bytes after cmd+dummy), fw state at
  `0x22D00|0x60`. No IC writes besides page-select frames.
  **Result 2026-10-23 17:28** (`evidence/2026-10-23-touch-3b-chip-id.jpg`): SE0 RCG
  cfg 0x00100000, **DFSR 0x21 (DFS on), level 0 = XO/1** → used as is; SE0 CBCR
  0x4220 (on), vote 0x410007c0; gpio49/52 0x1 → 0x88; gpio8 (reset) cfg 0x1 input
  pull-down io 0 (= reset deasserted per mainline GPIOD_OUT_LOW); gpio9 io 0;
  SE0 m_clk_cfg 0x41, word 4. **NVT ID rc 0, bytes `0C 00 00 72 66 03`** = mainline
  trim entry `{0x0C,FF,FF,0x72,0x66,0x03}` → NT36675 memory map, hw_crc 2. **SPI to the
  touch IC works.** NVT STATE bytes `1A 4C 28 32…`, fw_state 0x4C (not 0xA0–0xAF) →
  no firmware running, as expected.
- 3c firmware download from the shim (blob in the ramdisk) → event-buffer polling,
  print touches on screen. Implemented (`SURYA_TOUCH_STEP=3`, firmware as ramdisk):
  streaming FIFO SPI (TX-only / full duplex, 16-word FIFO), eng reset 0x5a@0x7FFF80,
  bootloader reset 0x69@0x3F0FE + 0@0x3F310, header parse (blob: ILM bin 0x100 → SRAM 0
  size 0x12ec7, DLM bin 0x18100 → 0x27140 size 0x41ef, 13 info sections, no overlay,
  FW_VER 0xc3/0x3c), partition writes in 4 KiB chunks, ILM/DLM descriptors, CRC enable,
  0xae host cmd, boot ready, wait fw_state A0–AF, then 60 s of event-buffer polling
  drawing dots at touch positions.
  **Try 1, 2026-10-23 17:33** (`evidence/2026-10-23-touch-3c-fw-try1.jpg`): ramdisk
  0x22000 bytes; ID2 after eng/bootloader reset still `0C 00 00 72`; 15 parts, ILM
  0x12ec7, DLM 0x41ef. `NVT BOOT ok=0` (checked the wrong byte) but **`NVT FWINFO`
  `C3 3C 12 24 04 38 09 60` = fw_ver 0xC3 / ~0x3C, 18×36 sensor, max 1080×2400 —
  the downloaded firmware IS running.** Bug: Linux regmap buffers keep the SPI dummy
  byte at [0], so Linux `buf[1]` = our `[0]`; fixed in the reset-state check and the
  point parser (`pt + 6*i`, 65 bytes). Touch loop now runs if FWINFO is valid.
- 3d port into XNU as `sweet_touch` Novatek path; firmware shipped in the root image
  or the payload. **Implemented 2026-10-23:** `xnu/patches/0082-surya-novatek-spi-touch.patch`
  (adds the Novatek SPI path to `bsd/dev/sweet_touch.c`; boot-arg `sweettouch=2`
  selects it, sweet's Goodix/Focaltech path untouched; thread starts after
  `sweettouchdelay` s, default 30; maps GCC/TLMM-west/SE0, clocks + pins + SPI setup
  as in the shim, checks chip id `0C xx xx 72 66 03`, eng reset + bootloader reset +
  firmware download (3 attempts), then polls the event buffer every 10 ms and feeds
  `touch_report()` → `sweet_hid_touch()`; ESD pattern → firmware reload). Firmware
  delivery: `tools/mkpayload.py --blob TouchFW=FILE` appends a segment and adds
  `/chosen/memory-map TouchFW = <phys, size>`; the kernel reads it via
  `ml_static_ptovirt`. `tools/surya-test4.sh KERNEL 5` adds the blob and `sweettouch=2`
  automatically when `research/fw/novatek_ts_huaxing_fw.bin` exists (SURYA_TOUCH=0 to
  disable). Syntax-checked locally with clang against stub headers; needs a CI build.

## Wallpaper / PosterBoard (research 2026-10-23)

`tools/sweet-crash.py` on the owner's PC (cache extracted from `ios16-root.img`,
`grep -a` needed because the log has binary bytes):
`CRASH PosterBoard sig 5` at **`-[PBFPosterExtensionDataStore
_stateLock_setupSwitcherConfigurationForFirstTime] + 2040`** (a trap/assert), called
from `_stateLock_updateExtensions:refreshDescriptors:…` ← `executeUpdate:…` ←
`prewarmWithCompletion:` ← `PBFPosterExtensionDataStoreXPCServiceGlue
server:prewarmWithCompletion:` ← `PRSServer prewarmWithCompletion:` (XPC from
SpringBoard). So the very first poster ("switcher") configuration can't be built —
most likely no poster extension/descriptor was found. Next: disassemble around +2040
for the assert text.
**Disassembly (owner's `ipsw dyld disass --vaddr 0x1c1777a70`):** the method starts with
`ldr x8, [self, #0x98]; cbnz x8, → assert` — the brk at +2040 is the "failure in
%{public}@ of <%{public}@:%p> (%{public}@:%i)" path, line 0xd67 (3431), i.e. an
assertion that the switcher configuration ivar (+0x98) is still nil. A second path
(+0x7b4, line 3432) asserts on byte ivar +0xe9. So PosterBoard is asked to set up the
first switcher configuration **twice in one process** (the first run stores it at
+0x98). Hypothesis: SpringBoard's `prewarm` XPC is re-sent (slow, CPU-rendered boot)
or the first-run state is not persisted, so the "first time" branch is taken again.
Assertion text is CFString `0x1e11644a0` (not yet read; a `grep -a` for
"witcherConfiguration" over the cache only finds selector/ivar names: `_switcherConfiguration`,
`_stateLock_initializeEmptySwitcherConfiguration`, `_stateLock_buildSwitcherConfigurationWithContext:outMutated:`,
`switcherConfigurationPath`, XPC entitlements `com.apple.posterboardservices.data-store.{access,mutate}SwitcherConfiguration`).
Next: disassemble the caller in `_stateLock_updateExtensions:…` before +5308 to see
what makes it call the first-time setup again.
**Caller (0x1c177e2c4..0x1c177e308):** `if (!self->_e9) { [self
_stateLock_setupSwitcherConfigurationForFirstTime]; self->_e9 = 1; } else if (added ||
deleted) [self _stateLock_transitionToNewSwitcherConfigurationAfterAddedExtensions:…]`.
So the first-time setup runs only while flag +0xe9 is clear, and it asserts because
`_switcherConfiguration` (+0x98) is **already non-nil on that first call** — something
else set it earlier in the same process without setting +0xe9 (candidate:
`_stateLock_initializeEmptySwitcherConfiguration` or a load of a persisted configuration).
Not the keybag: the AKS stub reports lock state 0x4 = unlocked since boot (patch 0038).
Cheap next check: pull the log of a later boot to see whether PosterBoard still crashes
once its data store has been written by the first run.
**Test 6 log (2026-10-23):** PosterBoard still crashes at the same place on a later boot
(`sub 0x1d7440268 - slide 0x15cc8000 = 0x1c1778268`, the brk after the line-3431 log) and
launchd respawns it. The test5 log (first iOS boot) shows the same crash on its first exec.
Disassembly confirms the entry check: `ldr x8,[self,#0x98]; cbnz x8 → assert` (before any
work), `ldrb [self,#0xe9]; cbnz → line 3432 assert`. The function itself sets +0x98 from
`_stateLock_buildSwitcherConfigurationWithContext:outMutated:`. So +0x98 is set before the
first call in every process: most likely loaded at init from a switcher configuration
already on disk (shipped in the root image's /var, or written by the first run).
Next (read-only, on the PC): loop-mount `ios16-root.img` (HFS+) read-only and look for
PosterBoard / PosterBoardServices data under /private/var/mobile/Library.
**Result:** the image has no PosterBoard data (only Weather's `WeatherPoster.appex` in
/private/var/staged_system_apps), so nothing persisted. **Root cause found (static):**
`-[PBFPosterExtensionDataStore _stateLock_switcherConfiguration]` (0x1c1778c10) is a lazy
getter: `if (!self->_switcherConfiguration) self->_switcherConfiguration =
[self _stateLock_buildSwitcherConfigurationWithContext:nil outMutated:nil];` and does NOT
set +0xe9. Callers include the public `-switcherConfiguration` (XPC from SpringBoard),
`_stateLock_activeConfiguration`, fetchPosterSnapshots, ingestPosterConfiguration,
applyUpdates, canPersistNewPosterConfiguration, … So any of those running before the
first `_stateLock_updateExtensions` pass builds the configuration, and the first-time setup
then asserts. On our CPU-only boot the order evidently differs from a real iPhone.
Fix candidate (needs approval, writes 4 bytes in userdata): NOP the entry check
`cbnz x8, assert` at cache vaddr **0x1c1777ab4** (`28 36 00 b5` → `1f 20 03 d5`), so the
first-time setup just rebuilds the configuration (it overwrites +0x98 and sets +0xe9).
Reversible by writing the 4 original bytes back. Unknown: whether XNU checks shared-cache
page hashes here (AMFI is permissive on this port).
**Applied 2026-10-23 ~19:07 (owner approved):** cache vaddr 0x1c1777ab4 = file
`dyld_shared_cache_arm64.19` offset 0x50cfab4 (`ipsw dyld a2o`) = **userdata byte offset
10261637812** (0x263a42ab4; unique 64-byte match in `ios16-root.img`, same bytes read back
from the phone first). Backup of the 4 KiB block (block 2505282) in the owner's
`~/ios-surya/backup/userdata-blk2505282-orig.bin`. Written from LineageOS recovery:
`printf '\037\040\003\325' | dd of=/dev/block/by-name/userdata bs=1 seek=10261637812 count=4 conv=notrunc`;
read-back shows `1f20 03d5`. Undo: same with `'\050\066\000\265'`. The PC's
`ios16-root.img` is still the unpatched original (reflashing it undoes the patch).
**Test 7 (patched):** kernel logs `CODE SIGNING: cs_invalid_page(...) p=…[PosterBoard] …
allowing (remove VALID) page` — modified shared-cache pages are accepted on this port.
PosterBoard now passes first-time setup and crashes later: `-[PBFWallpaperPublisher
activateWithSelectedLockPath:selectedHomePath:activeLockPath:activeHomePath:recentlyChanged:]
+836` ← `PBFPosterExtensionDataStoreXPCServiceGlue …didInitializeWithSwitcherConfiguration…`.
The brk is `NSParameterAssert(selectedLockPath)`: the switcher configuration has **no
poster at all** (no selected lock-screen poster). Likely real root cause: no poster
extension (Collections/Photos/Emoji/Gradient/…) delivered descriptors, so the first-time
setup builds an empty configuration (and the early lazy build was probably harmless).
Next: which extension/daemon processes run (ExtensionKit / pkd / poster extensions).
Checked (test 7 log + image): poster extensions are on the image (CollectionsPoster in
WallpaperKit, Emoji/Gradient/Pride/Unity/PhotosPosterProvider/Extragalactic/AegirPoster,
PaperBoard's LegacyPoster) but **none of them is ever exec'd**; `pkd` and `lsd` do run.
Upstream sweet has no wallpaper either. So PosterBoard's extension discovery returns no
provider (or it never asks before building the configuration). Without PosterBoard's
os_log output this is guesswork; parked for now (patch stays, harmless). Ideas for later:
route PosterBoard's os_log to the console (OS_ACTIVITY_DT_MODE / a libtrace hook), or
check the LaunchServices/ExtensionKit registration of `com.apple.posterkit.provider`.
**Follow-up 2026-10-24 (tests 9-13):** since test 9 PosterBoard no longer crashes (state
saved by the patched test 7/8 runs); sampler (`sweetsample=PosterBoard`) shows it idle in
its run loop. **No extension process of any kind is ever exec'd** (no widget, no poster
provider) although pkd, lsd, runningboardd, chronod run without crashing → same root
cause as the home-screen widgets stuck on "Waiting…": iOS does not find or does not
launch extensions. `sweetnull`/`sweetscan` on PosterBoard, chronod, runningboardd, lsd,
pkd, xpcproxy: silent; SpringBoard's NSLogs are empty lines; launchd only logs to the
console for the first second. Exec log: 250 `exec xpcproxy`, 101 of them followed directly
by another xpcproxy (no target exec) → ~100 launches fail inside xpcproxy before the
posix_spawn print in kern_exec.c (0042). Next: kernel patch logging every failed
exec/posix_spawn (process, path, errno) and xpcproxy exit status/reason; needs the exact
xnu-8796.141.3 kern_exec.c/kern_exit.c (from the CI `xnu-buildtree` artifact).
Patch **0085** `surya-spawn-exit-log` (sources from the owner's buildtree (3)): `SPAWN FAIL name[pid] err N path` at posix_spawn's `bad:` label, and `EXIT name[pid] status reason ns/code` for non-zero exits (bluetoothd/fairplayd skipped), 300 lines each.
**Test 14 (0085):** only 10 lines: early-boot ENOENT spawns by launchd/MSUEarlyBootTask,
non-zero exits of sysstatuscheck, prng_seedctl, IOMFB_FDR_Loader, DumpPanic, aggregated,
driverkitd (sig 9). **No xpcproxy failure at all** → the "101 xpcproxy without target"
was a logging artifact: 0042's `exec NAME` is printed on only one posix_spawn branch, so
the exec log is incomplete and "no extension ever exec'd" is NOT proven. Patch **0086**:
`APPEX spawn|execve err N path` for every exec whose path contains ".appex".
**Test 15 (0086, owner also opened Today View):** **0 APPEX lines** → confirmed: no app
extension is ever exec'd, not even attempted (no failed spawn either). So the problem is
before launch: extension discovery (LaunchServices/PlugInKit registration of system
.appex bundles: lsd/pkd databases built on first boot) or a launch request refused in
runningboardd/launchd. Next: check what lsd/pkd know (their databases on the HFS root,
e.g. /private/var/containers/Data/System/*/Library/... and /private/var/mobile/Library/...),
or trace pkd/lsd file opens of the .appex Info.plists.
Patch **0087** `surya-vfs-extension-trace`: for lsd, pkd, PosterBoard, chronod, runningboardd, log open()/stat() of paths containing .appex / PlugIns / LaunchServices / ExtensionKit as `VFS name op err N path` (400 lines).
**Live-2 result (0087, 2026-10-24 09:58):** only lsd shows up (12 lines): no
LaunchServices.plist pref (ENOENT), no `.syncInterrupted`, **opens its database**
`…/InternalDaemon/857C69BB-…/Library/Caches/com.apple.LaunchServices-4035-v2.csstore`,
reads /System/Library/ExtensionKit/ExtensionPoints (5 .appexpt), no Caches/…LaunchServices.plist,
then finds **`Caches/com.apple.LaunchServices.error` present (stat err 0)** — and nothing
after that: lsd never opens any .appex / PlugIns path, **pkd, PosterBoard, chronod never
touch an extension path at all**. Hypothesis: the first-boot LaunchServices database build
failed/was interrupted (first boot ran 15 min at cpus=1), lsd left the `.error` marker and
keeps using a database without plug-ins. Patch **0088** prints the marker's contents
(`VFS LaunchServices.error size N read err E: text`). Likely fix afterwards: make lsd
rebuild (move the csstore and .error aside — needs approval, it changes userdata).
**Live-3 (0088):** `VFS LaunchServices.error size 0` → the marker is an **empty file**.
Patch **0089** `surya-ls-reset`: boot-arg `sweetlsreset=1` renames
`com.apple.LaunchServices-4035-v2.csstore` and `com.apple.LaunchServices.error` in lsd's
Caches dir to `*.sweetbak` (RENAME_EXCL, kernel context) when lsd first stats its
`.syncInterrupted` marker, i.e. before it opens the database → lsd builds a new one.
Reversible (rename back); use for one boot only.
**Live-4 (0089, `sweetlsreset=1`, 2026-10-24 10:25):** `rename …-4035-v2.csstore ->
.sweetbak err 0` (the .error marker was already gone: ENOENT). **lsd then scans
extensions for the first time** (`VFS lsd open … /Applications/DiagnosticsService.app/
PlugIns/Diagnostic-NNNN.appex/Info.plist`, 400-line cap reached). The boot sits on the
Apple logo while lsd rebuilds (system alive: sampler, battery, USB log keep going).

## SSH plan (2026-10-24)

`nc 192.168.7.2 62078` connects (lockdownd reachable over the kernel's USB Ethernet), but
lockdownd never answers an unpaired TCP peer (QueryType times out) → no shortcut.
Procursus (apt.procursus.us) no longer resolves; **Elucubratus** (apt.bingner.com, suite
ios/1443.00, iphoneos-arm) works: openssh-server/client 8.4-2, libssl1.1.1, bash 5.0.3,
coreutils(-bin) 8.31, grep, sed, ncurses, ncurses5-libs, readline, pcre2, profile.d,
ca-certificates (14 debs, 5.5 MB, owner's `~/ios-ssh/debs`; 'firmware' is virtual).
`tools/surya-add-ssh.py MOUNTED_ROOT DEBDIR PUBKEY` unpacks them into a mounted copy of
the root image, adds host keys, a key-only sshd_config block, root's authorized_keys and
a launchd job `com.openssh.sshd` (`sshd -D -e`, stderr → /dev/console). Flashing the result
resets userdata to a fresh root (needs owner approval).

## iOS audio side (sweetiolog=mediaserverd,audiomxd, live-4)

mediaserverd waits for **`IOAudio2Device`** and **`AppleAOPAudioController`** publications
(IOServiceFirstPublish notifications), looks up `IODeviceTree:/product/audio` and
`/product/haptics` (both missing from our ADT; D22AP has them), `vibrator`, `bluetooth`,
`ApplePPM` (none), `IOAccessoryManager` (0), opens AppleKeyStore and IOPMrootDomain.
So an iOS audio device means: an IOAudio2Device-family service (+ maybe the AOP audio
controller) and the /product/audio ADT node copied from d22ap.adt.
Patch **0090** `surya-audio2-stub` (boot-arg `sweetaudio2=1`): empty `IOAudio2Device`
class + `SweetAudio2Device` (IOResources) published as one, IOUserClientClass
`SweetAudio2UserClient`; logs `SWEET AUDIO2: …` newUserClient types, every externalMethod
selector + sizes, setProperties; accepts everything with zeroed outputs (discovery only).
**Live-7 (0090, sweetaudio2=1):** mediaserverd never opened the stub (no newUserClient /
selector lines; the stub's own start line is too early for the live log). Patch **0091**
`surya-iokit-getprop-trace`: the sweetiolog trace also logs every property read
(`IOK name: getprop Class(name) 'key' -> found|none`) and whole-property reads
(`IOK name: getprops Class(name)`), to see what mediaserverd checks on IOAudio2Device.
**Live-8 (0091):** stub published (`SWEET AUDIO2: IOAudio2Device stub published`);
mediaserverd reads on it only **`'device UID'` (2x, none) and `'is private'` (none)**, then
stops. Elsewhere: /product `builtin-mics`, `car-integration`, `product-id`, `ui-pip`;
/product/audio `supports-always-listening`; /chosen `software-behavior`,
`mac-address-bluetooth0`; arm-io `soc-generation`; D22AP `region-info` (all logged).
Patch **0092**: stub gets `device UID`, `is private`=false, `device name`,
`device manufacturer`, `model UID`, `transport type`='bltn', `clock domain`=0.
`tools/mkadt.py`: env `SWEET_ADT_PRODUCT_CHILDREN=audio[,haptics]` copies those /product
children (whole subtree, iBoot placeholder props dropped, phandles re-assigned) from
research/ipsw-x/d22ap.adt; prints the copied property names. Default unchanged.
Test: `SWEET_ADT_PRODUCT_CHILDREN=audio CPUS=8 ARGS="... sweetiolog=mediaserverd,audiomxd" tools/surya-test4.sh KERNEL 5`.
D22AP /product/audio holds only `wireless-splitter` and `supports-always-listening`.
**Live-6 (with it):** mediaserverd now finds `IODeviceTree:/product/audio -> IOService`
(looked up 6x), no crash, still waits for IOAudio2Device / AppleAOPAudioController.
Same boot: home screen came up quickly (no rebuild), lsd 12 VFS lines and
**`LaunchServices.error` exists again** (size 0) → lsd itself re-creates the marker
after building; no other process touches an extension path.

## Backlight plan (research 2026-10-23)

- Hardware: live DT `qcom,wled@d800` on **PM6150L SID 5**, `qcom,pm6150l-spmi-wled`, ctrl
  `0xd800`, sink `0xd900`, string-cfg 0x07, fs-current 25 mA, CABC on. Mainline
  `drivers/video/backlight/qcom-wled.c`: `qcom,pm6150l-wled` = **WLED5**; brightness =
  15-bit LE at sink+0x53/0x54 (MOD_A) or +0x63/0x64 (MOD_B), then sync toggle at
  sink+0x65 (write 0, then bit0/bit1); module select per string at sink+0x73+n*0x10.
  Read SRC_SEL / brightness first to learn which module ABL uses.
- Kernel SPMI today (patch 0062 `sweet_spmi.c`) is read-only; need an EXT_WRITEL path
  (PMIC arbiter v5, `arb=0x50000000` in the log; opcode 0 in the channel CMD register,
  WDATA0 first) for APID of PPID 0x5d9 if APPS owns it.
- iOS side: backboardd looks for an IOService with `IOPropertyMatch backlight-control =
  true` and for `IODeviceTree:/backlight` (both "none" in `logs/test5.txt` lines 885/889).
  Next: dump the real D22AP `/backlight` node (owner's `research/ipsw-x/d22ap.adt`) and
  add a `SweetBacklight` service with those properties that logs every property set /
  user-client call (IOKit trace, patch 0049), then map the value to WLED brightness.
  Same service gives real screen-off (brightness 0) for the power button.

### Patch 0083 `surya-wled-backlight` (2026-10-23, untested)

- `bsd/dev/sweet_spmi.c`: init made race-safe (SweetBattery and SweetBacklight may start
  together); reads also allowed for SID 5 peripherals 0xd8/0xd9; new
  `sweet_spmi_write(sid, addr, val)`: EXT_WRITEL on chnls `0x0c600000 + 0x10000*APID`
  (WDATA0 +0x10, CMD +0x00 = addr<<4, STATUS +0x08), only for SID 5 registers 0xd846,
  0xd953/54, 0xd963/64, 0xd965 and only if the ownership table (cnfg+0x700+4*APID &7)
  gives the APID to EE 0 — same rules as Linux spmi-pmic-arb v5.
- `iokit/Kernel/arm/SweetBacklight.cpp` (IOResources personality, only with boot-arg
  `sweetbl=1`; `sweetbl=2` also dims to ~11% for 2 s at start as a visible self-test):
  reads WLED state at start and logs `SWEET BL: ctrl mod_en=… sink A en=… lvl=…`; picks
  the enabled module; publishes `backlight-control = true` and
  `IODisplayParameters.brightness {min 0, max 65536, value}`; logs every setProperties /
  newUserClient (`SWEET BL: …`) so backboardd's real protocol shows in the log; applies
  `brightness`/`IODisplayParameters.brightness(.value)` with a square curve (floor 0.5%).
- `SweetFramebuffer` RequestPowerChange → `sweet_backlight_display_power()`: clears /
  restores ctrl 0x46 bit 7 (WLED module enable), so screen off turns the LCD light off.
- Checked here: patch applies to the reconstructed post-0082 files; `clang -fsyntax-only`
  with stub headers (C and C++). Not built by CI yet.

**Test 8 (2026-10-23 ~22:40, CI run 40011481563, `ARGS="sweetbattery=1 sweetbl=2"`):**
`SWEET BL: ctrl mod_en=0x80 sink A en=0x80 w=0 lvl=0x7ff B en=0 … sync=0x3 src=0/0/0` →
module A, **12-bit** (max 0xfff), ABL leaves 0x7ff (50%). Self-test visibly dimmed the
screen (owner) → **SPMI writes work**. `SWEET FB: display off` → `SWEET BL: backlight off
(mod_en was 0x80)` and on again → **screen-off really turns the LCD light off**.
backboardd matched `backlight-control` → SweetBacklight, still looked up
`IODeviceTree:/backlight` (none), but **never called setProperties or newUserClient**, so
the slider does nothing. And the UI became **noticeably laggy**; the same kernel without
`sweetbl` was smooth again (A/B by the owner) → backboardd's brightness machinery costs
CPU once it finds a backlight service. Patch **0084**: `sweetbl` is a bit mask
(1 screen-off hook, 2 publish backlight-control [experimental], 4 self-test);
recommended `sweetbl=1`. Slider: needs the real protocol (likely the D22 `/backlight`
ADT node + whatever CoreBrightness reads) — later.

**Test 9 (2026-10-23 ~23:40, kernel with 0084, `ARGS="sweetbattery=1 sweetbl=1"`):** smooth
again and screen off is fully dark (owner: "it works"). Brightness slider in Control
Center / Settings moves but the panel stays the same (expected: no path from iOS to
SweetBacklight yet). The Control Center volume slider no longer reacts to dragging, but
the hardware volume keys still change the level and show the HUD (no audio hardware
anyway); probably a touch/gesture issue in that module, low priority.

## Audio plan (research 2026-10-23)

Facts from the live DT (`surya-dump/live.dts`):
- Sound card `sm6150-wcd9375-snd-card` (`qcom,sm6150-asoc-snd`): Bolero digital codec
  (rx/tx/va macros) + WCD9375 (headphone/mic), everything through the **ADSP** (q6 AFE/APR;
  `qcom,lpass@62400000` = `pil-tz-generic`, pas-id 1, firmware "adsp").
- Speakers: **two TI TAS256x** (`ti,tas256x`, left 0x4d, right 0x4c, stereo) on
  `i2c@0xa8c000` = **QUP1 SE3** (global SE9), pins gpio46/47 func qup13 (NORTH),
  reset PM6150L GPIO8 (active low, DT default output-low) and TLMM gpio91, irq gpio58/30.
  Audio data over **tertiary MI2S** (gpio53-56, func ter_mi2s, WEST), msm-mi2s-master.
- Haptics: awinic aw8624 (not audio). fsa4480 USB-C audio switch at 0x43 on the same bus.
- GCC: QUP1 S3 CBCR 0x183a4, RCG 0x183a8, vote 0x5200c bits 18-21 + 25.

Plan: milestone 1 = a beep from the shim without the ADSP (TAS256x over I2C + LPASS
LPAIF MI2S/DMA driven directly, as Linux does on sc7180 Chromebooks; **unknown** whether
LPASS is reachable from the apps CPU with the ADSP off). Then iOS's audio HAL side.
Step A1 (`SURYA_AUDIO=1 shim/build-surya.sh`, no payload): GCC/TLMM/PM6150L-GPIO8 reads,
QUP1 SE3 GENI I2C (copy of upstream's sweet touch I2C code), read TAS256x page-0 regs
0x00-0x07 and 0x7d at 0x4c/0x4d (pointer writes + reads only). LPASS not touched yet.
**A1 result (2026-10-23 23:56, photo `evidence/2026-10-23-audioA1-*.jpg`):** QUP1 clocks
were all off at entry (vote 0x41000000), SE3 RCG has DFS (dfsr 0x21, level 0 XO/1),
SE3 fw 0x303 = **I2C firmware loaded**, HW FIFOs OK, bus setup OK. gpio46/47 cfg 0
(gpio, input), **gpio91 cfg 1 (pull-down) io 0 = reset 2 held low**; PM6150L GPIO8
type/subtype 0x10/0x11 (GPIO MV), status1 0x80, out_src 0x00, out_ctl 0x01, en 0x80
(mode byte cut off on screen). **Both amps NACK** (expected with resets low).
Step A2 (`SURYA_AUDIO=2`): drive gpio91 high and PM6150L GPIO8 high (mode output,
DIG_OUT_SOURCE_CTL 0x80 = inverted low), wait 20 ms, probe again.
**A2 result (2026-10-23 23:59, photo `evidence/2026-10-23-audioA2.jpg`): BOTH AMPS ANSWER.**
GPIO8 was mode 0 (input) with pull 4 (pull-down), en 0x80 → set to output, src 0x80 OK.
gpio91 cfg 0x200 io 0x3. Amp 0x4c regs 00-03 = `00 00 0e 20`, 04-07 = `c6 22 09 ..`,
0x7d = 0x10; amp 0x4d = `00 00 8e 20`, `c6 22 09 ..`, 0x7d = 0x00. Reg 0x02 = 0x0e matches
the TAS2562 PWR_CTL reset value (software shutdown). Next: audio data path (LPASS MI2S).
LPASS facts: sm7150 mainline uses the ADSP (q6afecc; LPI pinctrl at 0x62b52000).
sc7180 (ADSP-less in mainline): lpasscorecc 0x62d00000, lpass_cpu hdmiif 0x62d87000 /
lpaif 0x62f00000, lpass_hm 0x63000000, needs GCC_LPASS_CFG_NOC_SWAY_CLK (0x47018,
not in gcc-sm7150.c). Step A3 (`SURYA_AUDIO=3`) reads those (may freeze). Plan B if
LPASS is locked: bit-bang I2S on gpio53-56 at a low sample rate (CPU-driven beep test).
**A3 result (2026-10-24 00:01, `evidence/2026-10-24-audioA3-*.jpg`):** GCC 0x47000 =
0x80000000, 0x47018 = 0 (no sc7180-style sway branch there) → **froze on the first LPASS
read (0x63000000, lpass_hm)**. Treat LPASS as unreachable without the ADSP for now.
Plan B facts: tertiary MI2S rx-lines 0x01 → **SD0 gpio55 = playback data to the amps**,
tx-lines 0x02 → SD1 gpio56 = IV sense from the amps; SCK gpio53, WS gpio54 (msm master).
TAS2562 TDM_CFG0 (0x06) reset 0x09 = 48 kHz, frame start; SAMP_RATE 000 = 8 kHz exists.
Step A4: TLMM write timing + amp regs 0x00-0x0f.
**A4 result (2026-10-24 00:03, `evidence/2026-10-24-audioA4.jpg`):** the printed ns/op is
1000x too big (formula bug: value/1000 = ns): **TLMM write ≈ 40 ns (posted), read ≈ 547 ns**.
A CPU-generated I2S at 8 kHz (256 kHz BCLK, a few writes per bit) is well within reach.
Amp regs 0x00-0x0f, both: `00 00 0e 20 c6 22 09 02 0a 10 13 02 00 04 05 06` (0x4d has
0x8e at 0x02). Matches TAS2562 defaults (TDM_CFG0 0x09 = 48 kHz).
Step A5 (`SURYA_AUDIO=5`): first sound attempt. CPU-generated I2S (gpio53 BCLK, 54 WS,
55 SD0; 56 untouched), I2S 2x32-bit slots, 24-bit words, rising-edge latch (amp reset
defaults per Linux tas2562.c: TDM_CFG1 0x02 offset 1, TDM_CFG2 0x0a 32/24-bit, TDM_CFG3
0x10 slots 0/1), 8 kHz (TDM_CFG0 = 0x01), BCLK 512 kHz paced by CNTPCT. Amps: PB_CFG1 =
0 (min gain 8.5 dB), PWR_CTRL active with sense off, 500 Hz sine at about -24 dBFS for
1.5 s between 0.3 s of silence; then PWR_CTRL restored (shutdown), pins back to inputs,
status 0x24-0x2b dumped. Open risk: the amps' clock monitor may not accept the
CPU-generated clock (then no sound, status shows it).
**🎉 A5 result (2026-10-24 00:08): FIRST SOUND ON SURYA.** The owner heard the beep from
the **bottom (main) speaker**; nothing reported from the earpiece/top speaker yet.
The CPU-generated I2S at 8 kHz is accepted by at least one TAS2562. Photo
`evidence/2026-10-24-audioA5.jpg`: both SETUP err=0, after: PWR 0x0e / 0x8e, regs 0x24-0x2b
`04 00 51 80 00 50 41 c0` (0x4c) and `04 00 51 80 00 50 41 70` (0x4d): no obvious fault
difference. A5 now plays amp 0x4c alone, then 0x4d alone (A5b) to map amps to speakers.
**A5b result (00:10):** owner heard **both** beeps (0x4c alone, then 0x4d alone) from the
**bottom**. Unexplained: either both amps feed the bottom speaker (unlikely for a stereo
phone), or the earpiece output is too faint at this level and the sound carries through
the body, or one amp did not follow the PWR_CTRL writes. Next time: louder/longer per-amp
test plus status read between the two phases.
A5b photo (`evidence/2026-10-24-audioA5b.jpg`): all writes err=0; after: 0x24-0x2b =
`04 00 51 80 00 d0 41 d0` (0x4c) / `04 00 51 80 00 d0 41 a0` (0x4d): byte 0x29 went
0x50 → 0xd0 on **both** amps vs A5 (bit 7 set on both), so both amps saw the same event;
consistent with both having played. Register meanings still to look up (TAS2562 datasheet).
Step A5c: 0x4c alone at 500 Hz, then 0x4d alone at 1 kHz, about -12 dBFS (4x), 2 s each, both amps' PWR_CTRL and status read around each phase.
**A5c result (00:14, `evidence/2026-10-24-audioA5c.jpg`): STEREO MAPPED.** Low beep
(amp **0x4c**, DT "right") from the **bottom speaker**; high beep (amp **0x4d**, DT "left")
from the **earpiece/top speaker**. PWR_CTRL confirms one amp active at a time
(0x0c/0x8e, then 0x0e/0x8c). Status 0x29 bit 7 set after playing (0x50 → 0xd0).
So both speakers work through the CPU-generated I2S.

## Open questions (in order)

1. ~~Live DT of this phone~~ — done 2026-10-23, see above.
2. ~~Does ABL leave the panel in video mode?~~ — DT says video mode + cont-splash; confirm on screen with the shim.
2b. ~~Splash pixel format and stride~~ — a8r8g8b8, stride 4320 confirmed by Test 3.
3. Is the `spi0` serial engine already loaded in SPI mode at handoff (as sweet
   relied on ABL-loaded I²C firmware)?
4. Does the Novatek touch IC need host-uploaded firmware before it reports touches?
5. Stock `boot.img` header offsets for `shim/build.sh`.

## Plan

1. **Hardware map (read-only).** Dump live DT, `/proc/iomem`, stock `boot.img`
   from recovery. No writes to the phone.
2. **Config.** Surya values in `tools/mkadt.py`, `shim/console.h`, `shim/mmu.h`,
   `shim/shim.c`, `shim/build.sh`, early-fb patches 0010/0012.
3. **Shim-only boot** via `fastboot boot` (nothing flashed): shim text on screen
   confirms the framebuffer.
4. **Kernel boot** `cpus=1 sweettouch=0 sweetkeys=0`: log scroll confirms memory,
   IRQs, timer; UFS probe.
5. **iOS root** — only with explicit approval (erases `userdata`).
6. **Buttons**, then **Novatek SPI touch**.
7. Everything else (Wi-Fi, audio, GPU, …) is unsupported, as on sweet.

## Next action

Test 5 needs explicit owner approval (erases userdata = Ubuntu Touch).

## Previous next action

Test 2: read-only backup of `persist`, `modemst1/2`, `fsg`, `fsc`, `boot`,
`dtbo`, `vbmeta` from Ubuntu Touch, and get the `boot.img` header + DTB for
`shim/build.sh`.

### PosterBoard crash report via SSH (test11)
- Verified: `PosterBoard-…162034.0003.ips` = EXC_BREAKPOINT/SIGTRAP on thread 3 in
  `-[PBFPosterExtensionDataStore _stateLock_setupSwitcherConfigurationForFirstTime]`
  (called from `_stateLock_updateExtensions…` <- `prewarmWithCompletion:` via XPC). `asi` empty.
  Same spot the old 4-byte patch skipped. launchd restarts PosterBoard, which then stays up.
- Hypothesis: first-time setup traps because no poster extension is available
  (consistent with 0 `.appex` launches). Next: check on-device which extensions/extension points exist.
- Photos: evidence/test11-* (Today View widgets empty, home "Waiting…", App Library works).

### ROOT CAUSE of no wallpaper / "Waiting…" widgets: "Unable to find AMFI" (test11, iOS unified log)
Method: copied /var/db/diagnostics + /var/db/uuidtext over SSH, decoded on the PC with Mandiant
macos-UnifiedLogs (`unifiedlog_iterator -m log-archive`), filtered with tools/surya-ioslog-filter.py.
Verified chain (lsd pid 101, ~6 min after boot):
1. ExtensionFoundation (in lsd): `amfi_interface_query_bootarg_state returned error Policy not found`
   then `Failed to read extension point cache at URL <private> … extensionKit.errorDomain Code=12
   "Unable to find AMFI"`. MobileSystemServices `-[MIDaemonConfiguration codeSigningEnforcementIsDisabled]`
   hits the same "Policy not found".
2. So the extension point catalog is empty: `MICopyExtensionCacheEntryWithPlatform: Extension cache does
   not have an entry for <every point>` (posterkit.provider, widgetkit-extension, diagnostics, intents,
   notifications, fileprovider, quicklook, spotlight, …).
3. lsd rejects every such appex: `Ignoring app extension at …/CollectionsPoster.appex due to validation issue(s)`.
4. PosterBoard finds no poster provider -> `failure in _stateLock_setupSwitcherConfigurationForFirstTime
   (PBFPosterExtensionDataStore.m:3431) : Invalid condition not satisfying: !_stateLock_switcherConfiguration`
   -> SIGTRAP (crash report). chronod finds no widget extensions -> "Waiting…".
The data itself is fine: /System/Library/xpc/extensions.plist (+ .sig) lists all 138 points incl.
posterkit.provider and widgetkit-extension; extension point definitions also in PosterKit/WidgetKit
Info.plist NSExtensionSDK; 129+ appex present.
Why: "Policy not found" = ENOPOLICY from __mac_syscall: userspace calls the MAC policy named "AMFI",
but our built-in policy (patch 0035) registers as mpc_name "SWEET AMFI" and has no mpo_policy_syscall.
Next: learn the AMFI policy-syscall ABI used by amfi_interface_query_bootarg_state (disassemble from
the dyld shared cache), then register as "AMFI" with a minimal mpo_policy_syscall.
- AMFI syscall ABI (verified, `ipsw dyld disass` on the phone's dyld cache, symbol in FrontBoardServices):
  `amfi_interface_query_bootarg_state(uint64_t *out)`: `*out = 0; __sandbox_ms("AMFI", 0x60, &v)`;
  on success `*out = v`, else returns errno. NULL out -> EINVAL.
- Patch 0093 (`0093-surya-amfi-policy-syscall.patch`): built-in AMFI MAC policy renamed "SWEET AMFI" -> "AMFI",
  adds mpo_policy_syscall: 0x60 copies out 0 (no AMFI boot-args); other calls ENOSYS; first use of each
  call logged as `SWEET AMFI: name syscall 0xNN`. Test: boot with `sweetlsreset=1` (forces lsd rebuild),
  then grep the live log for `SWEET AMFI:` and check wallpaper/widgets; re-pull the iOS log and grep
  "Unable to find AMFI" / "Extension cache does not have an entry".

### Audio, kernel 11 (patch 0092) result (live-11)
- Verified: mediaserverd now reads SweetAudio2Device `device UID` (found, 2x), `is private` (found), then
  `supports prewarming` (none) and `data exchange blocks` (none), and stops there: it never opens a user
  client on the device; no crash. It also reads /product/audio `supports-always-listening` (found),
  /product `builtin-mics` (found), /product/haptics (none).
- Next: learn the expected format of `data exchange blocks` (IOAudio2 shared-memory description) from
  the dyld cache (`ipsw dyld str` / `xref` / `disass`).
- IOAudio2 property names CoreAudio reads (verified, CoreAudio __cstring around 0x1afb01a00-0x1afb02095,
  sources AudioHAL/Source/AMCP/IOAudio2/IOAudio2_Driver.cpp and Old_HAL/.../HALS_IOA2UCDevice.cpp):
  driver: `device UID`, `is private`;
  device: `device name`, `device manufacturer`, `model UID`, `input latency`, `output latency`,
  `io buffer frame size`, `input safety offset`, `output safety offset`, `is running`,
  `input channel layout`, `output channel layout`, `wants input trap`, `wants output trap`,
  `exclusive access owner`, `headset info`, `custom property info`, `supports client description`,
  `legacy UID list`, `allows auto route`, `input streams`, `output streams`;
  stream: `stream ID`, `format ID`, `min sample rate`, `max sample rate`, `available formats`, …,
  `starting channel`, `terminal type`, `buffer mapping options`;
  controls: `controls`, `control ID`, `base class`, `class`, `scope`, `element`, `read only`, `value`,
  `property selectors`, `minimum value`, `maximum value`, `range map`, `transfer function`,
  `start int value`, `start db value`, `integer steps`, `db per step`, `selectors`,
  `left/center/right value`, `left/right channel`;
  `data exchange blocks` -> entries with `block ID`, `descriptor`, `mapping options`; `supports prewarming`.
  (Device class in CoreAudio: HALS_IOA2UCDevice = IOAudio2 user-client device.)
- test12 (kernel 12 = 0093): `SWEET AMFI: lsd syscall 0x60` answered, "Policy not found" gone, but lsd still
  logs `Failed to read extension point cache … Code=12 "Unable to find AMFI"`; 0 APPEX; PosterBoard still traps
  in first-time setup (crash report …161518). Boots in the decoded log are told apart by boot_uuid
  (timestamps restart at 1970 every boot): test11 = CE0E180B, test12 = 88C6861D. The nil-object PosterBoard
  crash (…163313, `-[PBFHomeScreenPreviewImageBuilder _imageForView:]` -> `attempt to insert nil object
  from objects[1]`) happened late in the test11 boot, not in test12.
- Second AMFI dependency (verified, disassembly of `+[NSDictionary(ExtensionKitAdditions)
  _EX_dictionaryWithSignedURL:error:]`, logs/ex_signedurl.txt on the PC): entitlement check
  `com.apple.private.amfi.can-check-trust-cache`; `SecStaticCodeCreateWithPath` + `SecCodeSetDetachedSignature`
  (<plist>.sig) + `SecStaticCodeCheckValidity` + `SecCodeCopySigningInformation` (kSecCodeInfoUnique = cdhash)
  + `SecCodeMapMemory`; then `IOServiceMatching("AppleMobileFileIntegrity")`, `IOServiceOpen(type 0)`,
  `IOConnectCallMethod(sel 6, scalar in {1}, struct in = cdhash, no outputs)`: 0 -> "cdhash: %@ is trusted",
  0xe00002f0 -> "not in trust cache", else "Unknown error". No such service -> "Unable to find AMFI".
- Patch 0094 (`0094-surya-amfi-iokit-service.patch`): IOService class `AppleMobileFileIntegrity` (IOResources
  match) + `SweetAMFIUserClient`: selector 6 with a 20..64-byte cdhash -> kIOReturnSuccess (root filesystem is
  the trust anchor, as in sweet_amfi.c); other selectors kIOReturnUnsupported; logs `SWEET AMFI kext: …`.

### WALLPAPER AND WIDGETS WORK (test14, kernel 13 = 0093 + 0094)
- Before test14 the LaunchServices DB still held test12's state (built while AMFI failed, 0 plug-ins):
  test13's `sweetlsreset=1` did nothing (`rename … -> .sweetbak err 17`, the .sweetbak from test12 existed),
  so lsd did not rescan; pkd `Candidate plugin count from LaunchServices: 0`, PosterBoard `Received 0 extensions`.
- Fix done by hand over SSH (renames only, nothing deleted), in
  /private/var/mobile/Containers/Data/InternalDaemon/56187CEC-3E3C-4071-ABD3-8D03572C43EC/Library/Caches/:
  `….csstore.sweetbak` -> `….csstore.sweetbak-test12` and
  `SystemDataOnly-com.apple.LaunchServices-4035-v2.csstore` -> `….sweetbak-test12` (patch 0089 does not touch
  the SystemDataOnly store). Then booted kernel 13 with sweetlsreset=1 (+ audio args).
- Result (photos evidence/test14-*): lock screen and home screen show the blue gradient default wallpaper with
  the coral lock-screen clock; home screen Photos widget renders ("No content available"); Today view shows the
  Batteries widget (96%, charging ring) and a Screen Time widget in placeholder state. App Library background
  is plain white/grey (blur material missing, probably no GPU).
- The live log for test14 was not captured (logs/test14.txt empty), so APPEX/crash counts for this boot are
  unknown; check over SSH.
- TODO: make 0089 robust (numbered backups and also the SystemDataOnly store).

## GPU plan (2026-10-24): follow HackiOS / ios-topaz / ios-sailfish
How others did it (verified from their READMEs/source, cloned read-only):
- **HackiOS** (POCO X5 Pro, SD778G, Adreno 642L = a6xx with GMU), open source since 2026-10-22:
  kernel github.com/oosexgang/hackios-xnu-kernel (APSL 2.0): `bsd/dev/redwood_adreno.c` (4.1k lines: CX power,
  clocks, fuses, SMMU contexts, GMU firmware + HFI, TrustZone zap shader, CP ring with a660_sqe.fw) and
  `iokit/Kernel/RedwoodGPU.cpp` (1.3k lines, msm-style GPU client for Mesa); user space
  github.com/oosexgang/hackios-xnu-userland (MIT): `eagl.c` (OpenGL ES bridge), injected into backboardd,
  Mesa 25.0.7 freedreno with Darwin patches (`tools/mk-mesa.sh`, `tools/mesa/*.patch`). CoreAnimation uses its
  OpenGL ES renderer; Metal only partial (shader work in progress). Firmware from the phone's /vendor/firmware.
- **ios-topaz** (Redmi Note 12 4G, Adreno 610, no GMU) ported HackiOS's GPU work in ~2 days (patches 0900-0947,
  userland/gpu, userland/mesa/freedreno-darwin.patch); GPU params e.g. GPU_ID 610, CHIP_ID 0x06010001.
- **ios-sailfish** (Pixel 1, Adreno 530): own driver + Mesa freedreno as sweetgl.dylib in backboardd.
surya: Adreno 618 (SM7150), a6xx **with GMU** -> closest template is HackiOS (a660 family), with a618 specifics
from Linux drm/msm (a6xx_gmu.c legacy HFI for a618/a630, a6xx_catalog). Firmware: device-signed zap
`a615_zap.mbn` is in github.com/sm7150-mainline/firmware-xiaomi-surya (local /home/claude/fw-surya);
`a630_sqe.fw` + `a618_gmu.bin` are generic (linux-firmware). Addresses/clocks/OPPs: surya-dump/live.dts.
Steps (each one a fastboot-boot test, nothing flashed): G0 prerequisites (firmware into the image, Mesa build
toolchain); G1 read-only (GPU clocks in GCC, fuses/speed bin, GPUCC state); G2 CX GDSC + clocks; G3 SMMU context;
G4 GMU firmware + start + HFI; G5 TrustZone zap shader; G6 GX power via GMU, CP ring + sqe microcode, first
command; G7 IOKit client (RedwoodGPU-style) + Mesa freedreno (a618) in backboardd; G8 CoreAnimation GLES renderer.
- G1 = patch 0095 (`0095-surya-gpu-g1-readonly-probe.patch`): IOKit `SweetGPU` (IOResources), boot-arg
  `sweetgpu=1`, reads only: GCC GPU CBCRs 0x71004/0x7100c/0x71018 + vote 0x52004 (bits 15/16), QFPROM 0x780000+0x41a0
  speed bin (bits 21..28), and GPUCC 0x5090000 (sc7180 offsets: cxo_aon 0x1004, gx_gdscr 0x100c, cx_gdscr 0x106c,
  crc_ahb 0x107c, cx_snoc_dvm 0x108c, cx_gmu 0x1098, cxo 0x109c, gmu rcgr 0x1120/0x1124) only if the GPU AHB clock
  is on. Log lines `SWEET GPU: …`.

### GPU prior art survey (2026-11-01)
- **mxtpasontop/ios-sweet, branch `gpu`** (patches 0078-0098): Adreno 618 on **SM7150 (Redmi Note 10 Pro = same SoC as
  surya)**, same ios-sweet code base. Hardware results in its NOTES.md: SCM/PAS queries (0088), crypto BCM vote for PAS
  (0089/0090), GMU boot + HFI + GX power + **signed zap authenticated via PAS id 13** (0092, status 0 for INIT_IMAGE,
  MEM_SETUP, AUTH_AND_RESET, SHUTDOWN), CP memory + SMMU CB1/SID0 set up (0093); **stuck at CP start** (0097: writing
  CP_SQE_CNTL=3 cold raised CP_IRQ bit 7 = illegal instruction); last commit 2026-10-20 (0098 not booted). Repository
  has no licence file for its additions -> use as a reference (facts, order), write our own code, credit it.
- **ry-diffusion/bergamota** (Poco F1, SDM845, Adreno 630, same GMU generation): docs/GPU_A630_BRINGUP.md, stages 1-7
  (probe, CX power, GMU firmware, SMMU + HFI v1, GX, zap, CP), keep-up + IOKit client (patches 0180-0182), EAGL + Mesa
  payload (`bglrender`); notes SM7150 values: GPU PDC cfg/seq 0xb290000/0xb490000, GCC ddrss_gpu_axi 0x4452c, "ABL
  leaves the GPU off on SM7150". Its Mesa/EAGL build needs a Mac with Xcode.
- **HakiOS** (now `hakios-xnu-kernel`, device repos via tools/hakios-device.py; redwood = hakios-sm7325): full working
  CP + Mesa freedreno + EAGL stack (MIT / APSL 2.0); Metal "partly, nothing drawn yet".
- **ios-topaz**: HakiOS's stack ported to Adreno 610 in ~2 days.
Plan stays G1..G8; for G2-G6 follow the SM7150 fork's verified order (CX power, SMMU/TCM, GMU boot, HFI, GX, SCM
crypto vote, PAS zap), for G6-G8 (CP start, client, Mesa) follow HakiOS / ios-topaz / Bergamota.

### Internet over USB (2026-11-01, verified)
- PC: forwarding + NAT (192.168.7.0/24 -> default-route interface); phone: default route via 192.168.7.1.
  `route`/`netstat`/`ifconfig` from Elucubratus `network-cmds_543-1` (debs/1443.00/) copied to /var/root/bin
  (no ping in that package). Result: `exec 3<>/dev/tcp/1.1.1.1/80` from the phone connects.
- `tools/surya-usb-internet.sh` does both sides (temporary, rerun after a reboot). DNS / iOS's own view (configd,
  Safari) not checked yet: ue0 is created by the kernel without configd knowing it.
- DNS: iOS ships no scutil (and Elucubratus has none), so `tools/suryanet/` (our own, built on Linux with clang +
  ld64.lld, .tbd stubs, ad-hoc signed; `tools/suryanet/build.sh`) publishes State:/Network/Service/surya-usb/IPv4
  {192.168.7.2/24, Router 192.168.7.1, ue0} and /DNS {1.1.1.1, 8.8.8.8} to configd. Copy to /var/root/bin, run as root.
- Verified 2026-11-01: after `suryanet`, names resolve on the phone ("internet works"). tools/surya-usb-internet.sh
  now also runs suryanet and tests TCP + DNS. (A test with `exec 3<>/dev/tcp/...` in the login shell ended the SSH
  session once; the script uses `bash -c`.)
- `bash` "Killed: 9" during the DNS test = guard exception (reason ns 23, code 0x4000000200000003: GUARD_TYPE_FD,
  flavor dup, fd 3): the resolver's guarded fd to mDNSResponder was fd 3 and the test's `exec 3<>` dup'ed over it.
  Test artefact, not a DNS failure; the script now uses fd 9.
- Safari loads web pages over the USB internet (user, 2026-11-01), but has trouble drawing the page text
  (not investigated yet; WebKit's GPU/WebContent process and missing GPU/Metal are the first suspects).

### CI: macos-14 retired (2026-11-02) -> macos-15 + Xcode 16
- GitHub retires the macos-14 runner image on 2026-11-02 (brownouts in October, reduced capacity -> run #19 sat in
  "Queued"). macos-14 was used for Xcode 15, whose iig matches xnu-8796's IORPC. Patch 0096 adds
  `IORPCMessage *kernelContent` to `struct IORPC` (KERNEL only) and fills it at the two IORPC constructions in
  IOUserServer.cpp, as xnu-11215 does, so Xcode 16's iig output compiles. Workflow: input `runner` (default
  macos-15), Xcode 16.2 if present. Not yet built: the first macos-15 run may show more Xcode 16 issues (make -k).
- **oosexgang/hakios-metal** (MIT, last commit 2026-11-01): a real Metal driver for the Adreno in C++, no Mesa GL in
  between: PM4 packets, a6xx registers checked against Mesa's XML, buffers/submits/fences over the msm-style requests of
  HakiOS's kernel GPU driver, compute dispatch, textures/samplers, sysmem draws (one colour target), clears, blending;
  AIR -> NIR (HakiOS front end) -> ir3 (Mesa) compiled on the device; an MTLDevice plug-in so
  `MTLCreateSystemDefaultDevice()` returns it. Measured on the phone (Oct 28-29): Apple kernels from PortraitFilters
  bit-exact vs an LLVM reference; triangles/clears/blends exact. Not yet: GMEM, MSAA, many formats; CoreAnimation not
  on it. Hard-wired to chip 0x06030500 (A635 family = Mesa "a6xx gen4"); our A618 is "a6xx gen1" -> the chip
  constants/magic registers (Mesa freedreno_devices.py) would need a second row. Builds for iOS on Linux with HakiOS's
  cross toolchain (`make ios`), which may also be our route for Mesa (no Mac needed). Depends on the kernel GPU
  driver (our G1..G7) being in place first.
- test16 (kernel 14 = run #21, first macos-15/Xcode 16 build; boots normally): no `SWEET GPU` lines. Cause: IOLog
  writes to the console only (`_IOLogv` -> os_log + console_printbuf), not the message buffer the USB live log
  replays from boot; IOLog lines from IOResources start() (SWEET GPU, "SWEET AUDIO2 ... stub published",
  "AppleMobileFileIntegrity service published") are lost, later ones (after USB is up) arrive. Patch 0097: the
  G1 probe logs with printf.
- **G1 result (test17, kernel 15 = 0097; verified):** GPU AHB clock is on (GPUCC was read). GPLL0 / GPLL0_DIV for the
  GPU **not voted** (0x52004 = 0x01241d7b). **CX GDSC 0x00222001 and GX GDSC 0x00222001: SW_COLLAPSE set, PWR_ON
  clear -> both off** (as on sweet/SDM845: ABL leaves the GPU off). cx_gmu CBCR 0x80004220 (off; wake/sleep field
  already 0x42), cxo CBCR 0x80000001 (enabled, not running: CX off), cxo_aon 0, crc_ahb 0, cx_snoc_dvm 0x80000000,
  GMU RCG cmd 0x80000000 cfg 0 (root off). Speed bin = 0xa7 (qfprom 0x41a0 = 0x14e68410, bits 21..28) ->
  dt `qcom,gpu-pwrlevels-4`: 800 / 650 / 565 / 430 / 355 / 267 / 180 MHz, initial level 6 (180 MHz). The first
  lines (header + GCC CBCRs) fell off the start of the live log's 64 KiB backlog. Next: G2 (CX GDSC on, GPLL0
  votes, GMU clock 200 MHz, CX clocks) after the SM7150 fork's 0079 and Bergamota stage 2.
- Patch 0098 (`0098-surya-ls-reset-numbered-backups.patch`): `sweetlsreset=1` now also moves
  `SystemDataOnly-com.apple.LaunchServices-4035-v2.csstore`, and uses the first free backup name `.sweetbak`,
  `.sweetbak2` .. `.sweetbak9` instead of giving up with err 17 when `.sweetbak` exists. Log line per file:
  `VFS sweetlsreset: rename <file> -> <suffix> err N`. No more manual renames over SSH before a reset.
- 0098 verified (test18, kernel 16): `rename …csstore -> .sweetbak2 err 0` (a .sweetbak from test14 existed),
  `rename SystemDataOnly-…csstore -> .sweetbak err 0`, `….error -> err 2 (no such file)` (harmless). Reset boots
  sit on the Apple logo for ~15-20 min while lsd rebuilds.
- test18 after the automatic reset: lock-screen battery widgets (93%), Today view Batteries widget (93%) and Screen
  Time placeholder all back without any manual step (evidence/test18-*). App Library background still white (blur,
  needs the GPU; unchanged, not related to the reset).
- Boot-time internet: `tools/surya-netboot-install.py` (run on the PC with the phone up) copies
  tools/surya-netboot.sh + suryanet to /var/root/bin and adds launchd job com.surya.netboot (RunAtLoad) to
  /System/Library/xpc/launchd.plist like surya-add-ssh.py did; keeps launchd.plist.before-netboot on the phone;
  `--remove` takes it out. The job retries route + suryanet for 5 min, log /var/root/netboot.log.
- Boot-time internet verified (test19/test20): /var/root/netboot.log `route + DNS set (try 1)` ~1 min after boot,
  default route via 192.168.7.1 on ue0, with nothing done by hand on the phone. The PC side still needs
  tools/sweet-usbnet.sh running (it sets 192.168.7.1 and marks the interface unmanaged for NetworkManager) and
  tools/surya-usb-internet.sh for forwarding/NAT. Mint's "Connection failed" pop-up = NetworkManager trying DHCP on
  the phone's interface before sweet-usbnet.sh claims it; harmless.
- A phone that restarts on its own shows the POCO logo and stays there (ABL boots the Android boot partition, which
  cannot start with userdata holding the iOS root): Power + Volume Down -> fastboot boot the shim image again.

### Safari white page (2026-11-01)
- Crash reports after a white Safari page: no JetsamEvent, no WebContent report -> WebKit helpers are neither
  memory-killed nor crashing; the earlier EXIT lines were SIGKILL (ns 2 code 9) from another process. iOS's own log
  of the current boot is not on disk yet (decoder sees only boot-time stamps; the evening boot is missing).
- Patch 0099 (`0099-surya-kill-sender-log.patch`): kernel logs every SIGKILL via kill(2) and every
  terminate_with_payload from another process: `KILL sender[pid] -> target[pid] via kill|terminate_with_payload
  ns N code 0x.. <reason string>` (max 300 lines/boot). Test: open Safari on a page, then
  `grep -a "^KILL" logs/testNN.txt | grep -i webkit`.
- Side findings: the phone's clock is set from the network now (crash reports dated 2026-11-01); new
  AegirPoster-…ips crash (astronomy wallpaper extension), not looked at yet.

### HakiOS ecosystem survey for the GPU (2026-11-01)
- hakios-xnu-kernel is now a framework: common kernel + loader + user space, per-device repos (`tools/hakios-device.py
  new <dev> --soc ... --fdt device-tree.dtb`), every phone driver a config option (`CONFIG_HAKIOS_*`), port order in
  docs/porting/index.md (CPU/thermal -> buttons/touch -> UFS -> ADRENO (needs fw-gpu/) -> ADSP/audio -> Wi-Fi -> rest).
  GPU = `drivers/gpu/hakios.adreno.c` + `hakios.gpu.cpp` (Adreno 642L); each driver's header says where its numbers
  come from.
- hakios-sm7325 = redwood's device repo (SC7280 family layer in soc/, Mu-Silicium UEFI port, firmware pull scripts).
  hakios-uefi = the Mu-Silicium based UEFI (patch + files). HakiOS boots via `fastboot boot` of UEFI + its EFI loader.
- **Mu-Silicium already has surya** (Platforms/Xiaomi/suryaPkg, Resources/DTBs/surya.dts) and sweet_k6a. So a HakiOS
  port to surya is possible in principle: a new SoC layer for SM7150 ("sdmmagpie"), then drivers one at a time. That
  would give HakiOS's whole stack (Mesa freedreno + EAGL, hakios-metal, Wi-Fi, audio) as the base instead of ios-sweet;
  the Adreno driver would still need the A618 (a6xx gen1, GMU with older HFI) adaptation, as in our G2+ plan.
- Mesa (gitlab.freedesktop.org/mesa/mesa): freedreno/turnip support the A618 (freedreno_devices.py has it); hakios-metal
  and HakiOS's Mesa build target one chip id and would need the A618 row.

### G2: CX power-on (patch 0100, boot-arg sweetgpu=2)
First write step. Register numbers/sequences from the open-source Qualcomm drivers for this clock
controller (Linux gpucc-sc7180.c - also serves the Adreno 618 - gcc-sm7150.c, gdsc.c, clk-rcg2.c),
checked against surya-dump/live.dts. CX side only; GX is left off (gpucc-sc7180 gives gx_gdsc
gdsc_gx_do_nothing_enable: the GMU owns GX, software must not collapse/enable it - that is a later step).
Steps, each read back and logged "SWEET GPU: ...", aborts if CX GDSC does not reach PWR_ON:
 1. Vote GPLL0 + GPLL0_DIV for the GPU: GCC 0x52004 |= BIT(15)|BIT(16).
 2. GPU-side GCC branches on (BIT(0)): cfg_ahb 0x71004, memnoc_gfx 0x7100c, snoc_dvm_gfx 0x71018.
 3. CX GDSC on (votable): clear SW_COLLAPSE (0x106c BIT(0)), poll PWR_ON (BIT(31)).
 4. GMU clock source to 200 MHz: CFG 0x1124 = 0x602 (src 6 = GPLL0_OUT_MAIN_DIV, hid_div 2 = /1.5),
    then CMD_UPDATE (0x1120 BIT(0)), poll until it clears.
 5. CX branches on (set BIT(0), poll BIT(31) clear): cxo_aon 0x1004, cxo 0x109c, cx_gmu 0x1098,
    cx_snoc_dvm 0x108c, crc_ahb 0x107c.
Nothing flashed; a reboot restores the boot loader's state. Test: boot sweetgpu=2, then
`grep -a "SWEET GPU" logs/testNN.txt`. Expect cx_gdscr -> PWR_ON, gmu rcg updated, branches "on".
Next (G3+): GPU SMMU context, then GMU firmware load + HFI (needs a618_gmu.bin), per the a6xx_gmu.c order.

### G3-G5 reference map (verified from surya-dump/live.dts + Linux a6xx_gmu.c / a6xx_catalog.c)
Prepared ahead of the G2 hardware result; the actual G3+ code waits until G2 is confirmed on the phone
(if a write hangs, the hypervisor is blocking it and the approach changes).

GMU (qcom,gmu@506a000):
  kgsl_gmu_reg   0x0506a000 size 0x31000
  kgsl_gmu_pdc_cfg 0x0b290000 size 0x10000   (SM7150-specific; SDM845 differs - do not copy Bergamota's)
  kgsl_gmu_pdc_seq 0x0b490000 size 0x10000
  RSCC = GMU + 0x23000 = 0x0508d000 (a6xx gen1 convention, confirm at G4)
  IRQs: SPI 304 hfi_irq, SPI 305 gmu_irq. GMU clock 200 MHz (dt gmu-freq 0xbebc200) = our G2 RCG target.

GPU SMMU (qcom,smmu-v2 @ 0x5040000, size 0x10000):
  context banks at +0x8000 (smmu-v2), 2 global interrupts, qcom,disable-atos, 3-level tables.
  Stream IDs (dt iommus = <&phandle 0x1cc SID>): gfx3d_user (CP) = 0, gfx3d_secure = 2,
  gmu_user = 4, gmu_kernel = 5. (Matches HakiOS redwood / Bergamota SID map.)

Zap shader: gpu_region@0x97715000 size 0x2000 (removed-dma-pool, no-map); TrustZone PAS id 13.

Firmware (a618 = a6xx gen1; Linux a6xx_catalog.c a618 entry):
  SQE (CP microcode): a630_sqe.fw   - generic, linux-firmware qcom/
  GMU:                a630_gmu.bin   - generic, linux-firmware qcom/
  zap:               a615_zap         - device-signed; ALREADY HAVE /home/claude/fw-surya/.../a615_zap.mbn
    (combined .mbn; Linux wants split a615_zap.mdt + .bNN - split with pil-squasher reverse, or read the
     .mbn directly in the loader). PAS id 13.
  Delivery to the kernel: an ADT /sweet-gpu node via tools/mkadt.py, or a file on the iOS root - decide at G4.

Order after G2: G3 GPU SMMU context (read-only dump first, then a context bank for the GMU SIDs 4/5);
G4 GMU firmware into its TCM + boot + HFI handshake; G5 GX rail via the GMU (a6xx_gmu_gfx_rail_on, OOB).

### White UI fix (no GPU): suryablur (2026-11-03)
The white App Library background, folders, dock and the blur behind an opening app are CoreAnimation
"materials" (blur) falling back to white with no GPU. iOS's accessibility settings replace those blurs
with solid fills the CPU draws. HakiOS does this in SpringBoard via libAccessibility setters
(inject_sb.c: boot-args ax_rt -> _AXSSetEnhanceBackgroundContrastEnabled, ax_rm -> _AXSSetReduceMotionEnabled).
We have no SpringBoard injection, so `tools/suryablur/` is a standalone tool (built on Linux like suryanet,
ad-hoc signed) that dlopens /usr/lib/libAccessibility.dylib and calls _AXSSetEnhanceBackgroundContrastEnabled
and _AXSSetReduceTransparencyEnabled. Test when back at PC:
  scp tools/suryablur/suryablur root@192.168.7.2:/var/root/bin/
  ssh root@192.168.7.2 '/var/root/bin/suryablur 1'      # then respring: kill SpringBoard (launchd restarts it)
Expect the white areas to become solid grey/tinted. `suryablur 0` reverts. Unknown until tested whether the
setters exist in this libAccessibility and whether it fixes Safari's white page too.

### Sensors on surya: behind the SLPI sensor DSP (not a simple I2C driver)
The IMU/ALS/proximity/SAR chips are NOT apps-CPU I2C devices in the kernel DT; they are owned by the SLPI/SSC
sensor DSP (live.dts: qcom,fastrpc-adsp-sensors-pdr, ssctl-instance-id) and configured by SSC JSONs. Chips
present (IMU is multi-sourced per unit): bmi160, bmi220, bmi26x, icm4x6xx, lsm6ds3c, lsm6dso; ALS/prox stk3a5x
(huaxing/tianma panel variants); SAR adux1050; plus mag cal. So sensor bring-up means either booting SLPI +
QMI/fastRPC (large, like the ADSP), or driving a chip directly over its I2C/SPI bus after taking it from the DSP
(need the schematic/downstream bus+addr). Parallels the audio ADSP: a big subsystem, not a quick driver. Parked.

### Audio next step - disassembly to run on the PC (dsc is in ~/dsc)
mediaserverd stopped at "data exchange blocks" (patch 0092). To build the stream + data-exchange-block the
IOAudio2 device must advertise, get the binary layout CoreAudio expects (we have the key names, not the structs):
  cd ~/tools/ipsw
  ./ipsw dyld a2s ~/dsc/dyld_shared_cache_arm64 0x1afb02064   # confirm "data exchange blocks" addr/image
  ./ipsw dyld disass ~/dsc/dyld_shared_cache_arm64 --image CoreAudio \
     --symbol '-[HALS_IOA2UCDevice ...]'   # the method reading "output streams"/"data exchange blocks"
  (list CoreAudio IOA2 symbols: ./ipsw dyld symaddr ~/dsc/dyld_shared_cache_arm64 --image CoreAudio | grep -i IOA2)
Then the stream/data-exchange-block code can be written against the real layout. Needs the PC (dsc).

### Bluetooth: WCN3990 over GENI HS-UART - groundwork (2026-11-03)
BT is the most tractable of the remaining hardware subsystems: self-contained (UART + firmware), no DSP,
and we ALREADY have a working GENI serial-engine driver (the GENI I2C in patches 0060/0063). A GENI UART
is the same SE block with a different protocol config + the S (secondary) channel for RX. Two real
blockers remain, both shared with other subsystems: powering the chip's rails (regulator/PMIC - see the
cross-cutting note below) and bridging QCA HCI to iOS's own BT transport (the Apple-specific hard part).

VERIFIED HARDWARE MAP (from surya-dump/live.dts):
  - bt_wcn3990 (compat "qca,wcn3990"): rails bt-vdd-io (1.70-1.90V), bt-vdd-core (1.245-1.35V),
    bt-vdd-pa (3.20-3.40V), bt-vdd-xtal (1.70-1.90V). No reset GPIO in the node - mainline wcn3990
    is enabled by its regulators, not a BT_EN gpio.
  - BT HCI UART: qcom,qup_uart@0x88c000 (compat "qcom,msm-geni-serial-hs"), reg 0x88c000 size 0x4000,
    status ok, on the QUPv3_0 wrapper @0x8c0000. Clocks (gcc, phandle 0x27): se-clk id 0x4a, m-ahb 0x67,
    s-ahb 0x68. IRQ GIC-SPI 604 (0x25c) + TLMM host-wake gpio 41 (0x29). wakeup-byte 0xfd. 4-wire
    (TX/RX/CTS/RTS) via pinctrl 0x178/0x179/0x17a. (The 2nd HS-UART @0x890000 is disabled = debug uart.)
  - BT-SCO audio is a separate SLIMbus path (btfmslim), NOT needed for HCI. WiFi shares the combo via
    icnss - separate bring-up, ignore for BT.

REGISTER MAP (GENI SE common block - verified, same as our GENI I2C driver patch 0060; UART-specific
offsets verified from mainline drivers/tty/serial/qcom_geni_serial.c):
  SE common: GENI_STATUS 0x040 (M_GENI_CMD_ACTIVE bit0), SER_M_CLK_CFG 0x048, FW_REVISION 0x068,
    CLK_SEL 0x07c, DMA_MODE_EN 0x258, M_CMD0 0x600, M_CMD_CTRL 0x604, M_IRQ_STATUS 0x610, M_IRQ_EN 0x614,
    M_IRQ_CLEAR 0x618, TX_FIFO 0x700, RX_FIFO 0x780, TX_FIFO_STATUS 0x800, RX_FIFO_STATUS 0x804.
    S (RX) channel, standard geni-se.h, to confirm against our tree when writing: S_CMD0 0x630,
    S_CMD_CTRL 0x634, S_IRQ_STATUS 0x640, S_IRQ_EN 0x644, S_IRQ_CLEAR 0x648.
  UART-specific (qcom_geni_serial.c): TX_TRANS_CFG 0x25c, TX_WORD_LEN 0x268, TX_STOP_BIT_LEN 0x26c,
    TX_TRANS_LEN 0x270, RX_TRANS_CFG 0x280, RX_WORD_LEN 0x28c, RX_STALE_CNT 0x294, TX_PARITY_CFG 0x2a4,
    RX_PARITY_CFG 0x2a8. M opcode UART_START_TX=1; S opcode UART_START_READ=1.

STAGED PLAN (mirrors GPU/camera; one verifiable step at a time):
  - B1 (read-only, safe now): map SE 0x88c000, read GENI_STATUS + FW_REVISION, and the gcc SE-clk CBCR,
    to see whether the UART is clocked at boot. Same shape as GPU G1 / camera C1. Writeable from here.
  - B2: enable se-clk/m-ahb/s-ahb, configure the SE for UART (FIFO mode, 115200 8N1), and validate the
    driver with GENI internal loopback (no chip needed) - TX a few bytes, read them back on RX.
  - B3: power the WCN3990 rails (BLOCKER: regulator/PMIC control), then over the UART run the QCA EDL
    sequence: read chip version (vendor cmd) and confirm WCN3990. Set the operating baud.
  - B4: download rampatch crbtfw*.tlv + nvm crnv*.bin via the QCA TLV protocol, HCI reset. Firmware
    blobs are NOT in our dump - pull from a surya vendor image.
  - B5: bridge the QCA HCI stream to iOS's BT transport (bluetoothd expects its own transport; cf.
    Bergamota BT_IOS_TRANSPORT notes; HakiOS lists BT as not-working/help-wanted). The hard part.
BLOCKED-ON / TO FETCH: QCA firmware (crbtfw*.tlv, crnv*.bin) from a surya vendor image.
Sources: surya-dump/live.dts; GENI SE regs from our patch 0060; qcom_geni_serial.c (grok.openbmc mirror).

### Cross-cutting blocker: regulator / PMIC control (camera C2b, Bluetooth B3, audio)
Several subsystems stall at the same place - turning on a power rail. GOOD NEWS: we already have a general
SPMI read/write to any APPS-owned PMIC peripheral (sweet_spmi.c, patch 0083: sweet_spmi_init/read/write),
and the camera/BT rails are plain PMIC LDOs on the SPMI bus - so we may be able to force a rail on directly
over SPMI (write ENABLE +0x46 bit0x80, like SweetBacklight enables WLED) instead of building a full RPMh
stack. The catch: these LDOs are modeled as RPMh-managed (qcom,rpmh-vrm-regulator), so a direct SPMI write
only sticks if the LDO's SPMI peripheral is APPS-owned (not AOP/RPMh-owned); sweet_spmi_write already checks
that and refuses otherwise. R1 (below) answers it.

Verified rail -> LDO -> SID map (surya-dump/live.dts; SIDs pm6150=0, pm6150l=4, pm8009=0xa, all on
qcom,spmi@c440000). pmic5 LDO SPMI peripheral base = 0x4000 + 0x100*(n-1). Common LDO regs (Linux
qcom_spmi-regulator.c): TYPE +0x04 (0x04=LDO, 0x21=ULT_LDO), VOLTAGE_RANGE +0x40, VOLTAGE_SET +0x41,
ENABLE +0x46 (bit0x80 = on):
  cam_vio     = pm6150_l13  (sid 0, base 0x4c00)        cam_vana = pm8009_l6  (sid 0xa, base 0x4500)
  bt_vdd_io   = pm6150_l10  (sid 0, base 0x4900)        bt_vdd_core = pm6150l_l2  (sid 4, base 0x4100)
  bt_vdd_pa   = pm6150l_l10 (sid 4, base 0x4900)        bt_vdd_xtal = pm6150l_l1  (sid 4, base 0x4000)
  (cam_vdig = phandles 0x507/0x508, LDO name not resolved in DT - identify before C2b.)

STAGED PLAN:
  - R1 (WRITTEN, patch 0103, boot-arg sweetreg=1): read-only. For each rail's LDO, sweet_spmi_read TYPE,
    ENABLE, VRANGE, VSET and print. Self-validating (TYPE=0x04/0x21 confirms SID+base). Tells us which
    rails the boot loader already left on, and that the peripherals are reachable. Zero risk. Not yet built.
  - R2 (next, after R1 result): sweet_spmi_write ENABLE|0x80 (and VSET if needed) to turn one rail on; the
    write self-reports if the APID is not APPS-owned (then we need the RPMh path instead). Add the target
    LDO addrs to sp_write_allowed() in sweet_spmi.c first.
  - If direct SPMI is refused (AOP-owned): build a minimal RPMh path - apps_rsc (DT label apps_rsc, line
    ~3969/6821) TCS registers + cmd-db@c3f000c resource lookup (resource names e.g. "ldoa13") to send a
    VRM enable command. Bigger; only if R2 shows we must.
Once a rail can be turned on, camera C2b (sensor chip-id) and BT B3 (power WCN3990) both unlock.

### PC test results 2026-11-03 (read via the persistent log ring, patch 0047)
USB live-log never worked on the owner's PC (our CDC-ECM gadget would not enumerate on USB-2 or USB-3;
only the bootloader's 18d1:d00d shows, no cdc_ether). The GitHub macOS runners were also capacity-jammed
("job was not acquired by Runner of type hosted"), so the sweetshow build (0104) could not build. WORKAROUND
THAT WORKED and is now the reliable capture method on this PC: boot the already-green morning kernel
(run 41599610410, patches through 0103) in variant 5 with the probe boot-args, let it reach the lock screen
(so the ring flushes), then read the kernel console ring from userdata via recovery+adb
(fastboot boot recovery/recovery.img; tools/sweet-log-pull.sh OUT.txt). USB logging is parked.
RESULTS:
  - C1 (camera, sweetcam=1): titan_top_gdsc 0xc1c4 = 0x0022f001 -> OFF (sw_collapse=1). cam_cc_pll0 and ALL
    the cci/mclk CBCR/RCG registers read 0x00000000 -> the camera clock sub-block is unpowered at boot. (The
    "(on)" the probe printed for the 0x0 CBCRs is misleading: 0x0 = block off, not enabled.) So the camera is
    fully powered down at boot; C2a (power titan GDSC + cci clock) is required before any CCI use. C1 confirms
    the probe + register map are correct and the log-ring capture works.
  - R1 (regulators, sweetreg=1): EVERY rail (cam_vio pm6150_l13, cam_vana pm8009_l6, bt_io pm6150_l10,
    bt_core pm6150l_l2, bt_pa pm6150l_l10, bt_xtal pm6150l_l1) returned "no SPMI response" - sweet_spmi_read
    failed for all (init succeeded; the reads did not). Backlight WLED (pm6150l SID5) works over the same
    sweet_spmi, so SPMI itself is up. Likely causes, to investigate: (a) sweet_spmi_read may need the OBS /
    direct path rather than the APID/channel path for peripherals APPS does not "own"; (b) the LDO peripheral
    base (0x4000+0x100*(n-1)) or SID may be wrong; (c) the LDOs are RPMh/AOP-owned and not APPS-accessible at
    all - which would mean the direct-SPMI rail-enable shortcut is out and the RPMh path is required.
    ROOT CAUSE FOUND (not hardware): sweet_spmi_read (patch 0083) has an allowlist permitting only battery +
    WLED reads; the LDO reads were rejected at the guard before touching hardware. FIXED in patch 0106 - the
    guard now also allows the LDO range (periph 0x40-0x5f) on sid 0/4/0xa. The read path needs only a valid
    APID (no ownership gate), so if the LDOs have APIDs, R1 will now report their real enable/voltage state,
    keeping the direct-SPMI rail-enable approach alive. Re-run R1 after a build.
  - G2 (GPU, sweetgpu=2): SUCCESS, hardware-verified. At boot the GPU CX + GX GDSCs are collapsed
    (0x00222001), gcc gpu AHB on but memnoc/snoc_dvm off, gpll0 not voted for the GPU. G2 voted gpll0
    (0x01241d7b -> 0x01259d7b), enabled the gcc memnoc/snoc_dvm branches, POWERED THE CX GDSC
    (0x00222001 -> 0xf8222000, bit31 PWR_ON), set + updated the GMU clock RCG (cfg 0x602, cmd updated), and
    brought the CX branches on (cxo, cx_gmu 0x80004220 -> 0x00004221, cx_snoc_dvm, crc_ahb). GX left off (GMU
    owns it), as intended. => the Adreno 618 CX domain is powered and the GMU rail is clocked - the first GPU
    power milestone, done on real hardware. Next GPU step: G3/G4 = load the GMU firmware + HFI handshake, then
    the SMMU, then GX, then the IOKit/Metal provider. (Minor: G1 speed-bin decode printed 167 - the qfprom
    0x41a0 mask/shift is wrong; cosmetic. Raw fuse 0x14e68410.)
TESTED 2026-11-05 (log ring, build 42067534837):
  - G3 (sweetgpu=3): SUCCESS. GPU SMMU @0x5040000 after G2: sCR0=0x00200626 ID0=0x48016605 ID1=0x20008005
    ID2=0x00007511 ID7=0 sGFSR=0 (no fault). Non-zero/valid IDs => the GPU SMMU is clocked and alive once CX
    is powered. GPU bus confirmed; G4 prerequisite met.
  - C2a (sweetcam=2): PARTIAL. titan_top_gdsc 0x0022f001 -> 0xf822f000 (PWR_ON) - we CAN power the camera
    titan domain (same as GPU CX). BUT cam_cc_cci_0_clk CBCR stayed 0x00000000 after writing BIT(0), and cci0
    HW_VERSION read 0x0 before+after reset => the CCI clock did NOT start, so the CCI block is unclocked. Root
    cause: the CCI RCG (cci_0_clk_src) is unconfigured (reads 0), so enabling the branch does nothing. NEXT
    (C2b-pre): configure cci_0_clk_src RCG (src+div, 37.5 MHz, CMD_UPDATE) like G2 did for the GMU RCG, then
    enable the branch, then HW_VERSION should be non-zero. (camcc clock CBCRs read 0 until the RCG/camcc top
    is up - the titan GDSC register is separately accessible, which is why we could power it.)
  - R1 (sweetreg=1, with the 0106 allowlist fix): STILL "no SPMI response" for all 6 rails. The guard fix is
    in the build, so the failure is now downstream - sp_find_apid returns no APID for these LDO PPIDs. Battery
    (sid0 0x1x) and WLED (sid5 0xdx) DO work over the same path, so APPS has APIDs for those but NOT for the
    LDO peripherals => the camera/BT LDOs are almost certainly RPMh/AOP-owned, not in the APPS SPMI arbiter
    map. CONCLUSION (to confirm with a 1-shot diagnostic that logs the exact failure point + dumps the APPS
    APID table): direct-SPMI rail-enable is likely OUT; powering cam/BT rails needs the RPMh path (RSC/TCS +
    cmd-db). IMPORTANT: the GPU track does NOT need these rails (GMU runs on the CX GDSC we already power), so
    GPU G4 can proceed independently.
### G4a result (2026-11-05, log ring): GMU core block ALIVE
sweetgpu=4 after G2/G3. GMU @0x506a000 (offsets word*4, from HakiOS - CORRECT for SM7150):
  cm3_sysreset=0x1 (core held in reset, expected - nothing booted it), cm3_boot_config=0, cm3_fw_init_result=0
  (target 0xbabeface), cm3_cfg=0x52, hfi_ctrl_status/version=0, general_7=0, rpmh_power_state=0xf,
  sptprac_pwr_clk=0xd4 (GX core unpowered/unclocked, expected), ao_cx_busy=0x30000000, rscc_ctrl_ack=0,
  ahb_fence=0. Sane/varied => GMU register block answers at our offsets. Whole GPU chain verified on HW:
  power(G2) -> bus/SMMU(G3) -> GMU regs(G4a). Ready for G4b-d: load a630_gmu.bin + RSCC wake + boot -> 0xbabeface.
FIRMWARE DELIVERY for G4b: a630_gmu.bin (32K, have it in research/fw/) must reach the kernel - deliver as an
  ADT blob like TouchFW (see mkpayload.py blobs + how the touch driver reads TouchFW), and SweetGPU reads it
  from the ADT, then copies it word-by-word into GMU_ITCM (word 0x0c00). HakiOS hakios.adreno.c has the full
  load + RSCC-wake + CM3-boot sequence to mirror.

### G4b result (2026-11-05, log ring): GMU firmware LOADED + verified
sweetgpu=5. a630_gmu.bin delivered as the GmuFW ADT blob (surya-test4.sh --blob; needs `git pull` on the PC
so the local script has it). "G4b load GMU firmware pa=0x102504000 size=0x8000 (legacy flat -> TCM); wrote
8192 words to the TCM; read-back mismatches=0" => the 32K firmware is in the GMU ITCM+DTCM window, verified
word-for-word. firmware versions read 0 (that DTCM version slot is an a650-block-format thing; the a630 flat
image doesn't use it - cosmetic; mismatches=0 is the real proof). Core still held in reset. a630_gmu.bin is
CONFIRMED the legacy flat format (not a650 blocks). NEXT: G4c = release reset + RSCC wake + RPMH + poll
cm3_fw_init_result for 0xbabeface (the GMU firmware booting). Build from HakiOS hakios.adreno.c step 15
(start the GMU) + the RSCC wake (~line 1930). This is the riskiest write step (can hang) - mirror carefully.

### G4c result (2026-11-05, log ring): *** GMU FIRMWARE RUNNING (0xbabeface) *** MILESTONE
sweetgpu=6, patch 0109. The minimal boot WORKED on the first hardware run and did NOT hang - the phone
reached the iOS lock screen. Log ring (flush #21, 289620 bytes):
  "G4c rscc_control_ack=0x00000000 / G4c cm3_fw_init_result=0xbabeface /
   G4c post gmu2host_intr=0 ao_host_int=0 hfi_ctrl=0 sptprac_pwr_clk=0xd4 /
   G4c *** THE GMU FIRMWARE IS RUNNING (0xbabeface) *** GPU microcontroller is alive!"
=> The Adreno 618 GMU (Cortex-M3) booted its firmware on bare XNU. Full chain now verified end-to-end on
HW: G2 CX power -> G3 SMMU alive -> G4a GMU regs -> G4b fw load (mismatches=0) -> G4c CM3 boot (0xbabeface).
Matches the point HakiOS reached on SM7325, independently reproduced on SM7150/surya. The minimal recipe was
enough (no HFI queue, no PDC/RSCC ucode, no GMU SMMU) - FW_INIT fires before HFI, as the mainline comment says.
NOTE rscc_control_ack read 0 (surya has no separate RSCC mapping; the wake still took - fw_init proves it).
HONEST SCOPE: this is the *Qualcomm* GPU bring-up. It does NOT give iOS Metal - AGXAccelerator is Apple-GPU
only, so the app blocker "GPU=AGXAccelerator->none" is untouched by this. Value: a real, verified Adreno GMU
bring-up on XNU; a foundation for Mesa/GLES later (HakiOS's path) rather than Metal.

### LOG-RING PULL GOTCHA (2026-11-05): `adb exec-out` can return 0 bytes
sweet-log-pull.sh uses `adb exec-out "dd ..."`. On this recovery/adbd it returned 0 bytes (blockdev size OK,
root OK, a direct `dd count=1` read OK - so NOT perms/empty ring). Workaround that always works: dd to a file
on the device then `adb pull` (binary-safe):
  adb shell "dd if=/dev/block/sda16 bs=4096 skip=$SKIP count=1025 of=/tmp/ring.bin 2>/dev/null"
  adb pull /tmp/ring.bin OUT.bin ; python3 tools/sweet-log.py OUT.bin OUT.txt
(SKIP = partition_blocks - 1025.) TODO: make sweet-log-pull.sh fall back to this when exec-out yields 0.

### G4d-a built (2026-11-05): read-only GMU SMMU context-bank probe (patch 0110, sweetgpu>=7)
Before touching any TTBR (G4d-b, the part that can fault), first LEARN the SMMU layout. sweet_gpu_g4d_smmu_probe()
reads (only) the GPU SMMU (0x5040000): decodes geometry from ID1 (pgshift/numpage/num_cb/num_smr), dumps the
stream-match table (SMR/S2CR: which stream ID -> which context bank) and every context bank's CBAR + SCTLR/TTBR0/
TCR/FSR. GOAL: find whether a CB is already enabled (SCTLR M=1) with a non-zero TTBR0 (= ABL already set the GMU
context up for us) and which CB index the GMU uses. Reconstructed the applied SweetGPU.cpp by replaying patches
0095..0109 (base index matched 0c678fc exactly => exact), standalone clang -Wformat clean, git apply --check clean.
Expected from G3's IDs (ID1=0x20008005): pgshift=12, numpage=8, GR1 @ +0x1000, CB regs @ +0x8000, num_cb=5,
num_smr=5. PENDING HW TEST: build sweetgpu=7, boot variant 5, pull ring, read the "G4d-a cb[n]" lines.
NEXT after the probe tells us the layout: G4d-b (set up/confirm the GMU context bank + map a DMA buffer), then
G4d-c (HFI queue table + HFI handshake).

### G4d-a result #1 (2026-11-06, patch 0110): HANG on first SMR read -> found the missing SMMU clock vote
sweetgpu=7 re-ran the whole chain; G4c re-hit 0xbabeface (GMU boot reproducible). G4d-a printed its header +
"geom pgshift=12 numpage=8 gr1=0x1000 cb_base=0x8000 num_cb=5 num_smr=5 scr0=0x00200626" (EXACTLY the predicted
layout) then execution vanished - no smr[]/cb[]/done lines, boot continued straight into iOS userland (SiriTTS
crashes, tether route, lock screen). Since the "done" printf never fired yet the phone booted, the probe HUNG on
the first stream-match read (GR0+0x800) on one core; cpus=6 so the others booted on. Diagnosis via HakiOS
hakios.adreno.c: (1) the SMMU stream table + context-bank register pages are DARK until the SMMU clock is voted
on - GPUCC gpu_cc_hlos1_vote_gpu_smmu_clk @ 0x5000 (gpucc-sc7180.c). Our G2 never voted it; only the always-on
ID block 0x0-0x48 answers (why G3 worked, 0110 hung). (2) Those regs are the hypervisor's emulation, which only
handles the plain "ldr w,[x]" load form (HakiOS header note: a store of the zero reg "goes horribly wrong"); a
compiler-chosen addressing mode can hang. HakiOS smmu reads use explicit inline-asm ldr. CONFIRMED from HakiOS:
GPU SMMU = qcom,qsmmu-v500 (MMU-500) with qcom,skip-init; streams: 0 GPU, 1 lp-twin, 2 secure, 5 GMU.

### G4d-a result #2 DONE (2026-11-06, patch 0111, sweetgpu=7, CI run 42270350007): FIX WORKED, full dump
Both 0110 bugs gone. branch "smmu vote 0x0 -> 0x1 (on)" landed; every SMMU reg read back via smmu_rd() asm with
NO hang. Full probe completed. FINDINGS (facts):
  - geom pgshift=12 numpage=8 gr1=0x1000 cb_base=0x8000 num_cb=5 num_smr=5 scr0=0x00200626
  - ALL 5 SMRs blank: valid=0 id=0x0000 mask=0.
  - ALL 5 S2CRs at reset: s2cr=0x000200ff => type=2 (FAULT, not bypass) cbndx=255.
  - ALL 5 CBs empty: cbar=0 sctlr=0 (M=0, translation off) ttbr0=0 tcr=0 fsr=0.
INTERPRETATION (fact): ABL did NOT configure the GPU SMMU - it is in pure reset (matches qcom,skip-init). There
is NO pre-existing GMU context to reuse; the whole table is ours to set up. The GMU still booted at G4c because
it ran from on-chip TCM and issued no bus DMA; the SMMU only matters once HFI shared-memory starts.
CONSEQUENCE: G4d-b must own the SMMU setup end to end (context bank + page table + HFI buffer mapping), there is
nothing to piggyback on.

### G4d-b built (2026-11-06, patch 0112, sweetgpu>=8): build the GMU's SMMU context + map HFI buffers
Since G4d-a proved the SMMU is blank and ours to set up, G4d-b (sweet_gpu_g4d_setup) builds the GMU a real
translation context. New: smmu_wr() (asm `str w,[x]` noinline, the hypervisor-safe store matching smmu_rd);
to_memory() (dc civac + dsb, tables/buffers must reach DRAM, not sit in CPU cache); externs kvtophys,
ml_io_map_wcomb; includes mach/vm_param.h + vm/vm_kern.h (kmem_alloc/kernel_map/KMA_*). What it does:
  - votes SMMU clock, maps SMMU; geometry from ID1 (pgshift/numpage -> gr1=s+0x1000, cb1=s+0x9000).
  - kmem_alloc 1 CPU page for 3 4K page tables (L1@+0,L2@+0x1000,L3@+0x2000) + 7 4K GMU buffer pages, zeroed.
    SMMU granule is 4K (dt qcom,use-3-lvl-tables) even though this kernel's CPU PAGE_SIZE is 16K.
  - maps mainline a6xx_gmu iova layout: 0x60000000 (2 dummy) + 0x60002000 (16K log) + 0x60006000 (1 HFI page).
    All 7 iovas share L1[1] and L2[0], so it is ONE L3 table, entries L3[0..6]. ttbr0=phys(L1)|(ctx<<48).
  - programs context bank 1 (arm-smmu.c order: sctlr=0, cba2r VA64, cbar stage1, tcr2, tcr 39-bit, ttbr0,
    mair0, fsr clear, tlbiasid, tlbsync+poll, sctlr ON) then S2CR(match1)=ctx, SMR(match1)=valid|mask0x400|
    stream5. All writes via smmu_wr; each read back. Checks FSR for a fault.
  - EXPECT: readback smr/s2cr/cbar/sctlr(M=1)/ttbr0 all match => "GMU SMMU CONTEXT IS LIVE"; fsr=0. If the
    hypervisor restricts context1/stream5 the readback mismatches (ok=false) - informative, recoverable.
Reconstructed on recon (blob chain: 0111 new 96483bb == 0112 old, applies in sequence). aarch64 cross-compile
of the new block clean (asm str/ldr/dc civac + C++ syntax OK). Committed + pushed; CI pending.
TEST: build sweetgpu=8, boot variant 5 to lock screen, pull ring, grep -aE "G4d-b".
NEXT if live: G4d-c - fill the HFI table/queues in the 0x60006000 buffer, write HFI_QTBL_ADDR/INFO + CHIP,
CTRL_INIT=1, poll HFI_CTRL_STATUS. If the context is rejected: try context 0/other match entries, or the
secure path. NOTE on ordering: G4c already booted the GMU (babeface) before this runs; HakiOS sets the context
up BEFORE firmware boot. If the GMU ignores an after-the-fact context at G4d-c, reorder so G4d-b runs pre-boot.

### G4d-b result (2026-11-06, patch 0112, sweetgpu=8, CI 42288774529): context programmed, SMR refused
NO HANG - all SMMU writes went through the smmu_wr asm-str path. Readback:
  - cbar=0x1f300 (wrote 0x1f300) OK; sctlr=0x1027 M=1 (wrote 0x1027) OK; ttbr0=0x1000104050000 OK;
    s2cr=0x00000001 (translate->ctx1) OK.  == the whole context bank + S2CR took ==
  - smr=0x00000000 (wrote 0x84000005 = valid|mask0x400|sid5) REFUSED - reads back 0. fsr=0x400 (a status
    bit, not in the fault mask; no real fault fired).
ROOT CAUSE (from the device trees): surya's GPU SMMU is a DEDICATED qcom,smmu-v2 (live.dts arm,smmu-kgsl@
5040000, phandle 0x1cc, NO qcom,skip-init, qcom,hyp_secure_alloc) - NOT the apps qsmmu-v500. Mainline
sm7150.dtsi: adreno_smmu has #iommu-cells=<1> (SID only, no mask); gpu iommus=<&adreno_smmu 0 0x0>,
**gmu iommus=<&adreno_smmu 5>** => GMU is SID 5, MASK 0 (exact match). HakiOS's mask 0x400 is SM7325's
2-cell qsmmu-v500 binding. Writing an unused mask bit (0x400) made this SMMU drop the whole SMR write.
FIX = patch 0113 (sweetgpu=8): GMU_SMMU_MASK 0x400 -> 0x0, so SMR = valid|sid5 = 0x80000005. One value,
DT-grounded. If mask 0 STILL reads back 0, the SMR is TZ-owned after all and we go secure (SCM) or find
which SMR slot TZ reserved; but no-skip-init + kgsl-manages-it strongly implies HLOS may write it.
EXPECT next: readback smr=0x80000005, "*** GMU SMMU CONTEXT IS LIVE ***".

### G4d-b LIVE (2026-11-06, patch 0113, sweetgpu=8, CI 42294123985): *** GMU SMMU CONTEXT IS LIVE ***
Mask-0 fix worked. Readback: smr=0x80000005 (valid|sid5, mask0 - TOOK), s2cr=0x1 (translate->ctx1),
cbar=0x1f300, sctlr=0x1027 M=1, ttbr0=0x1000104028000. No hang, no fault. The GMU now has a working
stage-1 translation context backed by our 3-level page tables, with the dummy/log/HFI buffers mapped at
0x60000000/0x60002000/0x60006000. fsr=0x400 persists but is a benign status bit (not in the fault mask;
context works). CONFIRMED: surya's GPU SMMU (qcom,smmu-v2, no skip-init) IS HLOS-writable incl. the SMR -
no secure path needed. This is the foundation HFI needs.
NOTE for G4d-c: G4d-b runs AFTER G4c (GMU already booted at babeface) and the context still programs fine;
but the GMU booted WITHOUT this context, so verify whether HFI works with an after-the-fact context or
whether the whole thing must be set up pre-boot (reorder G4d-b before G4c). fsr=0x400: decode before HFI
(bit10) in case it means something once the GMU DMAs.

### G4d-c built (2026-11-06, patch 0114, sweetgpu=9): context + HFI table + CONFIGURED boot
KEY INSIGHT: the HFI/log registers must be set BEFORE the core leaves reset (the fw latches QTBL_ADDR at
init) - so G4d-c isn't an append to G4c; it TAKES the boot. At sweetgpu>=9, G4c (minimal boot) is GATED OFF
(enabled<9) so the core stays in reset from G4b, and sweet_gpu_g4d_hfi() runs instead. Refactored the G4d-b
body into gmu_build_context(&buffers) (shared by G4d-b and G4d-c). G4d-b setup now maps 10 pages (was 7):
2 dummy + 4 log (0x60002000) + 4 HFI (0x60006000, 16K - the 3 queues need it). sweet_gpu_g4d_hfi():
  1. verify core in reset; gmu_build_context() -> context live + buffers.
  2. lay hfi_table in the HFI region (kernel VA, to_memory flush): words, first_queue=6, queue_words,
     queues=active=3; 3 queue descriptors {status=1, start=iova+HFI_QUEUE_AT(i), type=i|prio<<8, words=1024},
     prio {10,10,40}.
  3. wake RPMh; full register config INCLUDING HFI_QTBL_ADDR=0x60006000, QTBL_INFO=1, HFI_SFR_ADDR=GMU_CHIP,
     PWR_COL_CP_MSG=log iova|(pages-1); all while core in reset.
  4. release CM3, poll fw_init_result; read HFI_CTRL_STATUS / HFI_VERSION_INFO / GMU2HOST_INTR.
NOT yet written: HFI_CTRL_INIT + the actual message send (that's G4d-d). SUCCESS = babeface WITH HFI
configured + hfi_version non-zero / ctrl_status meaningful. aarch64 cross-compile clean; blob chain
352fc58 (=0113) -> applies in sequence. Committed+pushed, CI pending.
TEST: build sweetgpu=9, boot variant 5 to lock screen, pull ring, grep -aE "G4d-c|G4d-ctx".
If the GMU does NOT reach babeface with HFI configured (but did at G4c minimal): a config value or the
HFI table layout is off; compare register-by-register with the working G4c path + HakiOS. The fsr=0x400
on the context is still unexplained (benign so far); watch it once the GMU DMAs the HFI table.

### G4d-c LIVE (2026-11-06, patch 0114, sweetgpu=9, CI 42298084728): *** GMU BOOTED WITH HFI CONFIGURED ***
Reproducible from the dump: smr=0x80000005 (ctx re-live), hfi table @ 0x60006000 with 3 queues
(q0=0x60006350 q1=0x60007350 q2=0x60008350), **cm3_fw_init_result=0xbabeface** AFTER releasing the core
with HFI/log/SFR all pre-configured. The firmware accepted every pre-boot HFI value we wrote - it did
not fail init, did not reject the table address. hfi_ctrl_status=0 and hfi_version=0 are EXPECTED here:
the GMU only populates those after we write HFI_CTRL_INIT=1 and it processes the table. gmu2host_intr=0
confirms no message yet from GMU. Observation (minor): rscc_control_ack=0 (same as G4c minimal boot); the
firmware boots anyway on this SoC - mark for later, not a blocker.

### G4d-d result (2026-11-07 00:15, patch 0115, sweetgpu=10): CTRL_INIT accepted, handshake INCOMPLETE
HFI_CTRL_STATUS 0x0 -> **0x000000fe** after writing CTRL_INIT=1. Firmware DID respond (status changed),
but bit 0 (INIT_COMPLETE) is NOT set. hfi_version=0, gmu2host_intr=0, fw still babeface (healthy).
INTERPRETATION (most likely, matching vendor kgsl a6xx_hfi.c): CTRL_INIT=1 only ARMS HFI processing;
the firmware then waits for a GMU_INIT packet on q0 (host->gmu) + a HOST2GMU_INTR_SET ring, and only
after a valid message exchange sets bit 0 and acks on q1. 0xFE would then mean "armed, waiting for
first message". Two weaker hypotheses: queue layout off (mesa uses page-aligned queues at 0x1000/0x2000
/0x3000; we used the HakiOS compact layout at 0x350/0x1350/0x2350), or 0xFE is an error marker from
firmware init. Strongest next test: send the GMU_INIT message (which falsifies hyp.1 immediately if it
succeeds).

### G4d-e result #1 (2026-11-07 00:35, patch 0116, sweetgpu=11): GMU firmware CM3_FAULT
intr_info=0x00800000 = **bit 23 = CM3_FAULT** (A6XX_GMU_GMU2HOST_INTR_INFO_CM3_FAULT). The GMU firmware
RECEIVED our ring and ran our-way through its HFI handler, then took a Cortex-M3 exception. CTRL_STATUS
0xfe unchanged, q1_write=0, q1_read=0, hfi_version=0. The packet we wrote was well-formed (hdr=0x00000501
id 0x01, size 5, type CMD, payload all zero = cold boot). So the firmware is crashing on OUR table or
queue layout, not on silence.
Three hypotheses (ranked):
 1. Queue layout - we used HakiOS "compact" (q0 at HFI+0x350 etc). Mesa/vendor kgsl use PAGE-ALIGNED
    (q0 at HFI+0x1000, q1 at +0x2000, q2 at +0x3000). a618 is a6xx-gen1 (older than HakiOS's a660), may
    insist on page alignment. ONE-DEFINE CHANGE - try first.
 2. RSCC vote incomplete - G4c saw rscc_control_ack=0 (should be 2). GMU booted anyway but HFI init may
    need to vote and fault on failure. Bigger patch (need to map surya RSCC + vote-sequence setup).
 3. Missing power config (PWR_COL_INTER_FRAME_HYST, SPTPRAC_HYST) mesa writes before HFI start. Less
    likely to fault specifically.
### G4d-e result #2 (2026-11-08 15:40, patch 0117, sweetgpu=11): page-aligned queues took, SAME fault
Queue addresses now page-aligned exactly as expected (q0=0x60007000 q1=0x60008000 q2=0x60009000). But:
CTRL_STATUS still 0xfe, intr_info still 0x00800000 (CM3_FAULT bit 23), SMMU FSR unchanged 0x400 (= same
pre-boot status bit, NOT a fault; FAR=0, FSYNR0=0). So the firmware crashes BEFORE DMAing our message
via SMMU - layout was not the issue. Diagnostic FSR re-read worked as designed; cleanly rules out SMMU.
ROOT CAUSE (strong, from HakiOS hfi_send): HFI messages must be PADDED TO 4-DWORD (16-byte) SLOT
BOUNDARIES with 0xfafafafa fillers, and queue->write must advance by the padded length. We wrote 5
dwords for GMU_INIT and advanced write by 5. Firmware parses the queue in 16-byte slots: dword 5 is
read as the next message header, dword 5 is 0 (buffer zeroed) => id=0 size=0 => CM3 jumps/faults.
Matches the symptom exactly (CM3_FAULT, no SMMU activity).
### G4d-e result #3 (2026-11-08 16:00, patch 0118, sweetgpu=11): padding did not help - IDENTICAL fault
Padded message to 8 dwords (5 real + 3 0xfafafafa), advanced write by 8, hdr seq=1 (hdr=0x00100501).
Firmware STILL faulted identically: CM3_FAULT bit 23, CTRL_STATUS 0xfe stuck, no SMMU activity, q1
empty. So HFI message format is not what crashes the firmware - the fault is upstream of our content.
PATTERN OBSERVED across 0116/0117/0118: CTRL_STATUS=0xfe is a STABLE firmware error code set during
CTRL_INIT=1 processing, NOT a "waiting for message" state. Firmware does not recover from it. Our ring
on top of this half-initialized state is what triggers the CM3 exception.
KEY INSIGHT: HakiOS NEVER writes HFI_CTRL_INIT=1 - their firmware auto-completes HFI post-babeface
once pre-conditions (RSCC?) are met. So: (a) CTRL_INIT=1 is probably what pokes the firmware into
0xfe, and (b) the real blocker is a missing pre-condition the firmware is waiting for.

### G4d-f result (2026-11-08 16:40, patch 0119, sweetgpu=12): CTRL_STATUS 0 without CTRL_INIT, still CM3_FAULT
sweetgpu=12 (skip CTRL_INIT + HFI_TEST): hfi_status=0x00000000 (not 0xfe - confirms CTRL_INIT is what
sets 0xfe), but intr_info=0x00800000 STILL CM3_FAULT on first ring. Firmware crashes on ANY host
message regardless of CTRL_INIT state - the problem is missing pre-conditions, not CTRL_INIT specifically.
Sweetgpu=13 was going to be identical; skipped it.
CONCLUSION: the firmware needs a pre-init step we never did. HakiOS step_gmu_queues reveals what it is.

### G4d-g result #1 (2026-11-08 17:00, patch 0120, sweetgpu=14): PDC enable took but did NOT help
PDC readback: before enable=0x00000000, after enable=0x80000001 - our writes landed. BUT:
CTRL_STATUS still 0xfe after CTRL_INIT=1, CM3_FAULT on GMU_INIT send, no SMMU activity. Identical
to 0117/0118/0119. So PDC enable alone is not the missing piece.
INTERPRETATION: AOP did NOT pre-program the PDC sequence RAM (PDC_ENABLE=0 at start strongly suggests
the GPU PDC was in a pre-init state when our shim took over). OR the sequence IS there but the GMU
firmware also needs the RSCC seq program analog that we skipped. Next diagnostic: dump the PDC_SEQ
contents to see which case we are in.

### G4d-g result #2 (2026-11-08 17:18, patch 0121, sweetgpu=14): KERNEL PANIC on PDC_SEQ read
Reading gmu_pdc_seq (0xb490000) from the shim panics the kernel: Data abort, ESR=0x96000010 (translation
fault level 0), FAR=0xffffffe100a398060 (in the ml_io_mapped range). Panic subtitle "handshake structure
not initialized". Hypervisor almost certainly traps reads to PDC_SEQ offsets, deadlocks, and the recovery
path kernel-faults. This is actually INFORMATIVE: PDC_SEQ is behind a tighter hypervisor guard than
plain GMU registers. Writes may still land.

### G4d-h result (2026-11-08 17:40, patch 0122, sweetgpu=15): seq write landed cleanly, SAME 0xfe wall
PDC enable before=0 -> after=0x80000001 (took), PDC seq write prints cleanly (no panic -> writes to
PDC_SEQ DO go through, unlike reads which trap+panic). Then: CTRL_STATUS=0xfe, intr_info=0x00800000
(CM3_FAULT), no q1 answer. Same signature as all post-0120 attempts.
CONCLUSION: the HakiOS SM7325 5-word program is NOT what the a618 firmware is waiting for. We have
now fully characterized the wall:
  - CTRL_INIT=1 → CTRL_STATUS 0xfe (firmware stable error code, not transient waiting)
  - Any host ring in that state → CM3_FAULT (firmware hard-faults, not NAK)
  - PDC enable alone: insufficient
  - PDC enable + HakiOS 5-word seq: insufficient
  - HakiOS "hidden_tcs" writes (SM7325 RSCC only): don't apply - no such block on surya
  - Reads to PDC_SEQ panic the kernel (hypervisor-guarded); writes are safe

### G4d plan (NEXT session): SM7150-SPECIFIC PDC sequence instructions
We need the EXACT instruction stream for a618/SM7150 that the firmware is waiting for. Candidates:
  1. mesa freedreno a6xx_gmu.c / a6xx_hw_init.c (open source, best option)
  2. Surya downstream kernel (Xiaomi publishes these) - kgsl adreno_a6xx_rpmh.c
  3. Captured values from a running Android on surya (read PDC_SEQ+0x4000 via kgsl debug exports)
Once we have the right dwords, the write-only path (patch 0122 shape) should drop in cleanly. If the
firmware then completes init (CTRL_STATUS bit 0 sets), HFI is unlocked and everything after (perf
tables, GX rail, CP microcode) follows the vendor pattern.
Also open question: whether we also need to program PDC_CFG hidden-TCS slots at the equivalent offsets
for SM7150 (HakiOS writes HIDDEN_TCS_CMD0-2 to RSCC on SM7325; surya equivalent lives in PDC_CFG
somewhere around 0x4000-0x4600 but exact offsets need the vendor source).
Removed the dangerous read-dump; stage 5 (PDC enable) reverted to exactly the 0120 behavior. NEW stage 6
(sweetgpu=15): PDC enable + write HakiOS's 5-word program {0xeaaae5a0, 0xe1a1ebab, 0xa2e0a581,
0xecac82e2, 0x0020edad} to PDC_SEQ+0x4000 (vendor kgsl's SEQ_RAM base) + dsb + CTRL_INIT=1 + send
GMU_INIT. NO reads of PDC_SEQ (avoids the kernel panic). HakiOS values are for SM7325 but the a6xx GMU
HFI handshake code is likely common; if values are wrong for a618 we expect the same 0xfe wall, not a
new fault pattern.
aarch64 cross-compile clean, chain 5073de5 -> 232b882.
TEST: build sweetgpu=15, boot variant 5 to lock screen, pull ring, grep -aE "G4d-g|G4d-h".
EXPECT best: *** HFI HANDSHAKE SUCCEEDED ***. The 5-word program unlocks HFI completion.
EXPECT also-informative: PDC seq write message prints (no panic), then same 0xfe CTRL_STATUS + CM3_FAULT.
Means: these values arent right for a618, need to find the correct SM7150 values (vendor kgsl or mesa).
ALSO possible: another panic. Means writes also trap; we would need the hypervisor-safe asm store form
or a completely different approach.
Same PDC enable as 0120, PLUS: map gmu_pdc_seq (0xb490000, 0x10000) and dump the first 0x100 bytes
in 8-dword rows, plus PDC_CFG at 0x4500/0x4504/0x4520/0x4524, plus PDC_SEQ+0x4000 (where vendor kgsl's
SEQ_RAM typically lives). This tells us:
  - All zero: AOP did NOT program PDC_SEQ. Our fix is to port vendor/mesa's SM7150 PDC sequence
    instructions and write them ourselves. The HakiOS 5-word program (0xeaaae5a0 ...) may or may not
    apply to SM7150 - it was written for SM7325 and the GMU firmware versions may differ.
  - Non-zero instructions: AOP DID program it; our problem is elsewhere (maybe a specific register
    we have not written, or a RSCC-equivalent for SM7150 we have not found).
aarch64 cross-compile clean, chain bf18b2b -> 5073de5.
TEST: build sweetgpu=14, boot variant 5 to lock screen, pull ring, grep -aE "G4d-g".
NEXT (patch 0122) depends on what the dump shows.

### G4d-e-old plan (NEXT): send the first F2H message (GMU_INIT) and complete the handshake
HakiOS step_gmu_queues (post-babeface, before HFI_CTRL_INIT=1) does on SM7325:
  1. PDC enable at 0xb290000: write PDC_GPU_SEQ_START_ADDR (0x4520) = 0, PDC_GPU_ENABLE (0x4500) = 0x80000001
  2. RSCC seq programming at 0x3de0000 (SEPARATE RSCC BLOCK - SM7325 only, does NOT exist on surya)
  3. HFI_CTRL_INIT=1 and poll CTRL_STATUS bit 0
Mainline surya DT (sm7150.dtsi): gmu reg = <0x506a000 0x31000>, <0xb290000 0x10000>, <0xb490000 0x10000>
reg-names "gmu / gmu_pdc / gmu_pdc_seq". NO separate RSCC - surya is the SM7150 PDC pattern. Working
hypothesis: AOP (always-on processor) already programmed PDC sequences during Android boot and those
persist through our fastboot shim; we just need to ENABLE the GPU-side PDC bits.
Patch: new GMU_PDC_PA 0xb290000 + defines; at sweetgpu>=14 (stage 5), BEFORE CTRL_INIT=1, map PDC and
write SEQ_START_ADDR=0 then ENABLE=0x80000001 with read-back. Reuses the existing CTRL_INIT and send
code. aarch64 cross-compile clean, chain 91b3679 -> bf18b2b.
TEST: build sweetgpu=14, boot variant 5 to lock screen, pull ring, grep -aE "G4d-c|G4d-d|G4d-e|G4d-g".
EXPECT best: PDC enable prints (shows the before/after), CTRL_STATUS bit 0 sets after CTRL_INIT=1
(the 0xfe wall falls), GMU_INIT message succeeds, *** HFI HANDSHAKE SUCCEEDED ***. Semantically this
is the HFI unlock.
EXPECT also-informative: PDC enable readback shows 0x80000001 took but CTRL_STATUS still 0xfe =>
AOP did NOT program PDC on this boot or its state is wrong; we would need to port the RSCC seq
program too (HakiOS 5-word seq). The G4d-g log tells us exactly which case we are in.

### G4d-e-old plan (NEXT): send the first F2H message (GMU_INIT) and complete the handshake
stage=3 (sweetgpu=12) skips CTRL_INIT and sends HFI_TEST (id=0x05 - vendor's round-trip ping message).
stage=4 (sweetgpu=13) skips CTRL_INIT and sends GMU_INIT (id=0x01) directly after babeface.
The G4d-d block now runs only when stage==1 or ==2; stage>=3 falls straight to the message send with
the chosen id. All logs use a stage_label so you can tell which test produced each line. aarch64
cross-compile clean, chain 08bdc62 -> 91b3679.
TEST: build sweetgpu=12 first, then sweetgpu=13, pull ring each time, grep -aE "G4d-c|G4d-d|G4d-f".
EXPECT if either works: no CM3_FAULT and either q1_write != 0 (we got an ack) or ctrl_status bit 0 set.
That would mean: skip CTRL_INIT, go straight to messages, like HakiOS. Path unlocked.
EXPECT if both fault same way: RSCC is the real blocker. Commit to the big RSCC patch (0120+).

### G4d-g plan if 0119 doesn't help: RSCC proper setup
Study the surya DT for the RSCC block (likely @ 0x18200000 or similar for sm7150), map it, port the
HakiOS RSCC command-table + DRV setup, do the full vote sequence, THEN run through G4c -> HFI. Multiple
iterations likely. This is the honest fix if 0119 falsifies the "CTRL_INIT is poisoning" angle.

### G4d-e-old plan (NEXT): send the first F2H message (GMU_INIT) and complete the handshake
Pad GMU_INIT from 5 to 8 dwords (w0+5..w0+7 = 0xfafafafa), advance queue[0].write by 8 not 5. Also set
sequence=1 in header bits 20-31 (HakiOS starts at 1; firmware MAY care). hdr becomes 0x00100501 instead
of 0x00000501. One-paragraph change (~15 lines). aarch64 cross-compile clean, chain 968ecce -> 08bdc62.
TEST: build sweetgpu=11, same boot/pull/grep as before.
EXPECT best: *** HFI HANDSHAKE SUCCEEDED *** (no CM3_FAULT, q1_write non-zero, HFI_VERSION_INFO set,
ctrl_status bit 0 set). We would be at HFI two-way messaging and the unlock for everything after.
EXPECT also-informative: CM3_FAULT still set but with q1_write non-zero => firmware DID answer before
crashing on something else; the ack packet tells us what went wrong.
If still same fault: investigate RSCC voting (hyp.2) - map surya RSCC block, do minimal vote sequence.

### G4d-e-old plan (NEXT): send the first F2H message (GMU_INIT) and complete the handshake
HFI_QUEUE_AT(n) = 4096*(1+n) instead of 848+4096*n => queues at HFI+0x1000/0x2000/0x3000, each own page.
G4d-e tail now ALSO: (a) prints "CM3_FAULT - GMU ran our handler and crashed" when intr_info bit 23 set;
(b) re-reads SMMU context-bank FSR/FAR/FSYNR0 after the fault to distinguish firmware-internal fault
(FSR unchanged) from SMMU translation fault (FSR nonzero). Buffer still 4 HFI pages = 16K (q2 ends at
0x4000 so fits). Note GMU_HFI_PAGE0 kept at 6; iova 0x60006000 is the table, 0x60007/8/9000 are q0/1/2.
aarch64 cross-compile clean, blob chain c8b62db -> 968ecce applies in sequence.
TEST: build sweetgpu=11, boot variant 5 to lock screen, pull ring, grep -aE "G4d-c|G4d-d|G4d-e".
EXPECT decision tree:
  - *** HFI HANDSHAKE SUCCEEDED ***: layout WAS the issue, we are over the wall. Next: perf/bw tables.
  - CM3_FAULT again, FSR=0: firmware crashes regardless of queue layout; investigate RSCC (hyp.2).
  - CM3_FAULT, FSR non-zero: SMMU translation fault while GMU DMAs the table; FAR tells us which iova.
  - No fault, CTRL_STATUS still 0xfe: firmware silently rejected - queue addr or size problem.

### G4d-e-old plan (NEXT): send the first F2H message (GMU_INIT) and complete the handshake
sweet_gpu_g4d_hfi() now takes int stage (0=G4d-c, 1=+G4d-d, 2=+G4d-e); dispatch maps sweetgpu-9 clamped to
[0,2]. G4d-e tail: ml_io_map_wcomb() over the HFI buffer phys range for uncached CPU<->GMU shared memory
(so our writes land in DRAM at once, and reads see what the GMU wrote with no manual cache ops); read
hfi->queue[0].write (= w0); write the 5-dword GMU_INIT at q0_data[w0..w0+4] - hdr = id 0x01|size 5|type 0,
seg_id=0, dbg_buf_addr=0, dbg_buf_size=0, boot_state=0 (cold); bump hfi->queue[0].write += 5; dsb sy; clear
GMU2HOST_INTR latch; write GMU_HOST2GMU_INTR_SET=1 to ring the GMU. Poll up to ~100ms for either
GMU2HOST_INTR_INFO or hfi->queue[1].write to advance, then dump HFI_CTRL_STATUS/VERSION_INFO and the q1
ack header (id/size/type) + first 3 payload dwords. aarch64 cross-compile clean, blob chain 9e5de18 ->
c8b62db applies in sequence.
TEST: build sweetgpu=11, boot variant 5 to lock screen, pull ring, grep -aE "G4d-c|G4d-d|G4d-e|G4d-ctx".
EXPECT best case: q1_write != 0, q1 ack header with id/size (vendor ACK format), hfi_status bit 0 set,
*** HFI HANDSHAKE SUCCEEDED ***. First nice-to-see: hfi_version != 0 (the GMU's HFI protocol version).
EXPECT failures and what each means:
  - q1_write=0, CTRL_STATUS still 0xfe: GMU_INIT packet layout is wrong (size/payload for this a618
    fw). Next: dump q0 read-pointer (hfi->queue[0].read) - if GMU advanced it, it tried to parse;
    if not, interrupt didn't deliver.
  - q1_write=0, CTRL_STATUS==0xff: firmware NACK'd the init. Try mesa page-aligned queue layout.
  - ml_io_map_wcomb returns 0: the physical range isn't mapping (unlikely for kmem_alloc pages).
NEXT if handshake succeeds: perf/bw tables (vendor a6xx_hfi_send_perf_table_v1 / _bw_table), then GX rail.
NEXT if it does not: toggle to mesa layout and retry (one-value change in HFI_QUEUE_AT).
Vendor a6xx_hfi_send_gmu_init: build H2F_MSG_INIT packet (header: id|size|type, payload: boot_state),
write it into queue 0 at [write*4], advance queue 0 write index, ring GMU_HOST2GMU_INTR_SET=1, poll
GMU_GMU2HOST_INTR_INFO for an incoming message bit, then read q1 (gmu->host) at [read*4] for the
ACK and advance q1 read index. For CPU<->GMU shared memory access we need block_uncached (an
ml_io_map_wcomb() view of the HFI buffer phys range), because the GMU writes directly to memory the
CPU must see freshly. Message format: a6xx_hfi.h HFI_MSG_INIT + friends. Reference: vendor
adreno_a6xx_hfi.c a6xx_hfi_send_gmu_init / a6xx_hfi_queue_write / a6xx_hfi_queue_read. If bit 0 of
HFI_CTRL_STATUS then sets => *** HFI IS FULLY ALIVE ***. If 0xFE persists after a well-formed message
=> queue layout IS wrong, re-try with mesa-style page-aligned queues at 0x1000/0x2000/0x3000.
sweet_gpu_g4d_hfi() now takes a bool; at sweetgpu>=10 after babeface it runs the G4d-d tail: clears
GMU2HOST_INTR latch, writes GMU_HFI_CTRL_INIT=1, polls HFI_CTRL_STATUS bit 0 for ~100 ms, re-reads
HFI_VERSION_INFO + GMU2HOST_INTR_INFO + fw_init_result. On bit 0 set: *** HFI IS ALIVE ***. aarch64
cross-compile clean; patch chains cleanly (5906ce2 -> 9e5de18).
TEST: build sweetgpu=10, boot variant 5 to lock screen, pull ring, grep -aE "G4d-c|G4d-d|G4d-ctx".
EXPECT if clean: G4d-d hfi_ctrl_status=0x1, hfi_version non-zero (a6xx HFI version), intr often 0x1
(message-pending). If not: table layout or queue descriptors are off - revisit HFI_QUEUE_AT (uses
sizeof(struct hfi_table) which is 232 bytes -> first queue offset should be 240 = 0xf0; dump showed
queues at offsets 0x350/0x1350/0x2350 which is HFI_QUEUE_AT = (232+15)/16*16 + 4096*i = 240+4096*i;
HakiOS uses the same). NEXT if HFI is alive: G4d-e - read queue 1 via block_uncached (ml_io_map_wcomb
on the HFI buffer phys range) and parse the first message; then send a F2H message on queue 0.
Now the GMU has the table but hasn't been asked to use it. Smaller than G4d-c. Sequence:
  1. Write GMU_HFI_CTRL_INIT = 1 (word 0x5186).
  2. Poll HFI_CTRL_STATUS bit 0 ("hfi active"), ~100 ms. HFI_VERSION_INFO becomes meaningful.
  3. Read GMU2HOST_INTR_INFO for an init-complete message; if set, look at queue 1 (gmu->host) via the
     block_uncached view of the HFI region - the GMU writes directly to iova 0x60007000, we read the
     same physical pages uncached.
  4. On success print *** HFI IS ALIVE ***; next after would be sending the first F2H message (e.g.
     a vote-level set) through queue 0, which exercises interrupts and the DCVS path.
Reference: hakios step after step_gmu_start (step_hfi / step_gmu_queues) + vendor a6xx_hfi.c.
Buffer layout already correct (G4d-c maps 4 HFI pages = 16K, matching 3 queues x 4K); sweet_gpu_g4d_hfi()
is the right insertion point - add CTRL_INIT after the babeface wait, OR make a new sweetgpu>=10 stage.
Now the context is live: in the mapped HFI page (gmu_hfi, iova 0x60006000, block_uncached view), build the
hfi_table (words, queue_words, queues=active=3, 3 hfi_queue entries at GMU_HFI_ADDRESS+HFI_QUEUE_AT(i),
priorities {10,10,40}, read/write index 0, words 1024). Then by GMU regs: HFI_QTBL_ADDR=0x60006000,
HFI_QTBL_INFO=1, HFI_SFR_ADDR=GMU_CHIP, HFI_CTRL_INIT=1, poll HFI_CTRL_STATUS bit0. Reference hakios.adreno.c
step_gmu_start (~line 1905) + the hfi_table/hfi_queue structs (~1887). Offsets already in file: GMU_HFI_
CTRL_STATUS 0x5180, +SFR_ADDR 0x5182, QTBL_INFO 0x5184, QTBL_ADDR 0x5185, CTRL_INIT 0x5186. block_uncached
needs ml_io_map_wcomb (already externed) on the hfi buffer's phys. Likely sweetgpu>=9.

### G4d plan (NEXT): HFI - let the kernel talk to the running GMU
Now the GMU runs, the next real step is HFI (Host-Firmware Interface): the message channel the kernel uses to
ask the GMU to power the GX domain, set GPU freq (DCVS), and eventually accept CP submissions. Needs: a GMU
SMMU context bank + a DMA buffer mapped into GMU IOVA space for the HFI queue table; HFI_QTBL_ADDR/INFO; then
HFI_CTRL_INIT=1 and poll HFI_CTRL_STATUS bit0. Reference: hakios.adreno.c step_gmu_queues/HFI (~line 2000+).
After HFI: GX rail on via GMU, load a630_sqe.fw into the CP/SQE, ringbuffer, first submit. All Qualcomm-level.

### G4 plan: GMU firmware load + boot (recipe from mainline a6xx_gmu.c, 2026-11-05)
G4 wakes the GMU microcontroller - the real "turn the GPU on". It does NOT need the PMIC rails (runs on the
CX GDSC we already power in G2). Boot recipe (mainline a6xx_gmu_fw_start/_start, cold boot, legacy a630/a615):
  1. GENERAL_7 = 1 (register retention).
  2. RPMh init (a6xx_gmu_rpmh_init): program the RSCC (GMU+0x23000) + PDC cfg(0xb290000)/seq(0xb490000) sleep/
     wake sequences. *** SoC-SPECIFIC and the hard part - SM7150 values differ from SDM845/SM7325; must come
     from HakiOS hakios-sm7325 (closest a6xx XNU port), the surya vendor kgsl, or the GMU fw's embedded data.
  3. Load firmware: reject if > 0x8000 bytes; copy a630_gmu.bin as u32 words into CM3_ITCM_START + i (flat,
     no header parse - the simple legacy path).
  4. CM3_FW_INIT_RESULT = 0; CM3_BOOT_CONFIG = 0x02.
  5. HFI_QTBL_ADDR = hfi queue iova (needs GMU SMMU + a mapped HFI buffer - depends on a GMU context bank);
     HFI_QTBL_INFO = 1. (Can be deferred - FW_INIT fires before HFI.)
  6. AHB_FENCE_RANGE_0 = (1u<<31)|(0xa<<18)|0xa0; HFI_SFR_ADDR = chipid (core<<24|major<<16|minor<<12|patch<<8).
  7. power_config: SYS_BUS_CONFIG=0x1, PWR_COL_INTER_FRAME_CTRL=0x9c40400, hyst regs, RPMH_CTRL bits.
  8. start: CM3_SYSRESET=1 then =0; POLL CM3_FW_INIT_RESULT == 0xbabeface (interval 100, timeout 10000).
     *** THIS is the G4 milestone: 0xbabeface = the GMU firmware booted. ***
  9. (later/G5) gfx_rail_on OOB, SPTPRAC power, hfi_start (HFI_CTRL_INIT=1, poll HFI_CTRL_STATUS bit0).
STILL NEEDED before writing G4: (a) the exact GMU register offsets + base convention (mainline byte-offset
vs downstream kgsl 0x506a000-relative) - get from HakiOS or a6xx_gmu.xml.h; (b) the SM7150 RPMh/RSCC/PDC
sequence (step 2); (c) a630_gmu.bin (test); (d) HFI buffer via GMU SMMU (step 5, can defer).
SUB-STEPS (incremental, as G1->G2->G3): G4a read-only GMU register dump (verify offsets + baseline, safe);
G4b fw load into ITCM + read-back; G4c RPMh/PDC/RSCC; G4d CM3 boot + poll 0xbabeface. HakiOS hakios-sm7325
soc/ + hakios-xnu-kernel drivers/ are the primary reference (same a6xx XNU-port problem).
TO FETCH FROM A SURYA VENDOR IMAGE (one pull gives several): a630_gmu.bin + a630_sqe.fw (GPU), the kgsl
RSCC/PDC sequence data, plus the camera (IMX682) + WCN3990 BT firmware for later. Does NOT depend on RPMh-rail work.

### WiFi (WCN3990 via icnss): the largest subsystem - long-term, not near-term (2026-11-03)
Honest feasibility note. WiFi is harder than Bluetooth and on par with / beyond the GPU. Not near-term.
Hardware (live.dts): qcom,icnss@0x18800000 (membase 0x18800000 size 0x800000; ~12 copy-engine IRQs
0x19e-0x1a9; MSA firmware region wlan_msa_region@97500000 size 0x100000; its own SMMU iommus; IPA data-path
accel qcom,ipa@1e00000). Rails shared with BT on the combo chip: vdd-1.8-xo = pm6150l_l1, vdd-1.3-rfa =
pm6150l_l2, vdd-3.3-ch0 = pm6150l_l10, plus vdd-cx-mx, vdd-3.3-ch1. smp2p for crash signalling.
Why it's the biggest effort, three stacked walls:
  1. The Qualcomm WLAN host stack: icnss bring-up + qcacld-3.0 (WMI command/event protocol, HTC transport,
     copy-engine Tx/Rx rings over the 0x18800000 window) - tens of thousands of lines in Linux, to port to XNU.
  2. iOS's WiFi stack (Apple80211/CoreWLAN) targets Apple/Broadcom silicon and has no concept of a Qualcomm
     chip - so, like GPU/camera, a from-scratch IOKit 80211 provider bridging qcacld to CoreWLAN is needed.
  3. Firmware + board data (wlan fw MBN + bdwlan) not in our dump - from a vendor image; plus the same PMIC
     rail power-on wall (the cross-cutting regulator blocker).
ALTERNATIVE (already working): internet over USB (surya-usb-internet.sh / suryanet) gives the phone internet
through the PC - enough for Sileo/package installs/updates. So WiFi is NOT blocking the store/app work; it's a
daily-driver nice-to-have. Recommendation: long-term goal; prioritise GPU (Metal apps) + package manager
(apps) first; use the USB tether for internet meanwhile. Recorded for whenever we tackle it.

### App Store: not achievable on this port
The App Store app launches but cannot function: it needs device activation, an Apple ID and Apple's
servers (itunesstored/appstored authenticating to Apple), none of which exist on an unactivated,
non-Apple device. HakiOS/ios-sweet confirm "Cannot connect to App Store". Not a code problem we can
solve; apps come in by other means (sideload/package manager), not the App Store.

### Sideloading apps (instead of the App Store): surya-installapp
App Store can't work (needs Apple activation + device identity this phone can't present; account would just
get flagged). But apps don't need it here: the kernel runs unsigned code (AMFI grants platform-binary to the
root FS), so an app is its .app bundle in /Applications, registered with LaunchServices - the jailbreak route.
`tools/surya-installapp.py APP|IPA` unpacks an .ipa on the PC, scp's the bundle to /Applications, fixes
owner/exec bits, and registers it (uicache if present, else restart lsd+SpringBoard, else reboot with
sweetlsreset=1). `--list` / `--remove NAME`. Self-contained apps run; ones needing activation/iCloud/App Store
fail at runtime. Not yet tested on the phone (needs PC+phone); registration fallbacks may need refining.

### "Different stores" = jailbreak package managers (the right fit) (2026-11-03)
Our port already IS a jailbreak environment (kernel runs unsigned code, AMFI grants platform-binary to the
root FS). So the browsable "stores" that fit are the jailbreak package managers, not Apple's App Store.
What fits vs not:
  - FITS: Sileo (default iOS-16 GUI manager), Zebra, Cydia (older, UIKit). They install .deb packages from
    APT repos (BigBoss, Chariz, Havoc, Procursus) on top of a bootstrap. All UIKit -> should render on our
    software framebuffer even with no GPU (confirm; some use CoreAnimation that just falls back to SW).
  - DOES NOT FIT: Apple App Store (device identity, covered above). AltStore/SideStore (need an Apple
    Developer cert + a refresh daemon - that's for NON-jailbroken devices; pointless here and identity-bound).
    TrollStore (abuses a CoreTrust signing bug on stock iOS - we don't need it, we already run unsigned).
  - Standalone .ipa app sideloads still go through surya-installapp (no store needed).
THE PATH (iOS 16 standard, matches Dopamine): a Procursus ROOTLESS bootstrap at /var/jb + Sileo.
  Rootless (/var/jb jbroot) because the iOS-16 debs/managers are built for that layout; we could do rootful
  but matching rootless means packages land where they expect. Steps (at the PC, over SSH):
    1. fetch at the PC (network-allowlisted here blocks it): a Procursus rootless bootstrap tarball
       (bootstrap-*.tar.zst from ProcursusTeam/Procursus or the Dopamine strap) + the Sileo/Zebra .deb.
    2. `tools/surya-bootstrap.py BOOTSTRAP.tar.zst` - scp + extract to /var/jb, make the jbroot, run the
       Procursus prep (prep_bootstrap.sh / postinsts for dpkg,apt,profile.d), uicache the manager app.
    3. on the phone: open Sileo, add repos, install packages. apt/dpkg then manage everything.
  Dependencies the bootstrap provides: dpkg, apt, bash, the /var/jb tree, launchd jobs. Caveats: the prep
  postinsts assume a jailbreakd-ish environment - may need per-step tweaks on our port; and a manager that
  insists on Metal could struggle until the GPU lands (most are fine on the SW framebuffer). Untested; the
  tool does the mechanical parts and prints the manual prep commands so we can run them one at a time.
Sources: ProcursusTeam/Procursus; Dopamine (opa334) uses Procursus rootless /var/jb + Sileo on iOS 15-16.

### App launch analysis from the test5 log (2026-11-03, surya-logs/test5.txt)
Mined the captured boot/USB log (no phone needed) for why apps fail. Findings:
  - The system DOES reach a working SpringBoard: `exec backboardd` once (line 777) and `exec SpringBoard`
    once - no crash loop - keys work (SWEET KEYS/HID), and "SWEET FB: 6000 swaps" = the UI is rendering
    through the SOFTWARE framebuffer. So basic UI/wallpaper/widgets work (matches test14) with no GPU.
  - DOMINANT app blocker = no GPU: backboardd's `IOProviderClass=AGXAccelerator ... -> none` (lines 1553,
    1559) - there is no Metal device. backboardd also threw a (non-fatal, it kept running) memory exception
    with a long backtrace (lines ~1818-1831), almost certainly the same GPU/CA path. => graphics/Metal apps
    (Camera, Maps, games, anything Metal-backed) cannot open until the GPU work lands. This is one root
    cause, not many per-app bugs.
  - Non-GPU daemons launch fine: bluetoothd, mediaanalysisd, fairplayd.H2, IMDMessageServicesAgent, maild,
    accountsd, searchd, softwareupdateservicesd all `exec`. (bluetoothd starts but can't reach the chip - BT
    plan separate.)
  - Benign noise (not app blockers): dyld_shared_cache "not in trust cache" (expected, our kernel allows
    unsigned), missing keybags/persona.kb, tzinfo symlink reset, Jetsam high-watermark opt-in fail.
  - To symbolicate backboardd's fault later (needs the PC's dsc): the fault PCs/bt are at test5.txt ~1818;
    run them through `ipsw dyld a2s ~/dsc/dyld_shared_cache_arm64 <addr>`.
CONCLUSION: the highest-leverage fix for "apps that won't open" is the GPU bring-up we're already doing;
the per-app stragglers (non-Metal) are caught individually with surya-crashlog.py once at the PC.

### Why an app won't open: surya-crashlog (2026-11-03)
`tools/surya-crashlog.py [NAME] [-n N]` pulls an app's newest .ips crash report from
/var/mobile/Library/Logs/CrashReporter/ over SSH and decodes it (exception, termination reason,
faulting-thread frames resolved to image+symbol, lastExceptionBacktrace) - the read we did by hand for
PosterBoard. No arg = list recent crashes. Reads only. Use it to sort failing apps into buckets:
(a) needs Metal/GPU (dies in AGXMetal/IOGPU/MTLDevice/CoreAnimation) -> blocked on GPU, no app fix;
(b) missing/crashed daemon (lost XPC to mediaserverd etc.) -> start/stub it; (c) missing dylib
(dyld "Library not loaded" in termination) -> copy it into the root; (d) first-run assertion
(NSInternalInconsistencyException/abort on launch, like PosterBoard) -> defaults write or small patch.
The per-app fix follows from what the report shows, so this is the prerequisite, not the fix. Needs PC+phone.

### Camera (surya): the hardest subsystem - groundwork only (2026-11-03)
HONEST CEILING FIRST. A working camera is further off than the GPU, for two stacked reasons:
  1. The sensors are the easy part. The real work is Qualcomm's **Spectra / Titan ISP** (CSIPHY -> CSID ->
     IFE/VFE -> IPE/BPS -> ICP), a large opaque pipeline that needs its own firmware (ICP a5xx fw) and a
     CDM command-buffer driver. That is the whole camss subsystem, comparable in size to the audio ADSP.
  2. iOS has NO driver that can talk to any of it. `AppleCamera`/`AppleH*ISP` target Apple's own ISP over
     Apple IOKit. To surface frames to AVFoundation we'd have to write a capture provider from scratch
     (a CoreMediaIO/IOKit source feeding AVCaptureSession) on top of a from-scratch Spectra driver.
So a live preview is a multi-month effort, not a near-term milestone. What IS tractable and PC-free to
prepare now is the hardware map + the one verifiable first step: talk to a sensor over CCI and read its
chip-ID (analogous to GPU G1/G2 - "it's alive" before anything renders).

VERIFIED HARDWARE MAP (from surya-dump/live.dts):
  - camcc (camera clock controller): base 0xad00000 size 0x10000, compat "qcom,camcc-sdmmagpie",
    vdd_cx + vdd_mx. phandle 0x29. (Same family as gpucc; register style matches the GPU clock work.)
  - titan_top_gdsc: /soc/qcom,gdsc@ad0c1c4 (power domain for the whole ISP/Titan block).
  - CCI0 (I2C): 0xac4a000 size 0x1000, IRQ GIC-SPI 460 (0x1cc), 2 masters (DATA0/CLK0, DATA1/CLK1),
    clock cci_0_clk_src 0x23c3460 Hz (~37.5 MHz). CCI1: 0xac4b000, IRQ SPI 461 (0x1cd), master2.
    CCI is just a dedicated Qualcomm I2C master block - this is the part we can drive without the ISP.
  - CSIPHY x4: 0xace0000, 0xace2000, 0xace4000, 0xace6000 (MIPI D-PHY; needed for frames, not for CCI).
  - CPAS-CDM0: 0xac48000 (cam170-cpas-cdm0, the command-DMA front end; client "ife").
  - ICP firmware node msm_cam_icp_fw + cpas client list: csiphy0-3, cci0-1, csid0-2, ife rdi/nrdi 0-2,
    ipe0-1, bps0, icp0, jpeg-dma/enc, fd0, lrme - i.e. the full Spectra pipeline is present in DT.
  - 7 cam-sensor nodes (cci@ac4a000 has @0..@6; cci@ac4b000 is the 2nd controller). Per node DT gives:
    csiphy-sd-index, cci-master, cci-device, MCLK (camcc clk id), reset/standby GPIOs on TLMM (phandle
    0x17b), and regulators (cam_vio ~1.8V, cam_vana ~2.8V, cam_vdig ~1.05-1.2V, cam_vaf for the actuator).
    NOTE: the DT does NOT carry each sensor's I2C slave address or sensor-id register - those live in the
    vendor camera config (camxoverridesettings / sensor module libs), not in the kernel DT. Must be pulled
    from a surya vendor image or a sensor datasheet before C2.
  - Sensors by role (public POCO X3 NFC spec; only the main is named in the open device tree):
    main/wide 64MP = Sony IMX682 (chip-id reg 0x0016, id 0x0682, 16-bit addr - standard Sony); ultrawide
    13MP, macro 2MP, depth 2MP, front 20MP = models not in the open tree (TBD from vendor config).

CCI PROGRAMMING MODEL (verified from mainline drivers/i2c/busses/i2c-qcom-cci.c):
  regs: CCI_HW_VERSION 0x00; CCI_RESET_CMD 0x04 (mask 0x0f73f3f7); CCI_QUEUE_START 0x08; CCI_HALT_REQ 0x34
    (M0 BIT0, M1 BIT1); IRQ block at 0xc00: GLOBAL_CLEAR_CMD 0xc00, MASK_0 0xc04, CLEAR_0 0xc08, STATUS_0 0xc0c.
  per-master (m): SCL_CTL 0x100+0x100*m, SDA_CTL_0/1/2 0x104/0x108/0x10c+0x100*m, MISC_CTL 0x110+0x100*m,
    READ_DATA 0x118+0x100*m, READ_BUF_LEVEL 0x11c+0x100*m.
  per-master/queue (m,n): EXEC_WORD_CNT 0x300+0x200*m+0x100*n, CUR_WORD_CNT 0x304+.., CUR_CMD 0x308+..,
    REPORT_STATUS 0x30c+.., LOAD_DATA 0x310+0x200*m+0x100*n.
  IRQ bits: M0 RD_DONE bit0, M0 Q0/Q1 REPORT bit4/bit8; M1 RD_DONE bit12, REPORT bit16/bit20; RST_DONE bit24.
  queue opcodes: SET_PARAM 1, REPORT 8, WRITE 9, READ 10.
  read N bytes from sensor reg (combined write-addr then read):
    Q0: LOAD_DATA SET_PARAM|(slave<<4); LOAD_DATA WRITE|(len<<4) + reg-addr bytes (4/word, LE);
        LOAD_DATA REPORT|REPORT_IRQ_EN; set EXEC_WORD_CNT=CUR_WORD_CNT; QUEUE_START BIT(m*2+0).
    Q1: LOAD_DATA SET_PARAM|(slave<<4); LOAD_DATA READ|(N<<4); EXEC_WORD_CNT=CUR_WORD_CNT; QUEUE_START BIT(m*2+1);
        poll READ_BUF_LEVEL (expect N/4+1 words); read READ_DATA, discard the first byte, take N bytes.
  (Downstream "qcom,cci" is the same HW; use these mainline-verified offsets. Needs camcc gate + titan GDSC
   + the CCI branch clock on before any of this; the clock IDs are in camcc, same approach as the GPU clocks.)

STAGED PLAN (mirrors GPU G-series; one verifiable step at a time):
  - C1 (read-only, no power change): map camcc 0xad00000, titan gdsc 0xad0c1c4, CCI0 0xac4a000, CCI1
    0xac4b000; dump HW_VERSION + GDSC/clock state. Pure observation, zero risk - same shape as GPU G1.
    WRITTEN: patch 0101 (SweetCamera.cpp, boot-arg sweetcam=1, printf "SWEET CAM: ..."). Reads PLL0,
    titan_top_gdsc (0xc1c4), cci_0/1 CBCR (0xb0f0/0xb164), cci_0 + mclk0..4 RCGs (0xb0d8, 0x4004..0x4084);
    reads CCI0/CCI1 HW_VERSION only if cci_0_clk is on AND titan GDSC PWR_ON (bus-stall guard, like G1's AHB
    check). camcc offsets from camcc-sc7180 (sibling of sdmmagpie); titan gdscr 0xc1c4 = DT abs 0xad0c1c4 -
    base. Verified CCI offsets from mainline i2c-qcom-cci.c. Dry-run applies clean; not yet built/tested.
  - C2 ("it's alive", split in two): the full sensor-id read needs the sensor rails (cam_vio/cam_vdig =
    PMIC LDOs - blocked, see cross-cutting note) + MCLK + reset-GPIO deassert, so it is split:
    * C2a (WRITTEN, patch 0102, boot-arg sweetcam=2): power the CCI *controller* only - bring the titan
      GDSC up (clear SW_COLLAPSE, poll PWR_ON, exactly like the GPU CX GDSC in G2), enable the cci_0_clk
      branch, reset CCI, read HW_VERSION with the block powered. On-die only, no PMIC. Bounded/verifiable:
      a sane HW_VERSION = we can power and reach CCI. Guards: aborts safely if titan won't power or the
      CCI RCG root is off (C1 shows the RCG state). Dry-run applies on top of 0101; not yet built/tested.
    * C2b (blocked on regulators): once a rail can be turned on, add MCLK0 enable + reset-GPIO deassert +
      the CCI I2C read. VERIFIED read recipe for sensor@0 (IMX682, cci-master 0):
        slave 0x1A (7-bit; Sony main-sensor addr, confirm vs vendor config), reg 0x0016 (16-bit addr),
        read 2 bytes, expect 0x0682 (same family as IMX412/IMX577 whose driver reads 0x0016).
        CCI queue (mainline i2c-qcom-cci.c): set i2c timing (DT i2c_fast_mode) first; Q0 SET_PARAM|(0x1A<<4),
        WRITE|(2<<4)+{0x00,0x16}, REPORT; run (QUEUE_START BIT(0)); Q1 SET_PARAM|(0x1A<<4), READ|(2<<4);
        run (QUEUE_START BIT(1)); READ_BUF_LEVEL then READ_DATA, discard first byte, take 2.
  - C3+ (frames): CSIPHY lane bring-up -> CSID -> IFE RDI path to DMA raw Bayer into memory. Large.
  - C4+ (processed): ICP firmware load + IPE/BPS via CPAS-CDM for YUV. Very large + needs ICP fw blob.
  - C5+ (iOS): a CoreMediaIO/IOKit capture provider so AVFoundation/Camera.app sees it. From scratch.
BLOCKED-ON / TO FETCH (no phone needed except where noted): IMX682 (+ other sensors') I2C slave addr and
  sensor-id reg - from a surya vendor image or datasheet; ICP firmware (for C4) - from vendor image.
Sources: mainline i2c-qcom-cci.c (grok.openbmc.org mirror); surya-dump/live.dts; POCO X3 NFC public camera spec.

### G4d-i result (2026-11-08 18:10, patch 0123, sweetgpu=16): FULL a618 RPMH init at WRONG time - same wall
Complete port of mainline a6xx_gmu_rpmh_init() using the exact a618 values from the generated
a6xx*.xml.h (sparse-cloned from torvalds/linux and expanded via its gen_header.py). All RSCC
writes at GMU+0x23000, PDC_CFG at 0xb290000, PDC_SEQ at 0xb490000+0, TCS1 wakeup bank, TCS3
sleep bank commands, PDC enable. Everything wrote cleanly (no panic). But firmware still at
0xfe + CM3_FAULT, identical to every attempt since 0120. Realization: mainline order is
rpmh_init -> rpmh_start -> fw_start -> hfi_start. Our stage 7 ran rpmh_init AFTER fw_start.
The firmware decides its RPMH state at boot and does not re-check.

### G4d-j result (2026-11-08 18:30, patch 0124, sweetgpu=17): EARLY init (correct order) - SAME wall
Factored the RPMH init into a helper and called it EARLY, before the RSCC wake (matching the
mainline order exactly). All writes still clean. Still rscc_control_ack=0x00000000, CTRL_STATUS
0xfe, CM3_FAULT on first host ring, q1 empty. No measurable change from 0123.

### HONEST WALL ASSESSMENT (end of 2026-11-08 GPU session)
We have the exact mainline-aligned code, the exact values, and the exact order for a618. The
firmware still does not come out of its RPMH-broken state. Ranked suspects for what is really
blocking us:
  1. HYPERVISOR FILTERING (most likely). XNU on Qualcomm runs under a hypervisor shim. We already
     found it strictly guards some MMIO (PDC_SEQ reads panic, SMMU writes need the exact asm str
     form). Our RSCC writes at GMU+0x23000 may be silently absorbed and never reach the hardware
     RSCC. We cannot read-back-verify (reads probably trap too). If so this is an architectural
     blocker needing hypervisor investigation to work around.
  2. STATE INHERITANCE from Android. Android left the GMU in slumber; RPMH was handed to the
     always-on sequencer; only the specific wake-back protocol Android's kgsl uses retakes it,
     and our fastboot-boot inherits a mid-handoff state the normal RSCC_CONTROL_REQ=2 cannot fix.
  3. GMU FIRMWARE BLOB mismatch. Different a630_gmu.bin variants exist; the one loaded may not
     match this exact a618 revision on SM7150.

### Next GPU session (longer-horizon, NOT iteration-driven)
Pick ONE of these and commit to it; each is a real investigation, not a patch cycle:
  a. MMIO trace comparison: capture RSCC register values from a running Android (via kgsl debugfs
     or a tiny kernel module) and compare against what we write. If our writes don't persist,
     hypothesis 1 is confirmed.
  b. Review iOS XNU PAC/hypervisor sources (if available) for IO permission tables: does
     gmu+0x23000 have specific restrictions?
  c. Pull the SPECIFIC GMU firmware variant from a surya Android kernel source tree (not the
     generic a630_gmu.bin) in case the exact firmware we load matters to this init flow.
  d. Force a true cold reset of the GMU before our shim takes over (PON via PMIC, or sleep
     cycle through PDC if we can), then bring it up from power-off.
  e. Investigate alternative GMU operating modes that may not need full RPMH.

### CONCRETE PROGRESS DELIVERED (2026-11-08)
  - G4d-b LIVE: GMU SMMU context programmed, M=1, stream 5 mapped, ttbr0 set (patch 0113)
  - G4d-c LIVE: GMU booted WITH HFI pre-configured, babeface reached (patch 0114)
  - HFI table laid at iova 0x60006000 with 3 page-aligned queues
  - Full mainline-aligned a618 RPMH init path PORTED and verified to write without panic
    at both LATE (patch 0123) and EARLY (patch 0124) timings
  - Hypervisor behavior characterized: reads to PDC_SEQ panic, writes go through, RSCC writes
    at GMU+0x23000 go through without panic but have no observable effect
  - HFI wall precisely characterized: 0xfe stable CTRL_STATUS, CM3_FAULT on any ring,
    rscc_control_ack=0 persistent across every variation
The iteration-driven phase of the GMU bring-up is complete. Resuming here next session means
picking one of the longer-horizon investigations above.

### TZ-A (2026-11-08 18:55, patch 0125, boot-arg sweettz=1): TrustZone SMC probe (independent of GPU)
Independent diagnostic: port of HakiOS scm() + step_trustzone(). Tests whether the iOS hypervisor
passes `smc #0` calls through to Qualcomm TrustZone on surya. HakiOS proved it works on SM7325
(and that's how they do the GPU zap shader auth to unlock the 3D core). If it works on SM7150
too, it opens a whole new attack vector: TrustZone can do things we can't do directly from XNU.
Calls made (all read-only, no state changes):
  1. IS_CALL_AVAILABLE on IS_CALL_AVAILABLE (meta ping, 64-bit FAST first, 32-bit retry)
  2. IS_CALL_AVAILABLE on PAS_INIT_IMAGE / PAS_AUTH_AND_RESET / PAS_IS_SUPPORTED
  3. PAS_IS_SUPPORTED for audio (PAS 1) / modem (4) / video (9) / GPU zap shader (13),
     each asked both FAST and preemptible
New boot-arg: sweettz=1 runs the probe BEFORE any GPU work. Independent of sweetgpu. Safe:
these are queries that don't change hardware state. Risk: if the hypervisor doesn't handle
`smc #0` at all, the call might panic the kernel.
aarch64 cross-compile clean.
TEST: build sweettz=1 (no sweetgpu needed), boot variant 5 to lock screen, pull ring,
grep -aE "SWEET TZ" logs/tz.txt.
EXPECT best: "*** TRUSTZONE ANSWERS SMC CALLS ***" + the PAS_IS_SUPPORTED matrix shows
which images TrustZone acknowledges. If GPU=yes, zap shader auth path is viable.
EXPECT also-informative: INTERRUPTED forever (hypervisor swallows but doesn't forward) or a
clean "does not answer" message.
EXPECT worst: kernel panic (smc #0 trapped by the hypervisor into a fault path). If this
happens we learn the hypervisor blocks SMCs outright - still useful info.

### TZ-A result (2026-11-08 21:20, patch 0125, sweettz=1): *** TRUSTZONE ANSWERS *** - MAJOR BREAKTHROUGH
First time anyone has confirmed the iOS hypervisor on SM7150 passes `smc #0` calls through to
Qualcomm TrustZone. No kernel panic, no hang, clean round-trip responses from TZ.
RESULTS:
  - IS_CALL_AVAILABLE on IS_CALL_AVAILABLE   -> rc=0 answer=0x1 (64-bit FAST+SIP, how=0xc2000000)
  - IS_CALL_AVAILABLE on PAS_INIT_IMAGE      -> rc=0 answer=0x1
  - IS_CALL_AVAILABLE on PAS_AUTH_AND_RESET  -> rc=0 answer=0x1
  - IS_CALL_AVAILABLE on PAS_IS_SUPPORTED   -> rc=0 answer=0x1
  - PAS_IS_SUPPORTED audio/modem/video/GPU  -> all 0 (expected per HakiOS - this query is unreliable;
    the real test is calling PAS_INIT_IMAGE with the actual zap shader MDT header)
Probe ran 4 times (IOService::start is called on multiple matching passes). Each run identical.
IMPLICATIONS:
  1. The three TrustZone calls needed to authenticate the GPU zap shader are ALL available on surya.
  2. SMC+TZ opens a parallel path to the GMU/HFI wall. Zap auth works independently of GMU state;
     once the 3D core is out of secure mode, HakiOS step 18-21 (SQE microcode, ring, first submit)
     follow mechanically.
  3. Validates that HakiOS's full chain (zap shader -> ring -> submit -> hakios-metal) is
     architecturally viable on SM7150 too.

### TZ-B plan (NEXT): try PAS_INIT_IMAGE with the GPU zap shader MDT
To get the 3D core out of secure mode we need to:
  1. PULL the GPU zap shader from surya's Android:
     - mainline file: a615_zap.mbn (for a618)
     - OR vendor file: /vendor/firmware/a630_zap.mbn (plus a630_zap.b00..b02 segments)
     - likely location: /vendor/firmware_mnt/image/a630_zap.mbn (Xiaomi style)
  2. Parse the .mbn/.mdt ELF: extract the metadata header (the ELF header + hash+cert program segments)
     into physically-contiguous memory, drop it to DRAM via dc civac + dsb, pass its PA to TrustZone
     with PAS_INIT_IMAGE(image_id=13, header_addr).
  3. PAS_INIT_IMAGE answer: 0 = TrustZone accepted the signed header. Then HakiOS step 18-19 load
     the segments and PAS_AUTH_AND_RESET actually runs the authenticated shader, bringing the 3D
     core out of secure mode.
Code reference: HakiOS step_zap_header / step_zap_segments (line ~1600+ of hakios.adreno.c).
File formats: standard PIL ELF with METADATA program segment holding the hash table and certs;
parsed by Linux's drivers/soc/qcom/mdt_loader.c; signed by Qualcomm's root cert chain.
This is a substantial patch (~300 lines: MDT parser + buffer management + PAS_INIT call) but
it is completely tractable now that SMC is proven open. NO HFI/GMU dependence.

### TZ-B.1 result (2026-11-12 22:19, patch 0126, sweettz=2): ZapFW blob rides the kernelcache intact
Zap shader SOURCE resolved. surya has Dynamic Partitions, so `vendor` lives inside `super` and is
not mountable from LineageOS recovery without lpdump (not present). Pulled from linux-firmware
instead: `qcom/sdm845/a630_zap.mbn` (NOT `qcom/a615_zap.mbn`, which 404s to an HTML redirect).
a618 and a630 are both a6xx-gen1 and share this image, same as they share a630_gmu.bin.
  file: 14256 bytes, ELF 32-bit LSB executable, QUALCOMM DSP6, statically linked
  host  len=14256 byte_sum=0x00125416 head=7f 45 4c 46 01 01 01 00 tail=00 00 00 d0 00 00 00 01
ELF program headers (parsed on host):
  ph[0] PT_NULL, filesz=0x94,  memsz=0           - ELF header + 3 phdrs (metadata part 1)
  ph[1] PT_LOAD, flags=0x02200000 (qf=0x02=HASH), paddr=0x6000, off=0x1000, filesz=0x1988
  ph[2] PT_LOAD, flags=0x08000007 (qf=0x08, bit27=RELOCATABLE), paddr=0x5000, off=0x3000,
        filesz=memsz=0x7b0, align=0x100000      - the only actually-loadable segment
Delivery: mirrors patch 0108's GmuFW path - `tools/surya-test4.sh --blob ZapFW=...` puts it in the
ADT, XNU reads it from /chosen/memory-map and maps with ml_static_ptovirt. NOT embedded in the
kernel binary, so swapping firmware needs no rebuild.
ON-DEVICE (4x, one per IOService::start pass, all identical):
  SWEET TZ: B.1 ZapFW pa=0x102514000 len=14256 byte_sum=0x00125416
  SWEET TZ: B.1 head  7f 45 4c 46  01 01 01 00
  SWEET TZ: B.1 tail  00 00 00 d0  00 00 00 01
All four values byte-identical to the host computation => the image survives zip -> kernelcache ->
ADT -> physmap with zero corruption.

### TZ-B.2 result (2026-11-12 22:29, patch 0127, sweettz=3): metadata blob is bit-perfect
Builds the PAS_INIT_IMAGE metadata exactly as mainline qcom_mdt_read_metadata does: the first
phdrs[0].p_filesz bytes (ELF header + phdr table) concatenated with the HASH segment's contents.
Hash segment located by (p_flags & QCOM_MDT_TYPE_MASK) == QCOM_MDT_TYPE_HASH, i.e. (7<<24) vs (2<<24).
  host:      file[0x0..0x94] + file[0x1000..0x2988] = 0x1a1c (6684) bytes
  host sha256: 89787cb2516348872f2653036260f3fb0ccc87d9c7e52d28e536c688a7d9027c
ON-DEVICE (4x, all identical):
  SWEET TZ: B.2 metadata ehdr_sz=0x94 hash_idx=1 h_off=0x1000 h_sz=0x1988 total=0x1a1c
  SWEET TZ: B.2 buf va=0xfffffe0008088000 len=6684
  SWEET TZ: B.2 sha256 89787cb2516348872f2653036260f3fb0ccc87d9c7e52d28e536c688a7d9027c
sha256 computed in-kernel via libkern SHA256_Init/Update/Final (works on SWEET thanks to patch 0023
wiring ccsha256_ltc_di directly, since there is no corecrypto kext). Buffer is a 4KB-aligned static
in __DATA so TZ-B.3 can hand its physical address straight to TrustZone with no re-copy.

### CI/tooling lessons from the 0126/0127 cycle (cost ~5 wasted runs, worth recording)
1. **A malformed patch is SILENTLY SKIPPED, not fatal.** The build logs
   `[warning] Skipping patch ... (already upstream, previously applied, or malformed)` and then
   succeeds, producing a kernel with none of the intended changes. The symptom on-device is simply
   "my new printf never appears". ALWAYS grep the build log for `Skipping.*<patch number>` before
   concluding the code is wrong.
2. **Two hand-written-diff failure modes caused it.** (a) A blank context line inside a hunk must be
   a single space; editors strip the trailing space, and git apply then reports "corrupt patch at
   line N" pointing at the NEXT hunk header. (b) The `@@ -a,b +c,d @@` counts must equal ctx+minus
   and ctx+plus. Added `tools/check-patch.py` (with `--fix`) to catch both.
3. **Validate before spending a CI run.** The xnu-buildtree artifact contains buildtree.tgz; extract
   it and `git apply --check` the candidate patch against /tmp/bt/xnu. Takes a second, and it also
   gives exact line numbers for anchoring new hunks.
4. **The workflow does not run on push** - it is workflow_dispatch only
   (`gh workflow run xnu.yml -R android-a5y7lte/ios-surya --ref surya`).
5. GitHub's macOS arm64 runner pool timed out ("job was not acquired by Runner of type hosted")
   on 3 of 7 attempts on 2026-11-12. Not a code problem; just re-fire. macos-14 is retired as of
   2026-11-02, so macos-15 is the only option.

### TZ-B.3 (IN FLIGHT, patch 0128, sweettz=4, CI run 43301977653): first write-side TrustZone call
Hands the B.2 metadata buffer's physical address to PAS_INIT_IMAGE so TZ can RSA-verify the zap
shader against the SoC's fused Qualcomm root key.
  function = SCM_FAST|SCM_64|SCM_SIP|SCM_CALL(2,1) = 0xc2000201
  arginfo  = 0x82 = QCOM_SCM_ARGS(2, QCOM_SCM_VAL, QCOM_SCM_RW)   [per mainline qcom_scm.c]
  x2 = PAS_GPU (13), x3 = ml_static_vtop(surya_zap_metadata)
Preconditions handled: buffer is statically allocated (physmap-backed DRAM TZ can read), and we
`dc civac` + `dsb sy` over it before the SMC because TZ runs with its own MMU/cache config and
would otherwise read stale DRAM. Falls back to a preemptible (non-FAST) call if FAST is refused.
EXPECT best: rc=0 -> TZ accepted the signature; proceed to TZ-B.4 (PAS_MEM_SETUP) and B.5
  (PAS_AUTH_AND_RESET), after which the 3D core is out of secure mode.
EXPECT informative: negative rc. The likely constraint is the metadata physical address - downstream
  Android passes a DT-declared carveout TZ has pre-whitelisted, and our physmap page may be outside
  it. Next attempt would be a 1MB-aligned page or a known SDM845/SM7150 zap window.
NOTE: nothing outside TZ's own PAS bookkeeping changes - no GPU/GMU registers, no Android partitions.

### TZ-B.3/B.4 results (2026-11-13/14, patches 0128/0129): PAS_INIT_IMAGE rejected, address ruled out
B.3 (sweettz=4, metadata in a static __DATA buffer at pa=0x102088000, high bank):
  PAS_INIT_IMAGE -> rc=-3145797, same from the fast (0xc2000201) and preemptible (0x42000201) calls.
B.4 (sweettz=5, metadata in the low-bank carve-out gpu_region@0x97715000):
  PAS_SHUTDOWN   -> rc=0, x0=0x0           *** first write-side TZ call that ever worked here ***
  carve-out write succeeded, no XPU violation, no reboot; read back 7f 45 4c 46
  PAS_INIT_IMAGE -> rc=-3145797 AGAIN, byte-identical.
Full x0 = 0x00000000ffcfffbb - upper 32 bits ZERO, so NOT a sign-extended SMC64 error. Magnitude
0x300045 is far outside Qualcomm's documented SCM space (-1..-12).
CONCLUSION: the physical address was never the problem. Confirmed independently below.

### *** THE BIG ONE: edi194/ios-fajita has our chip class working (2026-11-14) ***
Found by searching other ports. `oosexgang` is the HakiOS org ("sexagang"); the directly useful repo is
**edi194/ios-fajita** (OnePlus 6T, SDM845/a630) - the SAME a6xx-gen1 legacy path, the SAME a630_gmu.bin
and a630_zap files we use. Its NOTES-FAJITA.md is a working reference. Four findings, in order of value:

1. **rscc_control_ack staying 0 is NORMAL. Patches 0114-0124 chased a non-bug.** Verbatim from their
   notes: "rsc wake: ack=0 - the RSCC_CONTROL_ACK bit never came, while the sequencer reports idle;
   their code logs that and carries on, and everything after it still works (HFI up, firmware 1.7,
   TEST ACKed, GMU back in reset, SpringBoard boots)." Our code ALREADY logs-and-continues (0109
   line 71, 0114 line 233) - we were never blocked procedurally, we just misread the symptom. Eight
   patches and most of two sessions went into this. Do not reopen it.

2. **GX rail + SPTPRAC must come BEFORE HFI.** Their stage-2 order: CX/GX rail votes -> GDSCs ->
   clocks -> legacy flat GMU image -> SPTPRAC -> HFI v1. Ours went from the GMU image straight to
   HFI with the 3D core unpowered, and SURYA_NOTES line 1162 even logged sptprac_pwr_clk=0xd4 as
   "expected". a618 is a615-family so mainline marks it gmu->legacy exactly like a630. Their working
   register sequence (our byte offsets already match theirs):
       +0x8fe0 BOOT_SLUMBER_OPTION=0; +0x8fe4 GX_VOTE_IDX; +0x8fe8 MX_VOTE_IDX
       +0x14650 HOST2GMU_INTR_SET=1<<22, poll +0x14648 GMU2HOST_INTR_INFO for 1<<30, clear
       +0x204 GX_SPTPRAC_PWR_CTRL=0x778000, poll +0x14340 until (x & 0x38) == 0x28
   Implemented as G5-a, patch 0130, sweetgpu=18, vote indices as boot-args sweetgx=/sweetmx=.

3. **cmd-db matters and we have never read it.** Their PDC gfx.lvl is 0x30050, not the 0x30080 Linux
   hardcodes for a630 - "the same kind of per-device difference Bergamota's note mentions for a618".
   We hardcoded A618_PDC_ADDRESS_OFFSET=0x30090 from mainline XML. The ARC tables that give the GX/MX
   vote indices come from the same place (their phone: gfx 10 levels, mx 5, cx 8; index 3 at the
   257 MHz boot level). Reading cmd-db properly is the next real job.

4. **The zap needs the GPU POWERED** - it is their stage 7c, after cp hw_init and CP_ME_INIT, and
   HakiOS's step_zap_load() opens with `if (!cx_ready() || !core_is_on)`. We ran sweettz=4/5 with no
   sweetgpu at all, i.e. asked TrustZone to load a GPU shader onto a GPU that was switched off. That,
   not the address, is the most likely cause of rc=-3145797. Their successful call is byte-identical
   to ours in fn/arginfo/pas_id, and their metadata sits at pa=0x102501000 - ABOVE 4 GB, which
   independently confirms the DDR bank was a red herring.

Other ports worth knowing: dipa-studio/ios-sweet (same SM7150 SoC), qdizax-w/hakios-sm7125 (miatoll,
same Adreno 618), oosexgang/hakios-xnu-kernel + hakios-sm7325/mt6768/thor/dodge.

### OPEN: pmap_assert_free panic at ~50 s (2026-11-14, three reproductions)
Every sweetgpu boot tonight panics identically ~46-54 s in:
  panic(cpu 1 caller 0xfffffe00074767dc): pmap_assert_free: Found at least one mapping to
  0x1040XX000. First PTEP is a Kernel CPU mapping (pmap: 0xfffffe0007bf5730) @pmap.c:2811
Same caller, same tid 170, same backtrace; only the page (0x10402c000 / 0x10406c000) and timing move.
("handshake structure not initialized" underneath is a RED HERRING - fajita line 385 identifies it as
osfmk/kdp/output_stages/out_shmem.c:499, "no shared-memory debugger; harmless, not a second failure.")
The log ring does NOT survive it: after each panic the header still read "total 336413 bytes, flush #27",
byte-identical to the previous night's pull, so nothing from these boots reached UFS - we are flying
blind on G5-a's actual OOB/SPTPRAC result.
PRIME SUSPECT (predates 0130, from patch 0114): in sweet_gpu_g4d_hfi,
    uint64_t hfi_phys = kvtophys(hfi_kva);
    vm_offset_t hfi_unc = ml_io_map_wcomb((vm_offset_t)hfi_phys, ...);
hfi_kva is a KERNEL-ALLOCATED buffer, i.e. VM-managed DRAM. Mapping its physical address again through
the IO path creates a kernel mapping the pmap does not account for and that we never tear down; when
the VM later frees that page it finds the stray mapping and asserts. Every other ml_io_map we do is on
real MMIO (GMU/PDC/GPUCC/SMMU) or the low-bank carve-out, which are not VM-managed - this one is the
odd one out, and 0x1040xx000 is exactly where kernel allocations live.
NEXT: confirm whether sweetgpu=17 panics too (if yes, 0130 is innocent and this is a 0114-era bug).
Fix is to stop double-mapping: either ml_io_unmap before returning, or drop hfi_unc entirely and use
hfi_kva with explicit dc civac maintenance (patch 0128 already has sweet_dcache_clean_poc).

### Vendor GPU firmware retrieved (2026-11-14)
The `vendor` logical partition inside `super` is mapped as `/dev/block/dm-1` in recovery, but only in
some boot states - one survey showed no `/dev/block/mapper/` at all, a later one showed
`system -> dm-0`, `vendor -> dm-1`. No `lptools`/`lpdump`/`dmctl` on the device; when the nodes are
present, `mount -o ro /dev/block/dm-1 /mnt/vendor` is all that is needed (no LP metadata parsing).
Pulled to `research/fw/vendor/` (kept out of git, per AGENTS.md): `a618_gmu.bin` `a630_gmu.bin`
`a630_sqe.fw` `a615_zap.{mdt,b00,b01,b02,elf}`.

THREE DISTINCT GMU BLOBS - every boot up to tonight used the one the phone never ships:
  da8d9b1b  linux-firmware a630_gmu.bin  <- what research/fw/a630_gmu.bin was
  b07f9029  VENDOR a630_gmu.bin          <- different file from linux-firmware's
  620c483d  VENDOR a618_gmu.bin          <- correct blob for this silicon
`a615_zap.mdt` == `a615_zap.b00` + `a615_zap.b01` (verified with cmp), so the metadata blob for
PAS_INIT_IMAGE needs no hand assembly at all - hand the `.mdt` through as a payload blob and delete
the sha256 construction from patch 0127. The 6860-vs-6684 size gap against our TZ-B.2 build is NOT a
bug in our assembly: ELF hdr+phdrs is 148 bytes (== b00) either way, the rest is just a630's hash
segment differing from a615's. Our construction logic was right, the input firmware was wrong.

### FIXED (candidate): HFI queue-table size, patch 0138
Booting the a618 blob did NOT clear `HFI_CTRL_STATUS = 0xfe`, but it surfaced a new line:
`GMU firmware FAULTED (CM3_FAULT bit 23) processing our message`. That pointed at the table header.
`table->size` (dword 1, our `hfi->words`) is the size of the WHOLE queue table in dwords: the 6-dword
header PLUS every queue header. mxt writes `HFI_QTBL_HDR_DW + HFI_QUEUES * HFI_QHDR_DW` = 6 + 4*12 = 54.
Patch 0135 replaced the old (wrong) 210 with 6 - the bare header - while its own comment spelled out
"it is 6 + 3*12 = 42". Comment and code contradicted each other for three patches.
Declaring the table to end before its first queue header explains BOTH symptoms: CTRL_INIT finds no
queue to validate (parks at 0xfe) and the doorbell makes the firmware walk a queue header outside the
declared table (CM3_FAULT).

LEADS KILLED TONIGHT, do not reopen:
- `G4b firmware versions (from DTCM) core=0 power=0 hfi=0` is EXPECTED and means nothing. The version
  words are populated by the firmware at RUNTIME; G4b reads them with the core still in reset. Both
  vendor blobs are zero-filled at 0x7FE0 and 0x3FE0. The images are flat Thumb code (offset 0x08 is
  `f380 8808` = MSR MSP, r0; 0xe000ed08 = the M3's VTOR at 0x2c), NOT `{addr,size,type,value}` block
  tables, so the flat ITCM->DTCM load is correct.
- Register map is NOT the problem. Ours are GMU-base dword offsets, mxt's are GPU-base: add 0x1a800
  (0x6a000/4) and they are identical. ITCM 0x0c00->0x1b400, DTCM 0x1c00->0x1c400,
  HFI_CTRL_STATUS 0x5180->0x1f980, AHB_FENCE_RANGE_0 0x9311->0x23b11. All verified equal.
- `HFI_QTBL_ADDR`/`QTBL_INFO` ARE written, before `CM3_SYSRESET=0`, at the right IOVA (0x60100000).
- Early RPMh/PDC sequencer init DOES run at sweetgpu>=8 (log lines "G4d-j EARLY FULL a618 RPMH init").
  RSC/PDC microcode, match values and TCS banks all match mxt. RPMh ordering is not the bug.

METHOD LESSON (cost most of this session): grepping for a symbol NAME across the wrong file, or under
a name the other tree does not use, produced three confident wrong conclusions in a row
(`sweet_gpu.c` vs our `iokit/Kernel/arm/SweetGPU.cpp`; `rpmh_ucode` vs our `gmu_full_rpmh_init`).
Read the code. Also: a too-narrow log grep hid the RPMH lines entirely - `gmu|hfi|cm3|sptprac` does
not match "G4d-j EARLY FULL a618 RPMH init".

### 0138 RESULT: words=54 confirmed, HFI still 0xfe (2026-11-14)
Log reads `HFI hdr: version=0 words=54 first_queue=6 queue_words=12 queues=4/4` - the fix took - but
`hfi_ctrl_status=0x000000fe` and CM3_FAULT on GMU_INIT are unchanged. 0138 corrected a real bug (KGSL
`tbl->qtbl_hdr.size = sizeof(struct hfi_queue_table) >> 2` == header + all queue headers == 54) but it
was not the blocker. Keep it.

### KEY: mxt's HFI came up at sweetgpu=4, with NO GX rail and NO SPTPRAC
NOTES.md line 107 (their patch 0085, CI 39158876834): "GMU booted (51 us). HFI works: HFI_CTRL_STATUS 1,
HFI_VERSION_INFO 0 (v1). H2F_MSG_INIT ACK 0x0002047e ... GMU firmware 0x10110000 = 1.17".
Consequences, all verified against their source:
- `hfi_version=0` is NORMAL (v1). Never a symptom; stop reading it as one.
- HFI needs NO GX rail, NO SPTPRAC, NO full RPMh/PDC init. Confirmed on device: sweetgpu=10 (stage 1,
  none of those) gives the same 0xfe, no fault. So patch 0130's GX-rail-before-HFI is NEUTRAL, not a
  fix and not the cause. Stages 8/9 were solving a problem that does not exist.
- Their CBAR_S1_BYPASS_S2 == 0x1f300 and our cbar reads 0x0001f300; their SMRs are 0x80000005 /
  0x80000004 mask 0 and ours match exactly. SMMU stream matching is NOT the difference.

### Patch 0139: GMU belongs on SMMU context bank 0, not 1
Last verified difference from the working port. Theirs: `GMU_CB 0`, `GMU_ASID (GMU_CB+1) == 1`,
`CP_CB 1`, `CP_ASID 2` - GMU on bank 0, 3D core on bank 1. Ours had `GMU_CTX 1u` with the comment
"0 kept for the 3D core", i.e. the two banks swapped, AND derived the ASID from the bank index, so we
ran CB1/ASID1 - their bank for the CP with the GMU's ASID. 0139 sets GMU_CTX=0 and adds a separate
GMU_ASID=GMU_CTX+1, used for TTBR0[63:48] and TLBIASID. Leaves bank 1 free for the CP, as theirs does.
Their S2CR reads 0x300 (TRANS_CB(0)); ours read 0x301. CB0 is confirmed free on our device
(`cb[0] cbar=0 sctlr=0 M=0 ttbr0=0`).

If 0139 does not move CTRL_STATUS off 0xfe, STOP patching and instrument: mxt prints
`gpu_gmu_state("before start")` immediately before `CM3_SYSRESET=0`; add the same dump to ours and
diff the two register states side by side. Five straight "this looks like the fix" patches
(0133/0135/0136/0137/0138) all left 0xfe untouched.

### 0139 RESULT: s2cr=0x300 confirmed, HFI still 0xfe (2026-11-14)
`G4d-ctx readback smr=0x80000005 s2cr=0x00000300 smr2=0x80000004 s2cr2=0x00000300 cbar=0x0001f300
sctlr=0x00001027 (M=1) ttbr0=0x0001000104060000` - bank 0 with ASID 1, byte-identical to the working
port's SMMU state. `hfi_ctrl_status=0x000000fe` unchanged. Keep 0139 (the bank allocation now matches
mxt and leaves CB1 for the CP) but it was not the blocker.

SIX host-side configuration fixes have now each left 0xfe untouched: 0133 (both GMU SIDs), 0135 (queue
header fields), 0136 (KGSL VA layout), 0137 (WFI config), 0138 (queue-table size 54), 0139 (context
bank 0). Every one was a genuine mismatch against a working port, every one was correct, none mattered.
That pattern says the host-side table/register configuration is NOT where the fault is.

### Patch 0140: stop patching, make the firmware report on itself (G4d-k, diagnostics only)
No behaviour change. After the failed CTRL_INIT, dump:
1. THE DTCM VERSION WORDS, RE-READ AFTER THE CORE IS RELEASED. These are filled by the firmware at
   RUNTIME. G4b reads them with the core still in reset, which is why they printed 0 every single boot
   this session and why that zero was meaningless (both vendor blobs are zero-filled at 0x7FE0/0x3FE0;
   the images are flat Thumb code). Post-boot, mxt's working a618 reports core 0x10110000 == 1.17.
   NON-ZERO => firmware finished its own init, HFI is a host-side problem after all.
   ZERO       => firmware never gets that far; 0xfe is a symptom, and the real fault is upstream of
                 HFI entirely (clocks, RPMh, GBIF/AHB fencing, TCM retention).
2. fence_status / rpmh_power_state / cm3_cfg / intr_info at the moment of failure.
3. The four queue headers post-CTRL_INIT - did the GMU write to them at all?
4. The GMU's OWN LOG BUFFER, which we hand the firmware via PWR_COL_CP_MSG (GMU_IOVA_LOG 0x60300000)
   and have never once read back. Non-zero content there is the firmware telling us what it is doing.
Run at sweetgpu=10 (stage 1): mxt's HFI came up at their equivalent of that, and stage 1 is confirmed
to reproduce 0xfe here with no GX rail, no SPTPRAC and no fault.

### 0140 RESULT (2026-11-14): THE FIRMWARE DOES NOTHING. 0xfe is a symptom.
sweetgpu=10. After CM3_SYSRESET=0 the firmware writes 0xbabeface to CM3_FW_INIT_RESULT and then
performs NO observable work whatsoever:
  G4d-k DTCM versions POST-BOOT core=0x00000000 pwr=0x00000000 hfi=0x00000000
  G4d-k GMU log @ iova 0x60300000: 0 of 1024 dwords non-zero
  G4d-k q0..q3 status=1 start=0x60100?e0 type=0xa0? words=1024 rd=0 wr=0   <- exactly as WE wrote them
  G4d-k fence_status=0x00000000 rpmh_power_state=0x0000000f cm3_cfg=0x00000052 intr_info=0x00000000
The DTCM version words need NO bus access at all (internal TCM) and they are zero, so the firmware
stalls before doing any work of its own, not merely before reaching external memory. The GMU never
touched a queue header and never wrote one dword of its own log.
=> THE HOST-SIDE TABLE/REGISTER CONFIGURATION WAS NEVER THE FAULT. That is why six correct fixes
(0133/0135/0136/0137/0138/0139) each changed nothing. Stop looking at the HFI table.

ANOMALY THAT POINTS SOMEWHERE NEW: `cm3_cfg=0x00000052`, but the pre-reset block writes 0x4052, and
G4a reads 0x52 before any write. Bit 14 never stuck. Either it is read-only, or THE WRITE WAS DROPPED.

### Patch 0141: the AHB fence, and whether our writes stick at all (G4d-l, diagnostics)
In 40 patches we have never read or written GMU_AO_AHB_FENCE_CTRL (mxt GMU_REG(0x23b10), our
GMU_WORD(0x9310) - we define RANGE_0 0x9311 and STATUS 0x9313 but not CTRL 0x9310). A NON-ZERO
FENCE_CTRL means the fence is CLOSED and register writes to the GMU are SILENTLY DROPPED;
mxtpasontop selects ALLOW before touching core registers ("Do not issue more core reads if the
firmware closed its AHB access"). A closed fence would explain cm3_cfg, and if the pre-reset config
was dropped then the firmware booted with no queue table, no boot config and no log pointer - which
is exactly a firmware that writes its alive marker and then sits there.
0141 adds, with no behaviour change beyond selecting ALLOW as mxt does:
- fence ctrl/range0/range1/status BEFORE the config, and ALLOW + poll if ctrl is non-zero
- a readback of every register that decides whether the firmware can work: HFI_QTBL_ADDR (want
  0x60100000), QTBL_INFO (1), CM3_BOOT_CONFIG (2), CM3_CFG (0x4052), GENERAL_7 (1), HFI_SFR_ADDR
  (0x06018000), PWR_COL_CP_MSG (0x60300000), plus fence ctrl/status and RPMH_CTRL.
READ: if QTBL_ADDR reads back 0 the firmware never had a table and every host-side patch from 0133
on was correcting something the GMU could not see. If everything reads back correctly AND the fence
is already open, then the firmware has its full configuration and still does nothing, and the fault
is in what the GMU core itself needs to run - clocks, TCM retention, or the image load address.

### 0141 RESULT (2026-11-14): config is COMPLETE and VERIFIED, fence is OPEN, still 0xfe
  G4d-l AHB fence BEFORE ctrl=0x00000000 range0=0 range1=0 status=0
  G4d-l qtbl_addr=0x60100000 (want 0x60100000)  qtbl_info=1 (want 1)  boot_config=2 (want 2)
  G4d-l cm3_cfg=0x00000052 (want 0x4052)  general_7=1 (want 1)  sfr_addr=0x06018000 (want 0x06018000)
  G4d-l cp_msg=0x60300000 (want 0x60300000)  fence_ctrl=0  fence_status=0  rpmh_ctrl=0x00000f11
Every register the firmware needs reads back correct. The AHB fence was already OPEN, so nothing was
being dropped: CM3_CFG bit 14 is simply READ-ONLY on this silicon (everything else sticks exactly).
The fence theory is dead.

CORRECTION to the 0140 entry above: "the firmware does nothing" was too strong. 0xbabeface is the
BOOT-DONE marker the firmware writes at the END of its init, so init completes. The DTCM version
words were weak evidence - mxt's 1.17 comes from the H2F_MSG_FW_VER HFI REPLY (notes line 107: "H2F_MSG
_FW_VER ACK for seq 2 ... GMU firmware 0x10110000"), NOT from DTCM, so those words may simply never be
populated by this firmware. The log and queue headers being untouched is consistent with a firmware
that booted fine and refuses CTRL_INIT before it has any reason to write either.
ACCURATE STATEMENT: the GMU boots completely, its configuration is verified correct, and it
DELIBERATELY answers 0xfe to HFI_CTRL_INIT. Treat 0xfe as a firmware rejection code.

KGSL confirms our register semantics (adreno_a6xx_gmu.c, a6xx_gmu_hfi_start):
    gmu_core_regwrite(device, A6XX_GMU_HFI_CTRL_INIT, 1);
    if (timed_poll_check(device, A6XX_GMU_HFI_CTRL_STATUS, BIT(0), GMU_START_TIMEOUT, BIT(0)))
so bit 0 is the ack and 0xfe (bit 0 clear) is a real failure, not a misread. KGSL writes NOTHING
before CTRL_INIT, and mxt's hfi_start (their lines 1721-1745) is identical to ours. The HFI start
sequence is not the difference either.

### Patch 0142: is the firmware EXECUTING or WEDGED? (G4d-m, diagnostics)
The one question left that does not require guessing. The image is flat: ITCM (16 KiB) then DTCM
(16 KiB). Compare the live TCM against the GmuFW blob we loaded:
- DTCM CHANGED  => the firmware is executing (it wrote its own stacks/variables), so it is making a
  deliberate decision to reject CTRL_INIT, and the next thing to find is WHY it rejects - a firmware
  /protocol expectation, not a register.
- DTCM PRISTINE => it wrote the boot marker and wedged immediately, and the fault is in what the core
  needs to RUN: its clock (we set gmu rcg cfg=0x602 - compare against mxt), TCM retention, or the
  boot vector. Nothing we hand it matters.
- ITCM differing at all would mean the load address or image layout is wrong (it is code; it should
  not change).

### 0142 RESULT (2026-11-14): THE FIRMWARE IS EXECUTING, and it is version 1.8
  G4d-m TCM vs loaded image: ITCM 24/4096 dwords differ, DTCM 109/4096 differ, first diff at word 130
  G4d-m DTCM CHANGED => firmware IS executing (it wrote its own RAM)
  G4d-m dtcm[0] live 10080000 00003d69 00000000 0004122c | image 10080000 00003d69 00000000 00000000
So the GMU boots, RUNS, writes its own stacks/variables, and DELIBERATELY rejects CTRL_INIT. Not
wedged. The clock/retention/boot-vector branch is closed (and our GMU clock is identical to mxt's
anyway: GMU_RCG_CFG_200MHZ (6<<8)|2 == our GMU_CFG_200MHZ 0x602, same reg 0x1124, same UPDATE poll).

THE FIRMWARE VERSION LIVES AT DTCM WORD 0, NOT DTCM+0xff8. Our GMU_DTCM_VERSIONS read (and every
"DTCM versions" line in this log) has been pointing at the wrong place all session; KGSL's +0xFF8 must
be a later GMU generation. Versions at image offset 0x4000:
  vendor a618_gmu.bin      0x10080000 = 1.8   <- what we run; newest on this device
  vendor a630_gmu.bin      0x10070000 = 1.7   <- matches fajita's reported 1.7
  linux-firmware a630      0x10060000 = 1.6
1.17 is NOT obtainable from surya - that is mxt's device (newer vendor image). We already run the best
blob this phone has.

### REFERENCE PORT CORRECTION: use fajita (fw 1.7), not mxt (fw 1.17)
We are fw 1.8. fajita is a WORKING port on 1.7, one minor below us; mxt is 1.17, nine above. This
session matched mxt register-for-register when fajita is far closer to our firmware. Check fajita
FIRST from now on.

### Patch 0143: the legacy HFI queue IDs are sparse - 0135 broke them
Both working ports agree and we match neither:
  mxt (a618, 1.17): {0,10,1} {4,10,1} {5,40,1} {1,20,0}
                    = CMD, MSG (HFI_MSG_IDX_LEGACY), DBG (HFI_DBG_IDX_LEGACY), DSP0 DISABLED
                    -> types 0xa00, 0xa04, 0x2805, 0x1401
  fajita (a630, 1.7): num_queues 2, type = (10<<8) | (i ? 4 : 0), commented
                    "4: a630's legacy response queue"
  OURS (0135):      type = i | (10u << 8) -> 0xa00, 0xa01, 0xa02, 0xa03, ALL status 1
THE RESPONSE QUEUE IS ID 4, NOT 1. We labelled queue 1 as id 1, which is the DSP queue, and that one
must be DISABLED (status 0). So the GMU had no MSG queue to find - a firmware-visible protocol error,
which is exactly what gets answered with a rejection code rather than a hang.
0135 did this damage deliberately: its own comment reads "Our prio[] gave the debug queue 40, which is
not a value mainline ever writes" - it replaced a CORRECT prio table with a uniform value, reasoning
from mainline's NON-legacy a6xx_hfi_queue_init. This firmware is HFI v1 / legacy. 40 for DBG is right.
Queue body offsets are fine: mxt HFI_QUEUE_OFF(i) == 0xe0 + 0x1000*i == our HFI_QUEUE_AT(n).

### REPO SWEEP 2026-11-15: fajita's brg-port is 29 commits ahead, and their GPU COMPOSITES THE UI
Standing habit from here on: `git ls-remote --heads origin` in each reference clone every cycle, not
just `git fetch` on the branch we happen to have. The GitHub API is blocked for these repos in this
session (403, add_repo gated) but the git proxy serves public reads fine, so ls-remote + fetch works.
Branches we had never looked at:
- edi194/ios-fajita `brg-port` 67317a3 (2026-11-14, 29 commits past main) - a BERYLLIUM (Poco F1,
  sdm845) lineage: 0161-beryllium-focaltech-ft8719-touch, ios18-* patches.
- mxtpasontop/ios-sweet `main` fbf3a9c - older (2026-10-18) and about USB/CDC-ECM, not GPU. Their
  `gpu` branch has not moved since 2026-10-20 (stuck at 0098, CP ROQ reads 0). mxt is stuck LATER in
  the ladder than us but is not ahead on HFI.
fajita main (c8076bc, 2026-11-06) already carries 0146-gpu-zap, 0147-gpu-firstsubmit, 0150-gpu-ib
-submit .. 0166-gpu-tlb, and brg-port adds "Chlorophyll composites the UI on the Adreno 630"
(2026-11-10) and the QSEED3 hardware scaler. THEIR WHOLE GPU STACK WORKS, on firmware 1.7.

### THE BIG ONE: fajita DOES NOT PUT THE GMU BEHIND THE SMMU
NOTES-FAJITA.md, "Where the GMU's memory lives (patch 0110)":
  HFI_QTBL_ADDR is a 32-bit register and every address the kernel has is above 4 GB (the ADT starts
  at 0x100000000), so the HFI table and the log go into the low bank ... 0xb0000000 is plain DRAM
  that XNU never declares. It is mapped with ml_io_map, so the GMU sees the writes without cache
  maintenance. HFI: table header (6 words) + two queue headers (12 words each) at +0, queues at
  +0x1000/+0x2000 (a630 legacy: 2 queues, response queue type 4). Log: +0x8000, four pages.
and 0120 writes `queue[i].iova = GPU_SCRATCH_PA + GPU_SCRATCH_HFI + 0x1000 * (i + 1)` - RAW PHYSICAL
ADDRESSES. We built an entire GMU SMMU context (0133, 0134, 0139) and hand the firmware IOVAs at
0x60000000, and WE HAVE NEVER PROVEN THAT CONTEXT TRANSLATES: FSR 0x400 means nothing faulted, which
is equally consistent with no transaction ever reaching the bank - which is exactly our symptom (GMU
never reads the table, never writes its log, no fault).
Viable on surya for the same reason: mkadt.py --highmem gives XNU only the upper bank, so the entire
low bank is undeclared, and our own survey (NOTES line 197) puts every low carve-out between
0x85700000 and 0x9f800000+0x1e00000 (ends 0xa1600000). 0xb0000000 is plain untouched DRAM below 4 GB.
ALSO from their notes, worth checking on surya independently: sdm845 context banks are at
`qcom,gpu-offset 0x48000`, NOT 0x8000 - "so the earlier CB reads were of nothing". We compute
cb_base = numpage<<pgshift = 0x8000.

### table->size UNITS: the two working ports DISAGREE
- mainline a6xx_hfi_init and fajita 0120: BYTES. `table->size = sizeof(*table) + 2*sizeof(*queue)` = 120
- KGSL and mxt: DWORDS. `sizeof(struct hfi_queue_table) >> 2` = 54 for four queues
Both ports work, so the firmware tolerates one of them. 0144 stops mixing: bytes on the lowmem
(fajita) path, dwords on the SMMU (KGSL) path.

### Patch 0144: lowmem HFI, boot-arg sweetlowhfi=1 (A/B on one build)
GMU_LOWMEM_PA 0xb0000000, table at +0, queue bodies at +0x1000/+0x2000, log at +0x8000, 2 queues
(types 0xa00 and 0xa04 - which the 0143 legacy-id table already produces for nq=2), size in bytes,
ml_io_map'd so no cache maintenance, HFI_QTBL_ADDR and PWR_COL_CP_MSG given PHYSICAL addresses.
sweetlowhfi unset keeps the existing SMMU path exactly, so one kernel tests both:
  ARGS='sweetgpu=10'                 -> 0143 only (SMMU path, legacy queue ids)
  ARGS='sweetgpu=10 sweetlowhfi=1'   -> fajita addressing, no SMMU for the GMU

### CI LESSON: never trigger a build while one is in progress
Run 43645611500 (0143) was CANCELLED, not failed: triggering 43646199005 (0144) while it was still
building killed it. The workflow has a concurrency group that cancels in-progress runs. Either wait
for the run to finish, or batch the patches into one trigger - and remember that `gh run watch`
reporting "cancelled" with a clean "Applying patch" line means exactly this, not a patch problem.
No loss here because 0144 is boot-arg gated, so the one surviving build tests both paths.

## *** HFI IS ALIVE (2026-11-15 00:20) - hfi_ctrl_status = 0x00000001 ***
Run 43646199005, `ARGS='sweetgpu=10'` (stage 1, SMMU path):
  158: G4d-c HFI hdr: version=0 words=54 first_queue=6 queue_words=12 queues=4/4; q0 type=0xa00 ...
  159: G4d-c HFI table @ iova 0x60100000: 4 queues (q0=0x601000e0 q1=0x601010e0)
  169: G4d-d hfi_ctrl_status=0x00000001 hfi_version=0x00000000 gmu2host_intr=0x00000000 fw=0xbabeface
THE FIX WAS 0143: the legacy HFI queue IDs. Queue 1 must be id 4 (MSG / response queue), not id 1
(the DSP queue, which must be disabled). Patch 0135 had broken this by replacing a correct prio[]
table with a uniform `i | (10 << 8)`, reasoning from mainline's NON-legacy a6xx_hfi_queue_init. The
GMU had no MSG queue to find and rejected CTRL_INIT with 0xfe for three sessions.
`hfi_version=0` is CORRECT and not a symptom - mxt's working log reads the same ("HFI_CTRL_STATUS 1,
HFI_VERSION_INFO 0 (v1)"). We are now at their 0085 milestone.

### A/B RESULT: surya's GMU DOES use the SMMU - keep our context, do NOT adopt fajita's addressing
Same kernel, two boot-args:
  sweetgpu=10                 -> hfi_ctrl_status 0x00000001                      WORKS
  sweetgpu=10 sweetlowhfi=1   -> 0x00000000, gmu2host_intr 0x00800000 (CM3_FAULT) FAILS
  (147: G4d-n LOWMEM HFI table pa=0xb0000000 kva=0xfffffe3ff9520000 log pa=0xb0008000, 2 queues, NO SMMU
   149: G4d-c HFI table @ PHYS 0xb0000000: 2 queues (q0=0xb0001000 q1=0xb0002000))
So the GMU SMMU context WAS translating all along and 0133/0134/0139 were real fixes, not wasted
work - the SMMU was never the problem, and "FSR 0x400, no fault" meant what it said. fajita's
physical-address scheme is specific to sdm845/their GMU; on SM7150 the GMU faults on untranslated
low-DRAM addresses. sweetlowhfi stays OFF by default; keep the code for reference only.
Corollary: 0144's byte-vs-dword table->size question is moot for us - the SMMU path uses KGSL dwords
(54) and that is what works here.

### NEXT: G4d-e, sweetgpu=11 (no rebuild) - send H2F_MSG_INIT on q0, poll q1
mxt's working ack for comparison: H2F_MSG_INIT ACK 0x0002047e (id 126, 4 dw, type V1 ACK), seq 1,
error 0; then H2F_MSG_FW_VER seq 2 error 0. After that their CMD queue read=write=7, MSG queue
read=write=8. Then the ladder is cmd-db ARC levels -> CP memory/ring/SQE -> zap (a615_zap.mdt is
already on disk and needs no hand-built metadata) -> CP_SET_SECURE_MODE 0 -> first submit.

## *** HFI HANDSHAKE SUCCEEDED (2026-11-15 00:28) - MSG_INIT ACKED ***
`ARGS='sweetgpu=11'` (stage 2, G4d-e), run 43646199005:
  186: G4d-e send GMU_INIT on q0 and poll q1 for the GMU's ack
  188: G4d-e wrote GMU_INIT hdr=0x00100501 at q0[w=0], new write=8 (padded 5->8 dwords)
  189: G4d-e intr_info=0x00800001 hfi_status=0x00000001 hfi_version=0x00000000 q1[r=0 w=4]
  190: G4d-e q1 ack hdr=0x0002047e (id=0x7e size=4 type=2) dw1=0x00100001 dw2=0x00000000 dw3=0x10080000
  191: G4d-e *** HFI HANDSHAKE SUCCEEDED *** (status 0x00000001, q1_write=4)
`hdr=0x0002047e` is BYTE-IDENTICAL to mxt's working ack (id 126, 4 dw, type V1 ACK), dw2 (error) = 0,
and dw3=0x10080000 confirms firmware 1.8 - the same value DTCM word 0 holds, so that reading was right.
All four queue types now match mxt exactly: 0xa00 / 0xa04 / 0x2805 / 0x1401 with q3 status 0.
intr_info bit 0 = MSGQ (mainline A6XX_GMU_GMU2HOST_INTR_INFO_MSGQ), i.e. "a message is waiting" - that
is the ack notification, not an error.

OPEN: CM3_FAULT (bit 23) is set AFTER a clean ack with error 0. The dump region IS mapped
(gmu_map[] carries GMU_IOVA_DUMP at GMU_BUF_DUMP_SZ) and the MSG_INIT payload matches mxt's
{ hdr, 0, GMU_VA_DUMP, GMEM_DUMP_SIZE, GMU_COLD_BOOT } exactly, so the leading theory is simply that
we stop mid-sequence: mxt goes MSG_INIT -> FW_VER -> PERF_TBL -> BW_VOTE_TBL -> TEST without pausing.
0145 tests that by sending the next message.

ALSO FIXED in 0145: the G4d-e post-ring message claimed "nonzero fault bits => SMMU translation fault"
for ANY non-zero FSR. FSR bit 10 (0x400) is the FORMAT field (AArch64) and mxt's working log carries
the same 0x400; the real fault bits are 0x3f. That wording is how 0x400 got misread as a second
failure across several sessions - 0133 corrected one site and missed this one.

### Patch 0145: H2F_MSG_FW_VER (seq 2), the second message of the v1 start
Two dwords: hdr (id 0x05, size 2, seq 2) + 0x10080000, exactly as mxt sends. Prints the ack, the error
word and the decoded version. Reads either:
  "TWO MESSAGES ACKNOWLEDGED - the v1 HFI protocol is running"  -> go on to the tables
  "FW_VER got no answer; MSG_INIT acked but the protocol stops there" -> the CM3_FAULT is real and
  blocking, and that is the next thing to chase.
NEXT AFTER THAT: gpu_dcvs_votes (cmd-db parse: gfx.lvl 0x30050, mx.lvl 0x30010, cx.lvl 0x30000) feeding
H2F_MSG_PERF_TBL + H2F_MSG_BW_VOTE_TBL + H2F_MSG_TEST, which completes a6xx_gmu_hfi_start. Then the
GX rail (0130, already working) and the CP ladder.

### 0145 RESULT (2026-11-15 00:44): FW_VER unanswered - and it exposed TWO real bugs
  192: G4d-e FW_VER sent hdr=0x00200205 at q0[w=8]; q1[w=4->4] intr=0x00000000
  193: G4d-e FW_VER got no answer; MSG_INIT acked but the protocol stops there
  195: ... fsr=0x00000400 ... (no fault bits; 0x400 is FORMAT=AArch64, which is normal)   <- fix works
The CM3_FAULT on line 194 comes from the MSG_INIT poll (intr_info=0x00800001), not the FW_VER poll
(vintr=0): the M3 crashed right AFTER writing a correct ack. Two causes, both ours:

1. THE H2F MESSAGE IDS WERE WRONG ALL ALONG. From mxt/KGSL:
     H2F_MSG_INIT 0   H2F_MSG_FW_VER 1   H2F_MSG_BW_VOTE_TBL 3   H2F_MSG_PERF_TBL 4   H2F_MSG_TEST 5
   We sent id 1 as "GMU_INIT" - id 1 is FW_VER. So every run has been sending FW_VER with a 5-dword
   MSG_INIT payload attached, and the log says so plainly in hindsight: the ack echoed id 1
   (dw1=0x00100001) and returned a VERSION in dw3 (0x10080000), which is FW_VER's reply, not
   MSG_INIT's. The firmware answered the id we asked for and then faulted on the oversized body.
   0145's own "FW_VER" used id 5, which is H2F_MSG_TEST. Header layout is otherwise identical to
   mxt's MSG_HDR: id bits 7:0, dw 15:8, type 19:16 (mxt sends no seq; ours sets bits 20+, and the
   firmware echoed it happily, so seq is not the problem - left alone to change one thing at a time).

2. WE NEVER DRAINED THE RESPONSE QUEUE. mxt's hfi_read ends with
     gm_wr(hfi_qh(q, QH_READ_INDEX), rd);
   and every log of ours reads `q1[r=0 w=4]` - read never moved. From the GMU's side the queue it
   must write into is still occupied, which is exactly "answers once, then silent".

### Patch 0146: correct H2F ids (INIT=0, FW_VER=1, TEST=5) + advance queue[1].read
NEXT SESSION: boot `ARGS='sweetgpu=11'` on run 43650… and look for a REAL MSG_INIT ack (id 0 echoed,
error 0) followed by a FW_VER ack, i.e. "TWO MESSAGES ACKNOWLEDGED", and for CM3_FAULT to be GONE
from intr_info. After that: gpu_dcvs_votes (cmd-db: gfx.lvl 0x30050, mx.lvl 0x30010, cx.lvl 0x30000)
-> H2F_MSG_PERF_TBL (id 4) + H2F_MSG_BW_VOTE_TBL (id 3) + H2F_MSG_TEST (id 5) completes
a6xx_gmu_hfi_start; then GX rail (0130, works) and the CP ladder.

### 0146 RESULT (2026-11-15 01:00): REAL MSG_INIT ACKED, and the fault narrows to the SECOND L3 TABLE
  188: G4d-e wrote GMU_INIT hdr=0x00100500 at q0[w=0]   <- id 0 at last, the actual MSG_INIT
  189: G4d-e intr_info=0x00800001 hfi_status=0x00000001 q1[r=0 w=4]
  190: G4d-e q1 ack hdr=0x0002047e (id=0x7e size=4 type=2) dw1=0x00100000 dw2=0x00000000 dw3=0x0e550e55
  191: G4d-e drained q1: read advanced 0 -> 4            <- drain works
  193: G4d-e FW_VER sent hdr=0x00200201 ...; q1[w=4->4] intr=0x00000000
  194: G4d-e FW_VER got no answer
MSG_INIT acks with error 0 and dw1 echoing id 0; dw3 is 0x0e550e55, not the 0x10080000 we used to get,
confirming we had been receiving FW_VER's reply all along. Both 0146 fixes are good. BUT CM3_FAULT is
still set in the SAME poll as the ack (0x00800001 = MSGQ bit 0 + CM3_FAULT bit 23), and FW_VER is
still unanswered - the M3 acks and crashes.

STRONG NEW LEAD - IT IS THE SECOND L3 TABLE (l3b):
  l3a: dummy 0x60000000, HFI 0x60100000   -> GMU READS our queue table and WRITES acks through it. WORKS.
  l3b: dump  0x60200000, log 0x60300000   -> NOT ONE GMU WRITE, ever, in any boot this session.
The log reading "0 of 1024 dwords non-zero" every single run is the same fact seen from another angle.
MSG_INIT's dbg_buffer_addr points at 0x60200000, i.e. INTO l3b, so the firmware acks and then faults
writing its debug buffer through an L3 table that may never have been wired correctly.
Index maths all look right on paper (l2 idx (iova>>21)&0x1ff: 0x100 for l3a, 0x101 for l3b; l3 idx
(iova>>12)&0x1ff: 0 and 0x100 within each), so the next step is to TEST, not to re-derive:
1. CHEAPEST: send MSG_INIT with dbg_buffer_addr = 0 and dbg_buffer_size = 0. KGSL permits 0 (no debug
   buffer). Our own code comment says "dbg_buffer_addr - was 0, i.e. iova 0" - it was 0 before I
   changed it. If CM3_FAULT disappears and FW_VER answers, l3b is the bug and nothing else is.
2. Then either fix l3b, or sidestep it: move dump+log into the SAME 2 MB block as the HFI region so
   every GMU buffer lives in l3a (needs the 1 MiB slot layout to change, GMU_IOVA_DUMP/LOG -> e.g.
   0x60120000 / 0x60130000).
3. Add a readback of the l3b PTEs next to the existing G4d-ctx readback so this is observable.

### Patch 0147: STOP PADDING THE HFI MESSAGES (and the l3b theory was wrong)
First, the l3b lead from last night does NOT hold up: the page tables are correct on paper. L1[1]
covers 0x40000000-0x7fffffff; within it l2[0x100] -> l3a covers 0x60000000-0x601fffff and l2[0x101]
-> l3b covers 0x60200000-0x603fffff, and the l3 indices come out 0 (dummy), 0x100 (HFI) in l3a and
0 (dump), 0x100 (log) in l3b, all right. The log reading "0 of 1024" is most likely just the firmware
having no reason to log yet, not a broken mapping. Dropped.

THE REAL BUG - OUR OWN PADDING. We wrote a 5-dword MSG_INIT and then advanced the write index by 8,
filling q0[5..7] with 0xfafafafa, commented "pad to 4-dword slot boundary (HakiOS/vendor)". That was
an assumption and there is no padding anywhere in the protocol. mxt's hfi_write, straight from KGSL:
    for (i = 0; i < n; i++) { gm_wr(base + 4*wr, msg[i]); wr = (wr + 1) % HFI_QUEUE_DW; }
    gm_wr(hfi_qh(q, QH_WRITE_INDEX), wr);
- exactly n dwords, write index = n. With write 3 dwords past the message the GMU reads our 5 dwords,
advances read to 5, sees read != write, and parses q0[5] = 0xfafafafa as the next HEADER: size field
0xfa = 250 dwords of garbage. A malformed message immediately after a valid one, which is precisely
the symptom: correct ack with error 0, CM3_FAULT in the SAME poll, nothing answered afterwards.
mxt's receiver carries the matching guard ("bad message 0x%08x at %u; queue dropped"); the GMU
firmware faults instead of skipping.
0147 advances write by exactly 5 (MSG_INIT) and exactly 2 (FW_VER). Also adds `sweetnodbg=1` to send
dbg_buffer_addr/size as 0 (KGSL permits it), so the dump-region question can still be A/B'd on the
same build if the padding fix is not enough.
TEST: ARGS='sweetgpu=11' -> expect MSG_INIT ack, NO CM3_FAULT, then a FW_VER ack and
"TWO MESSAGES ACKNOWLEDGED". If CM3_FAULT persists, retry with sweetnodbg=1 (no rebuild).

## *** 0147 RESULT (2026-11-15 19:41): THE v1 HFI PROTOCOL IS RUNNING ***
  188: G4d-e wrote GMU_INIT hdr=0x00100500 at q0[w=0], new write=5 (5 dwords, unpadded)
  189: G4d-e intr_info=0x00000001 hfi_status=0x00000001 q1[r=0 w=4]      <- CM3_FAULT GONE
  190: G4d-e q1 ack hdr=0x0002047e ... dw2=0x00000000 dw3=0x0e550e55     <- MSG_INIT, error 0
  191: G4d-e drained q1: read advanced 0 -> 4
  193: G4d-e FW_VER sent hdr=0x00200201 at q0[w=5]; q1[w=4->8] intr=0x00000001
  194: G4d-e FW_VER ack hdr=0x0012047e ... err=0x00000000 ver=0x10080000 -> 1.8 step 0
  195: G4d-e *** TWO MESSAGES ACKNOWLEDGED - the v1 HFI protocol is running ***
THE PADDING WAS THE WHOLE REMAINING FAULT. intr_info went 0x00800001 -> 0x00000001: MSGQ only, no
CM3_FAULT. Two messages, both error 0, queue indices advancing (q1 4 -> 8), firmware confirming 1.8
step 0 over HFI. Four bugs in the HFI path were all ours: queue ids (0143), table size (0138),
message ids + undrained q1 (0146), padded write index (0147).

### Patch 0148: cmd-db ARC levels (G5-b, read-only)
a6xx_gmu_hfi_start has three messages left - PERF_TBL (id 4), BW_VOTE_TBL (id 3), TEST (id 5) - and
the perf table is built from RPMh ARC voltage levels for gfx.lvl / mx.lvl / cx.lvl. Those live in the
cmd-db that firmware leaves in reserved RAM, which we had never read.
Deliberately a MINIMAL reader: mxt's sweet_rpmh.c is 645 lines because it also drives the RSC/TCS rail
machinery, and our own notes (line 1156) record that the GPU track does not need those rails - the GMU
runs on the CX GDSC we already power. So we take the database only:
  locator 0x0c3f000c -> pa at +0, size at +4; header version +0 (==1), magic +4 (0x0c0330db),
  flags +140 (bit 0 clear); 8 slave headers at 8+16*i; 24-byte entries, addr +16, aux len +20,
  aux off +22; ARC slave id 3 and (addr >> 16) must also be 3; levels are LE uint16 at aux + 2k.
Also prints the speed bin from the live fuse against the OPP table. sweet (Redmi Note 10 Pro) is the
SAME SM7150-AC / Adreno 618 as surya, and our own G1 read already put this device on bin 0xa7, which
is in mxt's table: { 0xa7, 8, { 0, 180, 267, 355, 430, 565, 650, 800 } } - so the OPP ladder is
probably reusable as-is, but it is printed and checked rather than trusted.
Runs automatically after the handshake, so the same ARGS='sweetgpu=11' exercises it. Nothing is voted.
READ: gfx.lvl should report addr 0x30050 (our notes line 1981: mxt's PDC gfx.lvl is 0x30050, not
Linux's 0x30080), mx.lvl 0x30010 and cx.lvl 0x30000 - the last two are PDC TCS addresses patch 0124
already programs. Levels are the VLVL corners the perf table needs.

## 0148 RESULT (2026-11-15 20:06): cmd-db PARSED, first try
  197: G5-b speed bin 0xa7 (fuse 0x14e68410): 8 levels, top 800 MHz
  206: G5-b cmd-db locator 0x0c3f000c -> pa=0x85f20000 size=0x1078
  207: G5-b cmd-db version=0x1 magic=0x0c0330db checksum=0x00000000 flags=0x0
  208: G5-b gfx.lvl addr 0x30050 (NOT one of our PDC TCS addresses), 9 levels: 0 16 64 128 192 256 320 384
  209: G5-b mx.lvl  addr 0x30010 (a PDC TCS address we already use), 5 levels: 0 16 192 320 384
  210: G5-b cx.lvl  addr 0x30000 (a PDC TCS address we already use), 7 levels: 0 16 64 128 192 256 384
gfx.lvl is 0x30050, exactly as the notes predicted (mxt's value, not Linux's 0x30080). gfx.lvl printing
"NOT one of our PDC TCS addresses" is EXPECTED, not a bug: patch 0124's third TCS entry is 0x30090,
which mxt also uses and labels "KGSL, unnamed". The OPP ladder from the live fuse matches mxt's bin
0xa7 entry exactly, confirming sweet (Redmi Note 10 Pro) and surya are the same SM7150-AC / Adreno 618.
NOTE: gfx.lvl has 9 levels but no VLVL 48 (the 180 MHz corner). That is fine - arc_vote_tbl takes the
first primary index whose level COVERS the request, so 48 resolves to index 2 (VLVL 64).

### REPO SWEEP 2026-11-15 (wider: discovery, not just known clones)
Known clones unchanged: fajita main c8076bc / brg-port 67317a3, mxt gpu e3ca66d / main fbf3a9c.
GitHub's API is gated in this session (403) and github.com web fetches rate-limit quickly, but
`git clone` / `git ls-remote` through the git proxy work fine - use those.
NEW, and the important one: *** yavuzhanozyer/hakios-xnu-kernel *** (main c82aa71, 2026-11-12, and a
branch claude/poco-x3-nfc-updates-y09ml2 at the same commit) - ACTIVELY WORKING ON SURYA (wcn3990 WiFi
through 2026-11-12) and it carries drivers/gpu/hakios.adreno.c, a COMPLETE staged Adreno 6xx ladder
that ends at step 22, "commands a picture filled with three colours, and shows it on the panel":
  16 starts the message queues (HFI)        17 the tables + power the 3D core, then read its registers
  18 the 3D core's context, ring, SQE       19 TrustZone loads the zap shader
  20 the core's registers, CP + first cmd   21 out of secure mode, write a word into a page of ours
  22 a three-colour picture on the panel
Their driver targets a660 (fw/a660_gmu.bin, speeds 315/450/550 MHz) so its HFI is v2 - their perf
table is {vote, acd, khz} triples where ours is v1 {vote, khz} pairs - so mxt stays the reference for
LAYOUT. But it independently confirms: HFI_PERF_TABLE == 4 (our id 4 is right); the vote encoding
(their rail_vote: `rail[at] << 16 | with << 8 | at`, identical to mxt's ARC_VOTE); and that Linux gets
by with only the "off" bandwidth vote (adreno_7c3_build_bw_table), so our bw_level_num=1 table with
everything else zero is correct rather than a shortcut.
BANK FOR AFTER THE TABLES: the core OOB is a DIFFERENT one from our 0130 boot_slumber OOB -
GMU_CORE_REQUEST = bit 30 of host2gmu_intr_set, GMU_CORE_GRANTED = bit 31 of gmu2host_intr_info
(a6xx_gmu_oob_set). Their CP offsets, for a GPU block base that differs from ours (0x03d00000 vs our
0x5000000): RBBM_STATUS word 0x0210, RBBM_INT_0_STATUS 0x0201, RBBM_CLOCK_CNTL 0x00ae, CP_RB_BASE 0x0800.
Other repos checked and NOT ahead: ssttnd/ios-a71 (Galaxy A71, same SM7150) has NO GPU work at all -
"no GPU, everything drawn by the CPU at 20-30 fps", patches 0001-0069 with nothing GPU-related, though
it does ship an a618_gmu.bin in the repo root worth version-comparing. DC28088/hackios-sweet,
CrackerCat|zeroninevibedslop|dipa-studio/UniXNU-sweet, LMasterPiec3/ios-sweet, ersascape|dipa-studio/
ios-extra, marnov999/ios26-sweet - mostly forks/mirrors of ios-sweet or UniXNU; not surveyed in depth.

### Patch 0149: PERF_TBL + BW_VOTE_TBL + TEST - the rest of a6xx_gmu_hfi_start
- gx_corners (MHz -> VLVL: 180/48 267/64 355/128 430/192 565/256 650/320 800/384 825/416), gx_vlvl(),
  arc_vote_tbl() (ARC_VOTE(pri, sec, vlvl) = vlvl<<16 | sec<<8 | pri), votes built from the live fuse
  bin and the cmd-db levels, all printed before anything is sent.
- sweet_hfi_cmd(): one generic send+ack with the discipline 0146/0147 established - exactly n dwords,
  write advanced by exactly n, ring, poll, then DRAIN q1 (read = write). Fails loudly on timeout, on a
  non-zero error word, or if CM3_FAULT appears.
- PERF_TBL id 4 (gx_levels, 2 cx levels, then {vote, khz} pairs), BW_VOTE_TBL id 3 (bw_level_num 1,
  rest zero), TEST id 5. Sequence numbers continue 3, 4, 5 after MSG_INIT's 1 and FW_VER's 2.
Runs automatically after the handshake: same ARGS='sweetgpu=11'.

## ***** a6xx_gmu_hfi_start COMPLETE (2026-11-15 20:28) - THE GMU HALF OF THE GPU IS DONE *****
`ARGS='sweetgpu=11'`, run 43745340057. Five messages, every one err=0, intr 0x00000001 throughout
(MSGQ only, never CM3_FAULT), q1 advancing 4 -> 8 -> 12 -> 16 -> 20:
  190: MSG_INIT      (seq 1) ack hdr=0x0002047e dw2=0x00000000 dw3=0x0e550e55
  194: FW_VER        (seq 2) ack hdr=0x0012047e err=0 ver=0x10080000 -> 1.8 step 0
  221: PERF_TBL      (seq 3) ack hdr=0x0022047e err=0 q1[8->12]
  222: BW_VOTE_TBL   (seq 4) ack hdr=0x0032047e err=0 q1[12->16]
  223: TEST          (seq 5) ack hdr=0x0042047e err=0 q1[16->20]
  224: *** a6xx_gmu_hfi_start COMPLETE ... Next: core OOB + the CP ladder ***
The votes, computed from the live fuse bin 0xa7 and the cmd-db levels, and ACCEPTED by the firmware:
  gfx.lvl full list: 0 16 64 128 192 256 320 384 416  (9 levels; mx.lvl 0 16 192 320 384;
                                                       cx.lvl 0 16 64 128 192 256 384)
  GX 0: 0 MHz   VLVL 0   -> 0x00000000 (gfx 0, mx 0)
  GX 1: 180 MHz VLVL 48  -> 0x00400202 (gfx 2, mx 2)   <- 48 is absent from gfx.lvl and correctly
  GX 2: 267 MHz VLVL 64  -> 0x00400202 (gfx 2, mx 2)      resolves to the COVERING index 2 (VLVL 64)
  GX 3: 355 MHz VLVL 128 -> 0x00800203 (gfx 3, mx 2)
  GX 4: 430 MHz VLVL 192 -> 0x00c00204 (gfx 4, mx 2)
  GX 5: 565 MHz VLVL 256 -> 0x01000305 (gfx 5, mx 3)
  GX 6: 650 MHz VLVL 320 -> 0x01400306 (gfx 6, mx 3)
  GX 7: 800 MHz VLVL 384 -> 0x01800407 (gfx 7, mx 4)
  CX 0: 0 MHz VLVL 0 -> 0x00000000 ; CX 1: 200 MHz VLVL 48 -> 0x00400202
Confirms for good: v1 perf table is {vote, khz} PAIRS (not the v2 {vote, acd, khz} triple);
bw_level_num=1 with everything else zero is accepted; ARC_VOTE = vlvl<<16 | sec<<8 | pri.

### WHERE THE GPU STANDS
DONE: clocks, CX power, SMMU alive, GMU fw -> TCM, GMU boots (0xbabeface), GMU SMMU context
(CB0/ASID1, s2cr 0x300), HFI queue table, HFI_CTRL_INIT acked (0x1), cmd-db parsed, and the whole
five-message a6xx_gmu_hfi_start. The GX rail + SPTPRAC (0130) also work, though HFI does not need them.
NEXT, in order:
1. core OOB - and it is NOT the boot_slumber OOB that 0130 uses. From yavuzhanozyer/hakios-xnu-kernel
   (a6xx_gmu_oob_set): GMU_CORE_REQUEST = bit 30 of host2gmu_intr_set, GMU_CORE_GRANTED = bit 31 of
   gmu2host_intr_info. Then the 3D core's registers can be read - RBBM_STATUS is the first real sign.
2. the 3D core's own SMMU context + ring buffer + SQE microcode (a630_sqe.fw, already pulled to
   research/fw/vendor/). mxt's 0093-0098 are the reference; their CP ROQ reads 0 is where THEY are stuck.
3. zap shader: a615_zap.mdt straight through to PAS_INIT_IMAGE (mdt == b00+b01, no hand-built
   metadata), with the GPU powered this time - the earlier -3145797 was sdm845's a630_zap.mbn sent
   with the core unpowered.
4. CP_SET_SECURE_MODE 0, CP first command, first submit.

### Patch 0150: G6-a - the gpu OOB and the first read of the 3D core (sweetgpu=18)
CORRECTION to the two entries above: the core OOB is NOT bit 30 / bit 31 on this GPU. That pair is
the non-legacy numbering in yavuzhanozyer's a660 driver. For the a615 family (a618 included) the
OOB bits are set BIT(req + 16), ack BIT(req + 24): GPU is req 0 -> set bit 16, ack bit 24;
BOOT_SLUMBER is req 6 -> 22 / 30 (what 0130 already uses). mainline a6xx_gmu_oob_bits and mxt's
gmu_oob_set agree. Clearing an OOB is a write of BIT(req + 24) to HOST2GMU_INTR_SET.
Order, matching mainline's legacy path and mxt: GX rail vote (boot_slumber OOB) + SPTPRAC BEFORE HFI
(stage 9 already does this), the five-message hfi start, THEN the gpu OOB, then core registers.
0150 adds, only at stage >= 9 and only after "a6xx_gmu_hfi_start COMPLETE":
- gpu OOB request, 200 ms poll for bit 24
- gx_gdscr / SPTPRAC / RPMH_POWER_STATE report; core registers are touched ONLY if the OOB is acked
  AND gx_gdscr has PWR_ON (bit 31) - an unpowered core is a bus error, not a zero
- RBBM_STATUS (0x210), RBBM_INT_0_STATUS (0x201), CP_SQE_CNTL (0x808), CP_SQE_INSTR_BASE (0x830),
  and one CP_SCRATCH_REG0 (0x883) write/readback/restore. SECVID_TRUST_CNTL is deliberately not read
  (the core is in secure mode until the zap runs).
- the OOB stays held for the next rung.
Also: sweetgx/sweetmx now DEFAULT to 2/2 (the cmd-db vote for the 180 MHz boot level is gfx idx 2,
mx idx 2), so the boot-args are no longer needed.
TEST: ARGS='sweetgpu=18'. Expect the same five acks, then "gpu OOB ACKNOWLEDGED ... PWR_ON" and
"THE ADRENO 618 3D CORE IS POWERED AND ANSWERING".

## ***** 0150 RESULT (2026-11-15 21:55): THE ADRENO 618 3D CORE IS POWERED AND ANSWERING *****
`ARGS='sweetgpu=18'` (no sweetgx/sweetmx needed), run 43752965344:
  171: G5-a gfx_rail_on: GX_VOTE_IDX=2 MX_VOTE_IDX=2 (the new defaults)
  172: G5-a OOB boot_slumber acknowledged (INTR_INFO 0x40000000, SPTPRAC 0x00000028)
  198-232: all five HFI messages acked err=0 with the rail voted first; a6xx_gmu_hfi_start COMPLETE
  234: G6-a gpu OOB ACKNOWLEDGED (intr_info 0x01000001) gx_gdscr=0xf8222000 (PWR_ON) sptprac=0x28 rpmh_power_state=0x0
  236: G6-a RBBM_STATUS=0x00000001 RBBM_INT_0_STATUS=0x00000000
  237: G6-a CP_SQE_CNTL=0x00000000 CP_SQE_INSTR_BASE=0x00000000
  238: G6-a CP_SCRATCH_REG0 0x00000000 -> wrote 0x5a5a1234 -> read 0x5a5a1234 (THE 3D CORE TAKES WRITES)
First access to the 3D core ever. gpu OOB is bit 16 / ack bit 24 (confirmed on device), GX GDSC went
0x00222001 -> 0xf8222000 (PWR_ON), RPMH_POWER_STATE left slumber (0xf -> 0x0). RBBM_STATUS 0x1 and
SQE control/base at cold zero is the expected state of a core that is powered but not started.
NEXT (mxt 0093-0098 and fajita 0146-0166 are the references; fajita first, it is the working one):
1. CP memory behind the 3D core's own SMMU context (CB1 / ASID 2, SIDs for gfx3d), ring buffer,
   SQE microcode a630_sqe.fw (research/fw/vendor/, needs a payload blob like GmuFW/ZapFW).
2. a6xx_start-style core register setup with SQE still at cold zero.
3. zap: a615_zap.mdt straight to PAS_INIT_IMAGE with the core powered, then MEM_SETUP/AUTH_AND_RESET.
4. CP_SQE_CNTL=1, CP_ME_INIT, CP_SET_SECURE_MODE 0, first submit.

### Patch 0151: G6-b - the command processor up to CP_ME_INIT (sweetgpu=18, sweetcp=0 to skip)
Follows fajita's WORKING a630 ladder (their 0141 cpctx / 0143 cpmem / 0144 cphwinit / 0145 cpmeinit)
with a618's differences from mainline a6xx_hw_init. Runs automatically after G6-a succeeds.
1. Memory + context: one 0x12000 block (L3 table, 32 KiB ring, 32 KiB SQE, scratch page), write-
   combining in place. GPU VAs as fajita/mxt: ring 0x40000000, SQE 0x40010000 (PTE read-only, bit 7),
   scratch 0x40020000. The 3D core gets its OWN context: bank 1, ASID 2, stream id 0 (gfx3d_user) in
   stream-match slot 0, S2CR PRIVCFG|1. It SHARES the GMU's L1/L2 (0x40000000 and 0x60000000 both
   have VA[31:30]==1) and adds one L3 under L2[0]. Refuses to touch bank 1 / slot 0 if already in use.
2. hw_init subset: GBIF_HALT/RBBM_GBIF_HALT 0 and RBBM_GBIF_CLIENT_QOS_CNTL 3 (a618 has GBIF where
   a630 has VBIF - fajita's VBIF_GATE_OFF_WRREQ_EN is a630-only), eleven *_ADDR_MODE_CNTL = 1, UCHE
   ranges (gmem 0x100000 + 512 KiB for a618), ROQ_THRESHOLDS_2 0x010000c0 / _1 0x8040362c,
   MEM_POOL_SIZE 128, PC_DBG_ECO_CNTL 0x00180000, CP_AHB_CNTL 1, hang-int, UCHE_CLIENT_PF, then
   SQE_INSTR_BASE, RB_BASE, RB_CNTL ((1<<27)|(2<<8)|12), RB_RPTR_ADDR.
   SQE_CNTL STAYS AT ITS COLD 0 THROUGHOUT. mxt halted it with 3 first and then could not get ROQ2 to
   read back (their 0094-0097; 0098, which removes the halt, was never booted). fajita configures at
   0 and it works. Also: only ring/SQE base + RB_CNTL readbacks GATE the start; ROQ etc. are printed
   but not allowed to stop a core that may execute fine.
3. CP_SQE_CNTL = 1, CP_ME_INIT (opcode 72, 8 payload dwords: 0x2f, 3, 0x20000000, 0...) with PM4
   type-7 parity, WPTR = 9, RPTR polled for 2 s. Then CB1's FSR/FAR are printed, so a fetch that
   faults in the SMMU is visible as such. fajita's success line: "ring idle (RPTR=WPTR=9)", with
   cp_status1 going 0xffffffff -> 0x81004000 on SQE enable.
SQE microcode: payload blob "SqeFW" = research/fw/vendor/a630_sqe.fw (31980 B), first dword is a
version header and is stripped as Linux does (adreno_fw_create_bo: data + 4).
tools/surya-test4.sh now adds SqeFW, plus ZapMdt/ZapB02 (a615_zap.mdt / .b02) ready for the zap rung.
JIMMY MUST `git pull` before the test or the blob will not be in the payload.

## 0151 RESULT (2026-11-15 22:27): CP reached SQE fetch, faulted on bit 6 of the PTE
`ARGS='sweetgpu=18'` on run 43755781577, after `git pull` (and confirming SqeFW in the blobs line):
  244: G6-b SQE microcode: blob pa=0x10251c000 31980 bytes, header 0x00000000 stripped,
       7994 dwords: 016ee187 01001eba 88020001           <- fajita's log: 0x16ee19a 0x1001ee1 0x1190001
  245: G6-b cp context: cb1 sctlr=0x00001027 ttbr0=0x0002000103d74000 smr0=0x80000000 s2cr0=0x00000301 -> took
  246: G6-b cp memory: ring 0x40000000 (32 KiB) sqe 0x40010000 (read-only) scratch 0x40020000;
       block phys 0x104080000 l2[0]=0x104080003
  247: G6-b cp before configuration: sqe_cntl=0 hw_fault=0 cp_irq=0 rptr=0 wptr=0 cp_status1=0x01000000
  248: G6-b cp configured: rb_cntl=0x0800020c sqe_base=0x40010000 rb_base=0x40000000
       roq2=0x010000c0 roq1=0x8040362c mem_pool=128 addr_mode=0x1 gbif_halt=0
  249: G6-b SQE enabled: sqe_cntl=0x00000001 cp_status1=0x81004000 hw_fault=0
  250: G6-b CP_ME_INIT: ring did NOT drain in 2 s: rptr=0 wptr=9 rbbm_status=0x00800005
       cp_status1=0x81000006 hw_fault=0 cp_irq=0x00000080 protect=0 rbbm_irq=0
  251: G6-b cb1 after the fetch: fsr=0x00000408 far=0x0000000040010000 fsynr0=0x00000003 -> REAL FAULT BITS

Everything reached the SQE: SMMU context took, every CP configuration write read back right,
cp_status1 went 0x01000000 -> 0x81004000 (SQE enabled) -> 0x81000006 (SQE executing, GPU busy per
rbbm_status). Then the FIRST microcode fetch was denied by the SMMU:
  fsr=0x408 = FORMAT (bit 10, 0x400) + PERMISSION FAULT (bit 3, 0x8)
  far=0x40010000 = CP_VA_SQE, byte zero of the instruction stream

The cause is one bit in our CP PTE. Fajita's working GPU_PTE_PAGE sets AP[1] (bit 6), ours does not:
  fajita (works): 3 | (1<<10) | (2<<8) | (1<<6) | (1<<11) = 0xe43  (SQE OR's bit 7: 0xec3)
  ours  (faults): 3 | PTE_GMU = 3 | (2<<8) | (1<<10) | (1<<11)  = 0xe03  (SQE OR's bit 7: 0xe83)
With bit 7 set for SQE RO, fajita gets AP[2:1]=0b11 ("RO, both privilege levels"), we get AP[2:1]=0b10
("RO, EL1 only, EL0 none"). Despite S2CR_PRIV=3 on the CP context, the SQE instruction fetch arrives
unprivileged and is denied. The GMU side works because the GMU accesses as privileged, so AP[2:1]=00
is enough for its buffers.

### PLANNED FOR NEXT SESSION: patch 0152
One-bit fix: introduce `#define PTE_CP (PTE_GMU | (1ull << 6))` and use it for the CP's three L3
entries (ring, SQE with +PTE_READ_ONLY, scratch). Leave PTE_GMU alone - it works and widening it is
unnecessary. Also tidy the two cast-alignment warnings 0151 compiled with (lines 1539 and 1546:
cast from `const uint8_t*` to `const uint32_t*`; the blob is page-aligned so the warning is cosmetic).
EXPECTED NEXT LOG: `CP_ME_INIT: ring idle (RPTR=WPTR=9) rbbm_status=0x1`. After that: the zap shader
(ZapMdt + ZapB02 are already in the payload), CP_SET_SECURE_MODE 0, then a NOP + CP_MEM_WRITE +
CP_EVENT_WRITE(CACHE_FLUSH_TS) first submit.

### Patch 0152: PTE_CP sets AP[1] - the one-bit fix 0151's fault pointed at
Three changes, all minimal:
1. New PTE_CP = PTE_GMU | (1 << 6), used for the ring, SQE (+ PTE_READ_ONLY), and scratch L3 entries.
   bit 6 is AP[1]: without it, AP[2:1]=10 ("EL1 only"); with it and bit 7 for RO, 0b11 ("RO, both EL")
   - matches fajita's working GPU_PTE_PAGE exactly for a CP that successfully fetches through CB1.
2. PTE_GMU is LEFT ALONE: the GMU's accesses arrive privileged, so AP[2:1]=00 is enough, and widening
   something that already works risks nothing but adds no value.
3. The two cast-alignment warnings 0151 emitted are gone: __builtin_memcpy into a uint32_t for the
   stripped header, and word-by-word through memcpy for the microcode copy. The blob is still
   page-aligned, so this is cosmetic; it just stops the compiler nagging.
EXPECTED NEXT LOG: `G6-b CP_ME_INIT: ring idle (RPTR=WPTR=9)`, then `*** THE CP EXECUTED ITS FIRST
PACKET ***`. If the ring still does not drain, cb1's FSR/FAR print the next suspect; if it does, the
zap rung's inputs (ZapMdt + ZapB02, both already in the payload since 0151) are ready for the next
patch.

### 0152 RESULT (2026-11-20 23:14): identical fault, so AP[1] wasn't the layer
With PTE_CP (= PTE_GMU | (1<<6)) carrying AP[1]=1 on all CP pages:
  245: cp context: cb1 sctlr=0x00001027 ttbr0=0x0002000104070000 smr0=0x80000000 s2cr0=0x301 sGFSR=0 -> took
  249: SQE enabled: sqe_cntl=0x1 cp_status1=0x81004000
  250: CP_ME_INIT: ring did NOT drain in 2 s: rptr=0 wptr=9 rbbm_status=0x00800005
       cp_status1=0x81000006 hw_fault=0 cp_irq=0x00000080 protect=0 rbbm_irq=0
  251: cb1 after the fetch: fsr=0x00000408 far=0x40010000 fsynr0=0x00000003 sGFSR=0 (REAL FAULT BITS)
Bit-identical to 0151's fault - fsr, far, fsynr0 all the same. AP[1] was irrelevant.

Decoding fsynr0=0x3 against the ARM SMMU v2 spec (CBn_FSYNR0):
  bits [2:0] PLVL = 3    - fault at page-table LEAF (not an upper-level walk)
  bit  [3]   BSU  = 0
  bit  [4]   WnR  = 0    - read (as expected: the SQE is fetching)
  bit  [5]   PnU  = 0    - UNPRIVILEGED read
  bit  [6]   IND  = 0    - data access
  bit  [7]   NSATTR = 0  - secure attribute ... hmm
With AP[2:1]=11 ("read-only, both EL readable") an unprivileged read should succeed. That it does not
says the AP bits aren't being honored, which points one layer up.

### Patch 0153: CBAR TYPE 1 -> 3 (nested -> S1 with S2 bypass) on the CP's context only
ARM SMMU v2 CBAR bits [17:16] = TYPE:
   0 = stage-2 only
   1 = Stage 1 + Stage 2 (nested translation)    <- what SMMU_CBAR_STAGE1 (= 0x1F300) selects
   3 = Stage 1 with Stage 2 BYPASS               <- fajita's GPU_CBAR_S1 (= 0x30300) selects
We never programmed a Stage 2 context; TYPE=1 makes the SMMU attempt a nested walk over whatever
default Stage 2 state exists, and the leaf permission checks go through that extra layer. fajita's
working CP uses TYPE=3 (S1 with S2 bypass) and reports the same AP[2:1]=11 as ours, so it is the
CBAR type that matters, not the PTE.
0153 adds SMMU_CBAR_CP_STAGE1 = (1<<17 | 1<<16 | 3<<8) = 0x30300 and uses it for the CP context
bank's CBAR write ONLY. GMU is left on TYPE=1 - it works (walks the same set of tables day in day
out) and widening what works risks nothing it doesn't already accept.
EXPECTED: fsr=0x400 (FORMAT only, no fault bits), ring draining to RPTR=WPTR=9.

### 0153 RESULT: STALLED THE AHB - setting CBAR bit 17 hangs XNU before any G6-b log output
Boot with sweetgpu=18 did not reach SWEET FB (phone stuck on the POCO splash). Boot with
`sweetgpu=18 sweetcp=0` reaches iOS normally and logs read "G6-b skipped (sweetcp=0)". So the hang
is specifically the CBAR write we added, and whatever TYPE=3 means on fajita's a630 SMMU, surya's
a618 SMMU does NOT accept the same encoding - writing bit 17 to CBAR stalls the AHB before any
following printf can run.

### Patch 0154: revert the CBAR write back to SMMU_CBAR_STAGE1
Changed one line back; kept the define SMMU_CBAR_CP_STAGE1_UNSAFE as a breadcrumb so the mistake is
not re-tried. 0152's PF-at-SQE-leaf fault is BACK but XNU does not hang; we can test again.

### WHERE THE REAL 0152 FAULT LIVES
Three facts to anchor the next attempt rather than guess at another "obvious" fix:
1. PTE for the SQE pages reads 0xEC3 (PTE_PAGE | PTE_CP | PTE_READ_ONLY) - AP[2:1] == 11
   ("RO, both EL readable"). Bit-identical to fajita's working GPU_PTE_PAGE | (1<<7).
2. CBAR TYPE=1 (SMMU_CBAR_STAGE1 == 0x1F300) is what the GMU context also uses and the GMU accesses
   succeed through it. So TYPE=1 is not inherently broken; it's whether the leaf-level AP evaluates
   correctly in this context.
3. fsynr0 = 0x3 reads bit 5 = 0 ("unprivileged"), bit 4 = 0 ("read"), bits [2:0] = 3 (PLVL 3, leaf).
   fajita's working CP has the SAME privilege encoding (their a630 SMMU reports PnU=0 on CP reads
   per their notes), so unprivileged read is normal for the CP and not the problem.
SUSPECTS TO TEST ONE AT A TIME (small patches, sweetcp=0 as a safety net each time):
  a. the Linux a6xx driver sets `sctlr |= ARM_SMMU_SCTLR_HUPCF` for the GPU context; our SCTLR is
     0x1027 and does NOT set bit 8 (HUPCF). Without HUPCF an upstream fault on a nested path may
     be the "PF at leaf" we see.
  b. SMMU_TCR2_CFG sets PA size=4 (36-bit PA) via (1 | 1<<4 | 7<<15). Our PA is above 4 GiB
     routinely (block phys 0x104070000). 36-bit covers it, but a stricter TCR2 PA size might refuse.
  c. SCTLR bit 12 is set in our SMMU_SCTLR_ON (= AFFD | ...? need to verify) - AFFD could swallow
     the AF update. Unlikely but printed for completeness.
  d. S2CR for CP writes PRIV | CP_SMMU_CTX. PRIV is (3<<8); on arm-smmu Linux PRIVCFG==3 is
     "PRIV" (force privileged). fsynr0 says PnU=0 (unprivileged) on the fault. PRIVCFG may not
     apply the way we assume - test S2CR = CP_SMMU_CTX only (no PRIVCFG) and see.

## ***** 0154 RESULT (2026-11-21 14:38): THE CP EXECUTED ITS FIRST PACKET *****
`ARGS='sweetgpu=18'`, run 44822962007:
  250: G6-b CP_ME_INIT: ring idle (RPTR=WPTR=9) rbbm_status=0x00000001 cp_status1=0x01000000
  251: G6-b cb1 after the fetch: fsr=0x00000400 far=0x0 fsynr0=0x0 sGFSR=0x0 (no fault bits)
  252: G6-b *** THE CP EXECUTED ITS FIRST PACKET - CP_ME_INIT fetched through CB1, run and retired ***
Byte-identical to fajita's working log. First full a6xx CP bring-up on this device, EVER.

OPEN QUESTION about this result: 0154 is behaviourally IDENTICAL to 0152 (it only reverts 0153's
CBAR change, which 0152 did not have). 0152 reproducibly failed at fsr=0x408; 0154 passed. Possible
explanations: the SMMU/CP state inherited from the prior 0153 POCO-splash hang was cleared more
thoroughly by this cycle; or there was a state-leak from a Nov 15/16 boot that we missed; or the
compiler laid out the code slightly differently and a timing race resolved. The result is good either
way, but needs CONFIRMATION by rebooting + rerunning once or twice to see if it is stable. If one of
the next boots fails with fsr=0x408 again, this is an inter-boot non-determinism and the real fix is
to clear SMMU/GPU state explicitly at the start of G6-b.

### NEXT RUNG after confirmation: the zap shader
Inputs already in the payload (`ZapMdt`, `ZapB02`) and in-tree code already does TZ-B.1 through B.4
(the SMC-side plumbing works, PAS_SHUTDOWN returned rc=0 on 2026-11-14). What is new is:
- the core is NOW POWERED (G6-a confirms), so PAS_INIT_IMAGE's -3145797 from early sessions should
  go away
- the firmware is now the device-signed a615 (mdt + b02) rather than sdm845's a630_zap.mbn
Sequence from fajita (their 0146):
  PAS_INIT_IMAGE  mdt_pa, mdt_size        -> expect rc=0
  PAS_MEM_SETUP   PAS_ID=13, zap_pa, size -> expect rc=0
  (copy b02 payload to zap_pa)
  PAS_AUTH_AND_RESET PAS_ID=13            -> expect rc=0 and the zap runs
  CP packet: CP_SET_SECURE_MODE 0         -> we leave secure, then the real submit is open

### Patch 0155: G7 - zap shader through TrustZone, CP_SET_SECURE_MODE 0, first real submit
Behind `sweetzap=1` (default 0 so the existing CP milestone is not disturbed). Called from G6-b
right after "THE CP EXECUTED ITS FIRST PACKET". The sequence, after fajita's 0146:
  1. PAS_SHUTDOWN(13)                      release whatever Android left
  2. ml_io_map(0x97715000, 0x2000); copy ZapMdt bytes into it
  3. PAS_INIT_IMAGE(13, 0x97715000)        TZ reads the a615 metadata, stores hashes
  4. PAS_MEM_SETUP(13, 0x97715000, mem_sz) TZ marks the carve-out as our zap region
  5. zero carve-out + copy ZapB02 to offset (paddr - min_addr), relocatable path
  6. PAS_AUTH_AND_RESET(13)                TZ hashes segment, runs the zap on the core
  7. PM4 CP_SET_SECURE_MODE 0 on the ring, wait idle
  8. PM4 NOP + CP_MEM_WRITE(0x5ee70001) + CP_EVENT_WRITE(CACHE_FLUSH_TS, 0x600d0001)
     poll the scratch page for both values - that is the first REAL submit
Every PAS call prints its rc/answer; a failure bails out and leaves pas_id 13 shut down. No GMU
teardown on failure - only the CP ring state and the zap carve-out are touched.
TEST: `ARGS='sweetgpu=18 sweetzap=1'`. Expected sequence:
  G6-b ... CP EXECUTED ITS FIRST PACKET
  G7 ZapMdt 6860 bytes ... ZapB02 1968 bytes
  G7 PAS_SHUTDOWN accepted
  G7 PAS_INIT_IMAGE ACCEPTED
  G7 PAS_MEM_SETUP ACCEPTED
  G7 copied 1968 bytes of ZapB02 to carve-out+0x?
  G7 TRUSTZONE AUTHENTICATED THE ZAP AND STARTED IT
  G7 CP IS OUT OF SECURE MODE
  G7 scratch after submit: mem=0x5ee70001 (want 0x5ee70001) ts=0x600d0001 (want 0x600d0001)
  G7 ***** THE ADRENO 618 EXECUTED A REAL SUBMIT - THE GPU IS LIVE *****
If any PAS step is rejected, the diagnostic line names the step and the rc; from there we know
whether the a615 image is accepted by this TZ build and whether PAS_MEM_SETUP needs tuning.

### Patch 0155 ran on device, 2026-11-21: G7 returned to caller WITHOUT printing anything after the PAS_SHUTDOWN PRE line
First boot with `ARGS='sweetgpu=18 sweetzap=1'` on CI build 44909444374 reached G7 and printed:
  SWEET GPU: G7 zap shader + CP_SET_SECURE_MODE 0 + first submit (sweetzap=1)
  SWEET GPU: G7 ZapMdt 6860 bytes at 0xfffffe0008528000, ZapB02 1968 bytes at 0xfffffe000852c000
  SWEET GPU: G7 phdr 0: type=0 paddr=0x0 filesz=148 memsz=0 flags=0x7000000
  SWEET GPU: G7 phdr 1: type=0 paddr=0x6000 filesz=6712 memsz=8192 flags=0x2200000
  SWEET GPU: G7 phdr 2: type=1 paddr=0x5000 filesz=1968 memsz=1968 flags=0x8000007
  SWEET GPU: G7 fixed image, mem_size=4096 -> carve-out 0x97715000
  SWEET TZ: B.4 smc 0x42000206 (G7 PAS_SHUTDOWN (release)) arginfo 0x1 args 0xd 0x0 0x0
and then the log stops - no POST line from sweet_scm_verbose, no PAS_SHUTDOWN accepted/refused,
no INTERRUPTED-100 line. iOS kept booting (AMFI, Sandbox, Skywalk visible on screen) which
strongly suggests TZ reset the core on that SMC and the second boot came up with sweetzap=0
(ABL does not re-inject boot-args after a reset), i.e. what Jimmy saw on screen is boot #2.
Still need to confirm by looking for two "# version 1, ring" headers in the log.

Two bugs identified from this one log so far:
- MDT_RELOCATABLE was (4u << 24) = bit 26. Linux's QCOM_MDT_RELOCATABLE is BIT(27). phdr 2's
  flags=0x8000007 HAS bit 27, so a615_zap IS relocatable. 0156 fixes the define. The "fixed
  image" path we took would have tried to compute off = paddr - carveout_pa = 0x5000 -
  0x97715000, underflowing uint64 and failing the b02 bounds check - so even with a successful
  PAS sequence 0155 would have bailed before PAS_AUTH_AND_RESET.
- PAS_SHUTDOWN is issued but no result line prints. `od -c` on log bytes 258..261 confirmed the
  PRE line's trailing `\n` is IMMEDIATELY followed by `ktriage_register_subsystem_strings` - no
  NULs, no torn bytes, no partial POST, no "INTERRUPTED 100 times". The POST printf path inside
  sweet_scm_verbose never executed, AND the subsequent G7 printfs (`rc=...refused`, `ml_io_map
  failed`, or `PAS_INIT_IMAGE ACCEPTED`) also never executed. Only a longjmp / exception /
  stack-unwind or something modifying ELR after the SMC can skip between two adjacent printfs in
  the same function. No second kernel boot header in the log (grep count 0), so no reset.
  Earlier B.4 PAS_SHUTDOWN that returned rc=0 (SURYA_NOTES.md:1952) was a DIFFERENT CALL SITE
  in a different session (patches 0128/0129, sweettz=5). The primitive works; something at THIS
  callsite doesn't.

### CI trap repeat: patch 0155 was silently skipped on build 44906819154
Second symptom seen for the second time in this session. `git apply` failures in CI emit a
WARNING but do not fail the step - the build finishes "successfully" with the patch not applied.
Always `gh run view <id> --log` and grep for "Skipping patch" / "already upstream, previously
applied, or malformed" after any run that boots to the previous milestone's behavior unchanged.
Root cause on 0155: a regex-based block move of the G7 body produced a context that only
matched my local tree. Fixed by `git reset --hard` to the last clean baseline and regenerating
0155 as a pure ADD. Added to the running "don't trust 'success' alone" bucket.

### Patch 0156: MDT_RELOCATABLE = BIT(27)
One-line define change on top of 0155. Verified `git apply --check` clean against 0155's tree.
Build 44925631612 dispatched 2026-11-21 16:37 UTC. Expected on-device behaviour: phdr 2 still
flags=0x8000007 but now detected relocatable; min_addr=0x5000, off = paddr - min_addr = 0; b02
copies to carveout+0 (not carveout+(huge-underflow)). This is only useful if 0155's missing
PAS_SHUTDOWN POST is a logging artefact rather than a reset - the log confirmation above
decides which way we go next.

### ***** 2026-11-21: THE ADRENO 618 IS LIVE *****
Patches 0156 + 0157 together + fixing the CI-artifact confusion (xnu-buildtree is just source
+ intermediates for local compiles, xnu-kernel is the actual kernel binary - we had been
re-flashing the stale 0155 shim-boot img every attempt after 0155) produced a full G7 end-to-end
on build 44933434291. Log /tmp/gZ6.txt lines 253-287:

  G7 relocatable image, mem_size=4096 -> carve-out 0x97715000
  G7 skipping PAS_SHUTDOWN - CP is live, initial shutdown resets the chip. Going straight to PAS_INIT_IMAGE.
  B.4 smc 0xc2000201 (G7 PAS_INIT_IMAGE)                arginfo 0x82, args 0xd 0x97715000 0x0
    >>> smc iter=0 x0=0xc2000201 x1=0x82 x2=0xd x3=0x97715000
    <<< smc returned x0=0x1 (SCM_INTERRUPTED)
    >>> smc iter=1 x0=0x1
    <<< smc returned x0=0x1 (SCM_INTERRUPTED)
    >>> smc iter=2 x0=0x1
    <<< smc returned x0=0x0 (DONE)
    -> rc=0 answer=0x0 (after 3 calls)
  G7 PAS_INIT_IMAGE ACCEPTED
  B.4 smc 0xc2000202 (G7 PAS_MEM_SETUP) arginfo 0x3, args 0xd 0x97715000 0x1000
    -> rc=0 (after 1 call)
  G7 PAS_MEM_SETUP ACCEPTED
  G7 copied 1968 bytes of ZapB02 to carve-out+0x0            [relocatable path, off=0]
  B.4 smc 0xc2000205 (G7 PAS_AUTH_AND_RESET) arginfo 0x1, args 0xd 0x0 0x0
    -> rc=0 (after 1 call)
  G7 *** TRUSTZONE AUTHENTICATED THE ZAP AND STARTED IT ***
  G6-b CP_SET_SECURE_MODE 0: ring idle (RPTR=WPTR=11) rbbm_status=0x00c40005 cp_status1=0x81914000
  G7 *** CP IS OUT OF SECURE MODE (ring 9 -> 11) ***
  G6-b first submit (NOP + MEM_WRITE + CACHE_FLUSH_TS): ring idle (RPTR=WPTR=22) rbbm_status=0x00000001 cp_status1=0x01000000
  G7 scratch after submit: mem=0x5ee70001 (want 0x5ee70001) ts=0x600d0001 (want 0x600d0001)
  G7 ***** THE ADRENO 618 EXECUTED A REAL SUBMIT - THE GPU IS LIVE *****

iOS reached the lock screen after ~6 s of black (zap + first submit), so from G6-b's CP_ME_INIT
success on through the real PM4 submit all works without disturbing the rest of boot. Scratch
page holds BOTH writes we asked the CP to do (MEM_WRITE 0x5ee70001, CACHE_FLUSH_TS 0x600d0001),
so the CP is retiring packets AND the cache-flush-TS pipeline writes make it to DRAM.

Resolved mysteries:
- 0155's PAS_SHUTDOWN "missing POST line" was a TrustZone-triggered chip reset. With the CP
  active (post CP_ME_INIT), TZ treats PAS_SHUTDOWN on an engine it's still responsible for as
  a security violation and tears the SoC down. The earlier B.4 success at 2026-11-14 had the
  GPU unpowered. Linux's msm_gpu drops the initial PAS_SHUTDOWN at startup for the same reason.
- "fixed image" after flashing 0156/0157: CI artifact mix-up. 'xnu-buildtree' intentionally
  excludes the kernel binary (--exclude='kernel.development.*' in .github/workflows/xnu.yml),
  it's only meant for local re-compiles. The actual kernel is in the 'xnu-kernel' artifact
  (dxb/fakeroot/System/Library/Kernels/). Every "flash" between the first 0155 success and the
  G7 success booted the stale 0155 shim-boot-surya-test5-cpu6.img sitting in shim/out/,
  because tools/surya-test4.sh errors on empty kernel path but doesn't clobber the img.

PAS SMC call pattern worth documenting for future TZ work:
- PAS_INIT_IMAGE is PREEMPTIBLE: expect 1-3 SCM_INTERRUPTED (x0=0x1) returns before the real
  result. sweet_scm_verbose's retry loop handles it.
- PAS_MEM_SETUP and PAS_AUTH_AND_RESET return on first try here.
- All three used SCM_FAST | SCM_64 | SCM_SIP (function id 0xc2000xxx). The FAST bit is accepted;
  no need for the preemptible-only retry sweet_tz_b3 added.

### What's next after G7
The CP retires PM4 packets end-to-end, the scratch page proves CACHE_FLUSH_TS actually drains
to DRAM, and the zap is authenticated. Natural next rungs:
1. **A real framebuffer clear.** Build a tiny command buffer: set the render target to the
   surya framebuffer (we already have its physical address from the display bring-up), issue a
   CP_REG_WRITE sequence to program the 2D/blit path, then a CP_EVENT_WRITE + CACHE_FLUSH_TS to
   flush. Visible proof the GPU draws pixels, not just writes scratch.
2. **Multiple ring submissions.** Submit several packets back-to-back and watch WPTR vs RPTR to
   confirm the pipeline keeps up. No new TZ calls needed.
3. **A6xx hardware init registers.** We skipped most of a6xx_hw_init (RBBM, UCHE, VBIF, etc.).
   Mainline msm_gpu sets ~30 registers with safe defaults. Not strictly needed for the submit
   above, but needed before 3D rendering.
4. **IOGraphicsFamily hookup.** The scratch-write test runs out of band; wiring the GPU into
   IOAccelerator / IOGraphicsFamily is what lets WindowServer and SpringBoard actually use it.

### 2026-11-21 (same day): G8 PASSED - the CP pipeline keeps up
Patch 0158 on build 44937910139, first try. After G7's "GPU IS LIVE" the kernel enqueues
four NOP + CP_MEM_WRITE + CP_EVENT_WRITE(CACHE_FLUSH_TS) submits into the ring (44 dwords
total, WPTR 22 -> 66), rings the doorbell exactly ONCE, and cp_wait_idle completes with all
eight scratch slots holding their expected markers (0xdead000N / 0xcafe000N for N in 0..3).
Log /tmp/gZ7.txt lines 288-294:
  G8 enqueued 4 submits (ring 22 -> 66, 11 dwords each) and rang once
  G8 slot 0: mem=0xdead0000 (OK) ts=0xcafe0000 (OK)
  G8 slot 1: mem=0xdead0001 (OK) ts=0xcafe0001 (OK)
  G8 slot 2: mem=0xdead0002 (OK) ts=0xcafe0002 (OK)
  G8 slot 3: mem=0xdead0003 (OK) ts=0xcafe0003 (OK)
  G8 ***** ALL 4 SUBMITS RETIRED IN ORDER - THE CP PIPELINE WORKS *****

Nothing extra was needed - no new SMCs, no new register config. The CP from G6-b + the zap
from G7 is already a fully functional PM4 processor as far as MEM_WRITE / CACHE_FLUSH_TS go.
Next real rung is a6xx_hw_init (RBBM, UCHE, VBIF defaults) so we can issue 2D/3D state, not
just scratch writes.

### 2026-12-01: 0160/0161 "G10 panic" root cause - scratch cache ops ran past the block (patch 0162)
Build 46722081767 (0156-0161, first build on `runner=macos-15-intel`; the arm64 macOS queue sat
"capacity constrained", and main's workflow still asks for the retired macos-14). Boot with
`sweetgpu=18 sweetzap=1` panicked on screen (photo): Kernel data abort, ESR 0x96000147,
FAR 0xfffffe3ffa01c000, x20 0xfffffe3ffa008000 (= cp_block_kva).
- ESR ISS bit 8 (CM) is set: the fault is a CACHE MAINTENANCE op, not a store. FAR = cp_block_kva
  + 0x14000 = the end of round_page(CP_BLK_BYTES 0x12000) with 16 KiB pages.
- 0160's G10 did `to_memory(cp_block_kva + CP_BLK_SCRATCH, PAGE_SIZE)` and a `dc ivac` loop over
  PAGE_SIZE. PAGE_SIZE = 16 KiB here; scratch starts at 0x11000, so both ran 0x3000 past the end.
- So G10 never reached the GPU; the earlier "3D blocks reject CPU MMIO" explanation for 0160 was
  wrong (0161's pkt4 switch is still the correct way to write those registers).
- 0162: both cache ops use `CP_BLK_BYTES - CP_BLK_SCRATCH` (0x1000).
Side finding the same night: every image (old G9 kernel too, and with sweetzap=0) froze black with
no log until the phone's `dtbo` partition was restored from the owner's backup
(/home/jimmy/surya-backup-dtbo.img); something had changed dtbo since 2026-11-24.

### ***** 2026-12-01 23:5x: G10 PASSED - THE ADRENO 618 EXECUTED A REAL 2D BLIT *****
Build 46748285935 (0156-0162), `ARGS='sweetgpu=18 sweetzap=1' tools/surya-test4.sh K 5`, log /tmp/g10b.txt
(boot-args line confirms cpus=6 sweetgpu=18 sweetzap=1). Lines 295-312:
  G9 all readbacks match -> G9 COMPLETE
  G10 entry; 12 pkt4 static-state regs (ring 66 -> 90); ring idle RPTR=WPTR=90
  G10 static-state readback PC_MODE=0x1f TPL1=0x108000 GRAS=0x880 SP_CHICKEN=0x430 HLSQ=0x80000  (all = written values)
  G10 64-byte R8 copy src=0x40020400 dst=0x40020800, 68 dwords (ring 90 -> 158), ring idle RPTR=WPTR=158
      rbbm_status=0x00d30505 cp_status1=0x81c30000 after the blit
  CCU timestamps color=depth=cache=0x00110e87
  destination matched 64/64 bytes -> ***** ADRENO 618 EXECUTED A REAL 2D BLIT - PIXELS VERIFIED *****
Notes: pkt4 writes into the 3D blocks land (readbacks equal the written values, so CPU MMIO READS of
those blocks are fine once the CP has run - only 0160's cache-op overrun was ever wrong).
The three CCU timestamps share one value (0x00110e87), not the event-specific constants yet - worth a
look before relying on them as fences. Next rungs: blit into the framebuffer (visible pixels), then a
solid-fill / clear, then the 3D draw path (VS/FS, Mesa freedreno a6xx reference).

### Patch 0163: G11 - 2D solid fill straight into the panel (visible test)
Runs only after G10 verifies. Maps the panel rows y=1080..1319 of the ABL framebuffer (0x9c000000,
4320-byte rows, BGRA) into the CP's L3 at GPU VA 0x40100000 (254 pages, slots 0x100..0x1fd; never-valid
slots, so no TLB invalidate), then a Mesa/turnip r2d solid clear (recipe cross-checked with
hakios.adreno.c ring_fill: SOLID_COLOR | FMT6_8_8_8_8_UNORM<<8 | MASK 0xf | R2D_UNORM8, SP_2D_DST_FORMAT
with the NORM bit, RB_2D_DST_INFO BGRA = 0x30 | 1<<10). RB_2D_DST_PITCH is bytes>>6 and 4320 is not a
multiple of 64, so two passes with pitch 8640: even rows from row 1080, odd rows from row 1081 + 32
bytes (x shifted -8). Orange (255,128,0) -> expect 0xffff8000 per pixel. CPU reads the band back
through ml_io_map and counts; holds the picture 4 s. sweetg11=0 skips.
Expected on screen during the black phase: an orange band 1000x240 in the middle of the screen.

### ***** 2026-12-02 00:4x: G11 PASSED - THE ADRENO 618 DREW ON THE PANEL *****
Build 46755407849 (0156-0163), log /tmp/g11.txt lines 312-319:
  G11 1000x240 at (40,1080), fb pa 0x9c473000, 254 pages at gpu va 0x40100000 (even 0x40100100, odd 0x40101200)
  ring 158 -> 226, ring idle RPTR=WPTR=226, rbbm_status=0x00c305c5 cp_status1=0x81850000
  row0 [x0-1]=0xff000000 [x0]=0xffff8000 [x1]=0xffff8000 [x1+1]=0xff000000; row1 [x0]=[x1]=0xffff8000
  orange pixels 238000/240000, first mismatch row 1 x 40 = 0xff000000
Colour/format/swap correct (0xffff8000 = BGRA orange); both interleaved passes land with exact edges.
The 2000 "misses" are a readback race: row 1 x40 read black in the counting loop but orange in the
print right after. RPTR==WPTR is not "pixels in memory" - next time poll the CACHE_FLUSH_TS
timestamp (scratch) before the CPU readback; same issue explains G10's identical TS values.

### Patch 0164: G11 as red/green/blue bands + wait for the flush timestamp
Owner saw 0163's band on screen but said it looked BLUE, while the readback was 0xffff8000 (BGRA orange)
and the shim console's RED 0xffff0000 / iOS's BGRA surfaces show correct colours. 0164 draws three
80-row bands, red / green / blue top to bottom, checks each against 0xffff0000 / 0xff00ff00 / 0xff0000ff,
and gives CACHE_FLUSH_TS a marker (0x611d0001) that the CPU polls before reading back. Photo decides:
red on top = colours fine (perception); blue on top = R/B swapped somewhere in the GPU->panel path.

### ***** 2026-12-02 01:2x: G11 RGB BANDS - COLOURS CORRECT ON THE PANEL *****
Build 46764766503 (0156-0164). Photo: evidence/2026-12-02-g11-adreno618-rgb-bands.jpg - red / green /
blue top to bottom over the boot console, exactly as drawn. On-screen log:
  G11 submitted 3 bands (ring 158 -> 330); ring idle RPTR=WPTR=330
  band 0 (red) 80000/80000 = 0xffff0000, band 1 (green) 80000/80000 = 0xff00ff00, band 2 (blue) 80000/80000 = 0xff0000ff
  row0 edges exact; total 240000/240000 -> ALL PIXELS VERIFIED
So 0163's "looked blue" was perception; the GPU 2D path, format FMT6_8_8_8_8_UNORM + swap WXYZ and
the panel all agree (a8r8g8b8).
Open item: the CACHE_FLUSH_TS "timestamp" did not take our marker - it read 0x001123be after the full
200 ms wait, the same value G10's three TS events produced. On this SQE the TIMESTAMP event writes the
CP's own counter (or our 4-dword EVENT_WRITE layout is off for a6xx). Needed before real fencing:
check Mesa's a6xx fd6_event_write / CP_EVENT_WRITE seqno layout (hakios a6xx.hpp:280 notes which
events need_seqno).

### Patch 0165: fences - CACHE_FLUSH_TS with bit 31 (IRQ form), as G7/G8
G10/G11 used CP_EVENT_WRITE event|(1<<30) (Mesa's TIMESTAMP flag); on this SQE that writes the CP's own
counter (0x0011xxxx) instead of the dword we pass, so it was useless as a fence (G11 waited the full
200 ms). G7/G8's form - GPU_CP_EVENT_WRITE_IRQ (bit 31) | CACHE_FLUSH_TS, addr lo, hi, value - wrote
our values (0x600d0001, 0xcafe000N). 0165 switches G10's and G11's CACHE_FLUSH_TS to it; G10 now
writes 0x610d0001, G11 its 0x611d0001 marker. Expect "G11 flush timestamp 0x611d0001 after <small> us".
(The CCU_FLUSH_*_TS events keep bit 30: they flush; their written value does not matter.)

### Patch 0166: G12 - the first triangle (3D path), stream generated by tools/g12gen
tools/g12gen/build.sh HAKIOS_METAL_DIR OUT.h builds hakios-metal's A6xx render encoder on the host (its 261
host tests pass here with plain c++17, no Mesa) and runs render::encode for its tri_flat program (VS makes
positions from vertex_id, FS writes one colour; fixtures compiled by ir3 for gen 6) into a 64x64 RGBA8Unorm
linear target, sysmem (gmem=false), the encoder's own tail waits off. The FakeGpu copy hands out iovas from
0x40040000 so the target address in the stream is already ours; VS/FS/table addresses are passed in
(0x40030000 / 0x40031000 / 0x40032000). a618 magic values substituted (TPL1/GRAS/SP_CHICKEN/HLSQ/VPC/SP_DBG
/RB_RBP/RB_CCU_CNTL 0x08000000). 566 words: SET_MODE, CCU/cache invalidates, ~213 pkt4 groups,
SET_DRAW_STATE disable-all, SET_MARKER RM6_DIRECT_RENDER, SKIP_IB2/VISIBILITY_OVERRIDE, LOAD_STATE6 VS/FS
(indirect from 0x40030000/0x40031000), DRAW_INDX_OFFSET (tri list, auto index, 3 vertices).
Kernel: 32 KiB WCOMB block mapped at those VAs (L3 slots 0x30-0x33, 0x40-0x43), stream copied into the ring,
then CCU flush + bit-31 CACHE_FLUSH_TS fence 0x612d0001; CPU checks every target pixel (0 or one colour),
prints a 32x16 ASCII picture, copies it 6x to the panel at (348,1400), holds 4 s. sweetg12=0 skips.
FS colour from the fixture constants: (0.1255, 0.251, 0.502, 1.0) = RGBA8 (32,64,128,255) - a dark blue.

### ***** 2026-12-02 12:4x: G12 PASSED - THE ADRENO 618 DREW ITS FIRST TRIANGLE (VS + FS RAN) *****
Build 46771650378 (0156-0166). Photo: evidence/2026-12-02-g12-adreno618-first-triangle.jpg (RGB bands, then
the 64x64 target shown 6x at (348,1400): lower-left half blue, upper-right the dark-grey background).
On screen:
  G11 flush timestamp after 2500 us (fence marker now written: 0165 works)
  G12 first triangle: 566 stream words, table 8192 bytes, VS 64 FS 32 words; target 64x64 pitch 256 at 0x40040000
  G12 submitted (ring 330 -> 908); ring idle RPTR=WPTR=908 rbbm_status=0x00c00005 cp_status1=0x81104106
  G12 drained=1 fence 0x612d0001 after 0 us
  G12 pixels drawn 2016/4096 (= 64*63/2: the half-square below the diagonal), colour 0xff804020 =
      RGBA8 (32,64,128,255) exactly the FS constant, 0 of another value
  ASCII picture = lower-left triangle -> ***** THE ADRENO 618 DREW ITS FIRST TRIANGLE *****
So the whole 3D pipeline works on the a618 with hakios-metal's encoder output + a618 magic values:
CP_SET_MODE/SET_DRAW_STATE/LOAD_STATE6 (indirect shader loads), VFD (no attributes), VS, VPC, GRAS
rasterizer, FS, RB/CCU into a linear RGBA8 sysmem target, CCU flush, bit-31 fence.
Next rungs: an interpolated-colour triangle (varyings), a textured quad (TEX/samplers), then a stream
per frame from a user client (IOAccelerator / hakios-metal's Darwin path).

### Patch 0167: G13 (varyings) + G14 (texture) beside G12, one build
tools/g12gen now emits three cases into one header (struct g12_case table): flat (tri_flat, 3 vertices,
566 words), colour (tri_color_vs + tri_color_fs: a quad of two triangles, red/green/blue per vertex,
interpolated; 566 words) and texture (tri_color_vs + tri_tex_fs: the same quad sampling a 4x4 RGBA8 texture
at in.color.xy, nearest/clamp sampler; 581 words, +LOAD_STATE6 of sampler/descriptor from its table,
descriptor -> texture at 0x40070000). Targets 0x40040000 / 0x40050000 / 0x40060000 (fake iova order).
16 distinct texels: R = 0x40*col+0x20, G = 0x40*row+0x20, B = 0x80+8*idx.
Kernel: one 0x1c000 WCOMB block (per case 0x8000, texture at 0x18000), per-case fence 0x612d0001+c;
checks: G12 lit 2016 + one colour; G13 lit 4096 + >1000 colour changes along rows; G14 lit 4096, every
pixel one of the 16 texels, >= 4 texels used. 8x16 hash-ASCII picture each; the three shown 4x side by
side at y 1400, held 5 s. sweetg12=BITMASK (default 7).

### ***** 2026-12-02 13:0x: G13 + G14 PASSED - VARYINGS AND TEXTURE SAMPLING WORK ON THE A618 *****
Build 46865527891 (0156-0167). Photos: evidence/2026-12-02-g13g14-run-{1-bands,2-panels,3-log}.jpg. On screen:
  G12 flat: ring 330 -> 908, fence 0x612d0001 after 0 us; lit 2016/4096, one colour 0xff804020, 0 other
  G13 colour: 566 words, VS 96 FS 32; ring 908 -> 1486, fence 0x612d0002 after 0 us; lit 4096/4096;
      corners TL 0xfffd0002 TR 0xff02fb02 BL 0xff0202fb BR 0xff0200fd centre 0xff7e0001; 4032 colour changes
      along rows -> ***** INTERPOLATED COLOURS - VARYINGS FROM VS TO FS WORK *****
  G14 texture: 581 words, VS 96 FS 32; ring 1486 -> 2079, rbbm_status 0x00ef0585, fence 0x612d0003 after 0 us;
      lit 4096/4096; corners TL 0xff802020 TR 0xffe0e020 BL 0xff9820e0 BR 0xff9820e0 centre 0xff9020a0;
      pixels that are texels 4096/4096, distinct texels used 10/16 (mask 0x137f) -> TEXTURED, SAMPLED
  (the corner values are exactly g12gen's texels: 0xff802020 = column 0 row 0, 0xffe0e020 = column 0 row 3)
  G5-a SMMU context after all three: fsr=0x400 (FORMAT=AArch64, no fault bits) - no GPU page faults.
So on the a618: triangle rasterization, VS->FS varyings (smooth), a sampled texture with a nearest/clamp
sampler from a descriptor in memory - the three things a compositor needs. Step 3 next: user-space submission
(IOAccelerator + user client); templates: xVanTuring/Adreno610 "NativeAdreno" (MIT, a6xx a610, user-client ABI
with Submit), hakios.adreno.c + hakios-metal (MIT, the encoder we already use).

### Patch 0168 + tools/sweetgpu-test: step 3 part 1 - user space submits GPU work
Kernel (0168): SweetGPU::start publishes SweetGPUUserClient when the boot chain set sweet_gpu_ready (G10 blit
verified). Four scalar calls (shape after xVanTuring/Adreno610 NativeAdreno's ABI, MIT):
  0 Info -> ready, chip 0x06010800, window base 0x40080000, free bytes, fence
  1 Alloc(size) -> handle, gpu va, size: IOBufferMemoryDescriptor (kIOMemoryKernelUserShared, 16 KiB pages,
    WCOMB via pmap_set_cache_attributes), 4 KiB L3 PTEs in CP L3 slots 0x80..0xff (512 KiB), never reused in a
    boot (never-valid slots: no TLB invalidate needed yet). IOConnectMapMemory64(type = handle) maps it.
  2 Submit(gpu va, dwords) -> seq: CP_INDIRECT_BUFFER, WFI, CCU flush, bit-31 CACHE_FLUSH_TS seq -> scratch+0x380.
  3 Wait(seq, ms<=10000) -> fence (polls scratch+0x380).
Ring shared with nothing else after boot; one IOLock. No IRQ yet (polling).
tools/sweetgpu-test (built here like suryablur: clang -ffreestanding + ld64.lld + .tbd stubs for libSystem and
IOKit, ad-hoc signed; the binary is committed): runs the three G12-G14 draws from user space - allocates its
own buffers, rebases every stream/table word that points into a kernel case buffer onto them, Submit, Wait,
checks pixels as the kernel does. `sweetgpu-test [0|1|2]`.

### ***** 2026-12-02 14:1x: USER SPACE DREW ON THE A618 - sweetgpu-test ALL PASS (3/3) *****
Build 46871403050 (0156-0168), ARGS='sweetgpu=18 sweetzap=1 sweetusb=2' (USB net needs sweetusb=2 + the PC's
tools/sweet-usbnet.sh; the plain GPU test boots had no network). Boot log: "user client published
(SweetGPUUserClient: Info/Alloc/Submit/Wait, window 0x40080000, 512 KiB)". Over SSH, /var/root/sweetgpu-test:
  Info 0x0: ready 1 chip 0x06010800 window 0x40080000 free 512 KiB fence 0
  case 0 flat: buffers vs 0x40080000 fs 0x40084000 table 0x40088000 target 0x4008c000 stream 0x40090000,
      7 addresses moved; Submit -> seq 1; Wait -> 0x0, fence 1; lit 2016/4096 one colour 0xff804020 -> PASS
  case 1 colour: seq 2, fence 2; lit 4096, 4032 changes, corners = the kernel's G13 exactly -> PASS
  case 2 texture: 12 addresses moved (incl. the texture descriptor); seq 3, fence 3; 4096 texels, 10/16 -> PASS
  ALL PASS: 3 of 3 draws from user space passed
So: IOBufferMemoryDescriptor buffers, write-combined, mapped into the GPU window and the process; the caller's
words run through CP_INDIRECT_BUFFER; the bit-31 fence carries the submit's seq. The pictures are bit-identical
to the kernel's G12-G14. One run used 60 of the 128 window slots (16 KiB per buffer, never reused): ~2 runs per
boot until buffers can be freed (needs an SMMU TLB invalidate).
Step 3 next: a Metal device for iOS - hakios-metal (route A; ios-vayu commits 3717d7d/c441dcc show HakiosMetal.bundle
on SM8150) on top of this user client; first: Free + TLB invalidate, a bigger window, an IRQ for fences.

### Patch 0169: user window 16 MiB, Free + TLB invalidate, sleeping Wait; sweetgpu-test loop N
- Window: eight L3 tables of our own (kmem 32 KiB, WCOMB) under the shared L2 entries 0x202..0x209 =
  GPU va 0x40400000..0x413fffff (checked empty before use; else no user client). 0168's slots 0x80..0xff unused now.
- Alloc: first-fit over 1024 units of 16 KiB; handle = index into 256 buffer records (owner = the connection).
- Free(handle) (selector 4): PTEs zeroed, TLBIASID(ASID 2) + TLBSYNC + TLBSTATUS poll on the CP context bank
  (cp_memory_and_context's sequence; its cb is kept in sweet_gpu_smmu_cb), units released, md released.
  clientClose waits for the last seq, then frees everything that connection still holds.
- Wait: ~200 us spin, then IOSleep(1) per look, 10 s cap. Still no GPU IRQ: the port has no interrupt plumbing
  (no IOInterruptEventSource user anywhere) - that is its own job.
- Info out[5] = window size. sweetgpu-test unmaps + frees each buffer after its draw; `sweetgpu-test loop N`
  runs the three draws N times: reused VAs over new pages would fail if the TLB invalidate did not work.

### ***** 2026-12-02 14:4x: 0169 PASSED - Free + TLB invalidate proven: 90/90 user-space draws *****
Build 46879882277 (0156-0169), ARGS='sweetgpu=18 sweetzap=1 sweetusb=2'. Over SSH:
  sweetgpu-test: Info window 0x40400000 (16384 KiB) free 16384 KiB; 3/3 PASS. Every case got the SAME gpu va's
  (vs 0x40400000 ... stream 0x40410000) for new physical pages - the units were freed and reused.
  sweetgpu-test loop 30: rounds 1..30 all "pass, window free 16384 KiB", fences 6..93 -> ALL PASS 90 of 90.
So Free's PTE clear + TLBIASID/TLBSYNC on the CP context works (a stale TLB entry would have drawn into or
read from the previous round's pages), freeing returns every unit, fences advance per submit, Wait sleeps.
Next (step 3 proper): a Metal device. First find which kernel ABI hakios-metal's Darwin side (HakiosMetal.bundle,
as on ios-vayu 3717d7d) expects from its kernel - implement that ABI on SweetGPU or adapt the bundle to ours.

## 0170 - HakiosGPU msm_drm user client (the "vayu route" foundation)

- A `HakiosGPU` IOService nub is published beside SweetGPU. `IOServiceMatching("HakiosGPU")` matches by
  class name, so the nub is a real class of that name; its `newUserClient` (any type - both hakios-metal's
  plugin and ios-vayu's Turnip Darwin KMD open type 0) returns `SweetGPUHakiosGPU`.
- Struct calls, selector = Linux msm_drm ioctl number: 0x40 GET_PARAM (GPU_ID 618, CHIP_ID 0x06010800,
  GMEM 512 KiB @ 0x100000, TIMESTAMP = last fence, HIGHEST_BANK_BIT 14, UBWC_SWIZZLE 6, MACROTILE 1),
  0x42 GEM_NEW, 0x43 GEM_INFO (GET_IOVA / GET_OFFSET), 0x09 GEM_CLOSE, 0x44/0x45 CPU_PREP/FINI,
  0x46 GEM_SUBMIT, 0x47 WAIT_FENCE, 0x48 MADVISE, 0x4a/0x4b SUBMITQUEUE_NEW/CLOSE.
  `IOConnectMapMemory64(type = handle)` maps a BO. Same 16 MiB window, lock and fence as 0169.
- GEM_SUBMIT: BO and cmd arrays read from the caller with IOMemoryDescriptor::withAddressRange (no copyin in
  iokit/Kernel); every BO must be the caller's, every CMD_BUF inside its BO; one CP_INDIRECT_BUFFER per cmd,
  then CCU flush + bit-31 CACHE_FLUSH_TS. Timeouts are capped at 10 s (Turnip passes absolute times).
- Test: `sweetgpu-test msm` (and `msm loop N`) runs the G12-G14 draws through HakiosGPU.
- Next: ios-vayu's Turnip KMD adapter + HakiosMetal/SweetMetal2 with a618's chip id.

## 0171 - room for Turnip: 480 MiB window, 4096 buffers, 1-based msm handles

- User window 0x40400000-0x5E3FFFFF (240 L3 tables, L2[0x002..0x0f1]; the GMU's L2[0x100] stays clear),
  4096 buffers; alloc/free now flush only the PTEs they touched.
- HakiosGPU handles are 1-based (DRM's 0 = "no buffer"; Mesa and hakios agree); the map type is the handle.
  SET_IOVA refused (one page table for every client), GET_OFFSET = handle << 32 as hakios, up to 128 cmds.
- The scalar SweetGPUUserClient (sweetgpu-test without `msm`) keeps its 0-based handles.

### ***** 2026-12-02 18:1x: 0170/0171 PASSED - HakiosGPU msm_drm, 90/90 *****
Build 46886334753 (0156-0171), ARGS='sweetgpu=18 sweetzap=1 sweetusb=2'. Scalar client: window 0x40400000
(491520 KiB), ALL PASS 3/3. `sweetgpu-test msm`: GET_PARAM GPU_ID 0x26a, CHIP_ID 0x6010800, GMEM 0x80000 @
0x100000, TIMESTAMP 3, HIGHEST_BANK_BIT 0xe, UBWC_SWIZZLE 6, MACROTILE 1; GEM_NEW/INFO/map/GEM_SUBMIT/WAIT_FENCE
ALL PASS 3/3; `msm loop 30` 90/90 (the "window free 0 KiB, fence 0" in msm loop lines is the test not
refreshing the scalar Info in msm mode, not a leak). Next: vktest (Turnip from metal-surya run 46886604832).

### ***** 2026-12-02 18:27: VULKAN 1.3 ON THE A618 UNDER XNU - Turnip vktest ALL PASS *****
Same 0171 kernel; metal-surya run 46886604832 (ios-vayu cabd902 Turnip + HakiosGPU KMD, unmodified).
/var/root/vk/vktest /var/root/vk/libvulkan_freedreno.dylib:
  loaded in 512 ms; PASS device: Turnip Adreno (TM) 618, Vulkan 1.3.354, driver 6801063, 2 memory types
  PASS device created in 76 ms; PASS empty submit round trip mean 0.250 ms (40)
  PASS fill+copy 1 MB: 0 wrong words, 36.06 ms
  PASS compute (shader compiled on the phone in 15.1 ms): 0 wrong of 65536
  PASS draw 256x256 (pipeline compiled on the phone 9.6 ms): 20808 red, 44728 blue, 0 other
  ALL PASS: 0 failed. Kernel: "HakiosGPU client closed, 12 buffers freed".
Note: the first try "hung" only because SSH/usbnet was not up yet after the reboot; run tests in the
background to a file (`(./vktest ... > out.txt 2>&1 &); sleep 20; cat out.txt`).
Next: m2vtest (metal2vulkan), then HakiosMetal.bundle as the system Metal device.

## 0172 + Turnip 0200 - host memory import, page attributes back on free, input bound

- m2vtest on 0171 (run 46886604832): self-tests as ios-vayu's (compute 0/1000, render 0/64), then stage 6505
  import stopped: "no-copy buffer: Unsupported HostMemory". In hakios mode vayu's KMD imports only IOSurfaces.
- 0172: HakiosGPU 0x7b (hakios kHakiosUserMemory {address, size, handle, flags}): the caller's pages (4 KiB
  aligned; whole 16 KiB pages wired) mapped into the window; cache mode stays the owner's (the caller cleans
  around GPU use, as the bridge's sys_dcache_flush does); GET_IOVA/submit add the in-page offset.
- 0172: freed kernel buffers get VM_WIMG_DEFAULT back (they were returned to the VM write-combined: the next
  owner of the page got uncached memory, where atomics need not work).
- 0172: msm struct input bounded by the request union (0170 allowed 256 bytes into ~72 on the stack).
- 0172: zero-timeout waits (Turnip's polls) no longer log "timed out" (the 0171 m2vtest lines were polls).
- userland/turnip-surya/0200: Turnip's BoImport falls back to 0x7b when the pointer is not an IOSurface;
  metal-surya.yml copies userland/turnip-surya/*.patch after ios-vayu's patches.

### ***** 2026-12-02 19:1x: 0172 + Turnip 0200 PASSED - metal2vulkan m2vtest = ios-vayu's result *****
Kernel run 46926560332, metal-surya run 46926560898. msm loop 10: 30/30; vktest ALL PASS.
m2vtest: result 0, compute bad 0/1000, render bad 0/64, import bad 0/4096 (0x7b host import works);
QuartzCore default.metallib (1014944 bytes): 141 functions, kernels 3 ok 4 failed, vertex/fragment pairs
13 ok 8 failed (2.0 s) - identical to ios-vayu's run (the failures are bridge gaps: tile kernels, probe
descriptor inputs). Next: HakiosMetal.bundle as Metal.framework's device; mtltest/surftest/cgtest.

## 0173 - IOAcceleratorES for Metal.framework (boot-arg sweetmtl=1)

- Metal finds a GPU only as a service of class IOAcceleratorES with MetalPluginName/MetalPluginClassName; it
  loads /System/Library/Extensions/<MetalPluginName>.bundle. With sweetmtl=1 SweetGPU publishes one ("sgx",
  HakiosMetal / HakiosMetalDevice, model "Adreno 618") after HakiosGPU. Without the boot-arg: nothing new.
- HakiosMetal.bundle (metal-surya artifact) goes to /System/Library/Extensions/HakiosMetal.bundle; it opens
  HakiosGPU via Turnip. /var/local/mtl2-clients lists which unsandboxed processes get a device ("*", "-NAME");
  sandboxed processes that cannot read it get one. Log: /var/local/mtl2.log (if it exists, mode 666).
- metal-surya now also builds vayu's mtltest/surftest/cgtest and caches the Rust bridge.

### ***** 2026-12-02 19:5x: METAL.FRAMEWORK ON THE A618 - MTLCreateSystemDefaultDevice -> Turnip Adreno (TM) 618 *****
Kernel run 46932856686 (0156-0173), ARGS='sweetgpu=18 sweetzap=1 sweetusb=2 sweetmtl=1'; metal-surya run
46932857226. HakiosMetal.bundle copied to /System/Library/Extensions/; /var/local/mtl2-clients "mtltest surftest cgtest".
mtltest (ios-vayu's, through Metal.framework):
  device: Turnip Adreno (TM) 618
  PASS blit fill: 0 of 4096 wrong (status 4)
  PASS compute: 0 of 4096 wrong (status 4)
mtl2.log: HakiosGPU found at once; Turnip dlopen OK; native-metal adopts MTLDevice/Library/Function/Queue/
CommandBuffer/Buffer/Texture/Render/Compute/Blit encoders; "device Turnip Adreno (TM) 618 in 207 ms";
work commit #1 blits=1, #2 dispatches=1. (No answer yet for gpuCoreCount, maxVertexAmplificationCount,
maxComputeThreadgroupMemory, isLargeMRTSupported, supportsComputeCompressedTextureWrite, supportsConditionalLoadStore.)
Kernel: backboardd's IOServiceMatching("IOAcceleratorES") now finds the service (repeated "matching1 ... ->
IOAcceleratorES" lines); "HakiosGPU client closed, 13 buffers freed".
Next: surftest (IOSurface textures; HAKIOS_SURFACE 0x7e not implemented yet) and cgtest.

### 2026-12-02 20:0x: surftest/cgtest on 0173 - IOSurface import refused
surftest: "FAIL format 80/80/554: no texture"; cgtest: device up, then "surface import refused: no-copy buffer:
Unsupported HostMemory", 657464 of 960000 bytes differ. The frontend imports a surface as a no-copy buffer over
IOSurfaceGetBaseAddress (alloc size rounded to the page) -> Turnip BoImport -> 0x7b (no hakios surface lookup in
SweetMetal2). Likely: prepare() refuses the caller's mapping of a kernel IOSurface buffer (anon pages passed).

## 0174 - 0x7b takes pages from the caller's page tables when prepare() refuses
- If prepare() fails, every page must be mapped in the caller (pmap_find_phys on get_task_pmap); the GPU PTEs
  come from there, not wired by us (the IOSurface keeps them; metal2vulkan keeps the surface). wired=false: no
  complete() on free. Every refusal is logged (alignment, unmapped page with prepare's code, no room); the
  page-table path is logged for the first 4 imports.

### 2026-12-02 20:4x: 0174 boot - surftest/cgtest unchanged, and no "user memory" line in the kernel log
0x7b was never called: SweetMetal2's frontend exports hakios_lookup_import_surface (it sets the surface ID
around each surface import), so Turnip took the 0x7e HAKIOS_SURFACE path, which HakiosGPU does not serve.
Turnip 0200 rewritten: 0x7b with the address first for every import (anon pages wired, IOSurface pages from
the page tables per 0174), 0x7e only as the fallback. Kernel unchanged (0174 boot stays).

### ***** 2026-12-02 21:00: METAL TEXTURES ON IOSURFACES WORK - surftest ALL PASS; cgtest 94108/960000 *****
Kernel 0174 (run 46935289720), metal-surya run 46943615300 (Turnip 0200: 0x7b first).
surftest: format 80 (BGRA8) 300x200 row 1216 and 1257x64 row 5056, format 554 (BGR10_XR) 1257x64: texture ->
buffer 0 wrong, clear to red 0 wrong - all PASS (vayu: the same tests pass).
cgtest (CoreGraphics into an IOSurface, QuartzCore renders it with Metal, against the CPU): 94108 of 960000
bytes differ (was 657464 before the surface import; ios-vayu's best: 6272). mtl2.log: render target 600x400
format 80 "com.apple.coreanimation.iosurface-destination", waitUntilScheduled waits.
Next: look at /var/local/mtl/cg-gpu.png vs cg-cpu.png to see which drawing differs.
cg-gpu.png vs cg-cpu.png (evidence/2026-12-02-cgtest-gpu-vs-cpu-checkerboard-torn.jpg): bars, gradient, text,
ellipses identical; only the checkerboard IMAGE is torn in blocks/strips = the CPU's cached writes to an
imported (0x7b) buffer not yet in RAM when the uncached GPU reads it.

## 0175 - clean + invalidate imported buffers before each submission naming them
- As hakios kHakiosHost: in GEM_SUBMIT, for every listed BO with user=true, flush_dcache64(pa, 4 KiB, phys) for
  each page from our own PTEs. Kernel buffers (write-combined) are skipped.

### 2026-12-02 21:2x: 0175 boot - cgtest exactly 94108/960000 again, same torn checkerboard
Identical count = deterministic, not a cache race (0175 is kept: imported buffers do need it). The torn image is
a tiled-layout mismatch: SweetGPU never wrote RB/TPL1/SP_NC_MODE_CNTL / UCHE_MODE_CNTL (reset = bank bit 13)
while HakiosGPU tells Mesa HIGHEST_BANK_BIT 14 and MACROTILE_MODE 1 (a618 is 0). hakios writes them for a640.
Photo: evidence/2026-12-02-cgtest-0175-unchanged.jpg.

## 0176 - a618 UBWC/tiling registers (bank bit 14) and MACROTILE_MODE 0
- G6-b init: RB_NC_MODE_CNTL 0x8e08 = 0x2, TPL1_NC_MODE_CNTL 0xb604 = 0x2, SP_NC_MODE_CNTL 0xae02 = 0x2,
  UCHE_MODE_CNTL 0x0e01 = 1<<21 (Linux a6xx_set_ubwc_config for a618), read back in a log line.
- GET_PARAM MACROTILE_MODE 1 -> 0.

### ***** 2026-12-02 21:5x: 0176 PASSED - cgtest 6272/960000 = ios-vayu's best; checkerboard clean *****
Kernel run 46951639695 (0156-0176), sweetmtl=1, metal-surya 46943615300. cgtest: 6272 of 960000 bytes differ
(94108 before 0176; vayu's best 6272: the remainder is antialiasing/rounding, the picture matches the CPU's).
surftest 6/6 PASS, vktest ALL PASS. Photo: evidence/2026-12-02-cgtest-0176-6272-matches-vayu.jpg.
So the a618 now has: Vulkan 1.3 (Turnip), Metal.framework (HakiosMetal: blit, compute, IOSurface textures,
CoreGraphics-through-QuartzCore at vayu's level). Next: backboardd/SpringBoard on Metal (the UI compositor).

### ***** 2026-12-02 21:59: backboardd ON METAL - "device Turnip Adreno (TM) 618 in 73 ms" *****
0176 boot; /var/local/mtl2-clients "mtltest surftest cgtest backboardd"; kill -9 of backboardd (no killall/awk
on the phone: kill the PID from ps). New backboardd (526) opened Turnip, rendered (render targets 776x24
format 115, work commits draws=3 passes=1). Some no-copy imports refused; kernel: "user memory 0x109a34000 +
0x8000 refused: prepare 0x2, page ... not mapped" (32 KiB ranges): protection failure = memory the caller may
only read, not faulted in yet.

## 0177 - import read-only memory read-only
- 0x7b: when prepare() for read+write fails, a kIODirectionOut descriptor (device reads) is prepared instead
  (faults the pages in); its PTEs get AP[2] (bit 7): the GPU can only read them.

### ***** 2026-12-02 22:0x: THE iOS UI COMPOSITED BY METAL ON THE ADRENO 618 *****
0176 boot, backboardd listed in /var/local/mtl2-clients and restarted: lock screen (clock, date, battery
widget), the widget page with its blur materials, the App Library - all drawn by backboardd through
Metal.framework -> HakiosMetal (metal2vulkan) -> Turnip -> HakiosGPU on the a618. Owner: "more better and clean,
no more white thing", but slow while moving/unlocking/swiping. Photos: evidence/2026-12-02-metal-ui-{1-lockscreen,
2-widgets-blur,3-app-library}.jpg. Next: speed (GPU clock, fence wait by IRQ instead of 1 ms sleeps, telemetry).

### 2026-12-02 22:07: backboardd telemetry on Metal (0176 boot)
G commit-to-complete n=131 mean=1830364us max=8378ms; T pipeline n=155 total=15300ms (first-run compiles,
cache miss213); J surface cache n=25 bytes=117669888; W BoImport failed 0xe00002c7 (the 0177 read-only case).
Cause of the seconds: 0175 - Turnip lists every BO in every submit, so each submit flushed ~117 MB of imported
surfaces page by page under sgu_lock. The frontend already does this in user space by IOSurface seed
(NativeBridgeMetalFrontend.mm ~414, SweetMetal2's own sys_dcache_flush = dc civac).

## 0178 - the per-submit import flush (0175) only with boot-arg sweetgpuflush=1

### 2026-12-02 22:30: 0178 boot - still ~1 s per backboardd frame
T pipeline 66/1038 ms (cache works now); G commit-to-complete n=17 mean=1073390us max=2482ms. vktest's 1 MB
fill+copy took 36 ms all along: the GPU runs at its boot level (no frequency was ever requested) and the BW
table has only "off" (DDR not voted up). vayu needed both (0147: 585 MHz + DDR/SH0 BCM votes).

## 0179 - GPU frequency via the GMU (legacy a6xx_gmu_set_freq)
- After the gpu OOB ack (G6-a): DCVS_ACK_OPTION 0, DCVS_PERF_SETTING = 3<<28 | level (top of PERF_TBL by
  default; sweetgpulevel=N, 255 = skip), DCVS_BW_SETTING 0xff, OOB DCVS set bit 23 / ack 31 / clear 31,
  DCVS_RETURN logged: "SWEET GPU: freq: perf level L of N (M MHz): DCVS OOB acknowledged ...".
- Still to do if needed: DDR/SH0 bandwidth levels in BW_VOTE_TBL (cmd-db BCM aux data).

### 2026-12-02 22:50: 0179 boot - no faster ("slower than at the beginning")
vktest fill+copy 36.10 ms again - that number is the CPU reading 1 MB back through write-combined memory, not
the GPU clock. backboardd K lines: even 2-draw commits take 1-3 s commit-to-callback -> the delay is in
completion, not GPU work. The 0179 freq line is before the usbnet log starts (dmesg empty); unknown if it took.

## 0180 - timing: "SWEET GPU: 5s: fences seen N, after mean/max | waits | polls | IOSleep(1) mean/max"
- submit time per seq; first observation of each fence (waits, already-done WAIT_FENCE) -> latency; blocking
  waits and polls counted; every IOSleep(1) in the wait timed. Printed from the submit path every 5 s.

### 2026-12-02 23:08: 0180 timing - the GPU itself takes 1-2.5 s per backboardd submission
"SWEET GPU: 5s: fences seen 6, after mean 2092921 us max 2431860 us | waits 3 mean 1890831 us | polls 37 (31 not
done) | IOSleep(1) 4944 mean 1146 us max 1567 us". IOSleep is fine (~1.15 ms); fences are seen done 1-2.5 s after
submission and only ~5-7 submissions per 5 s: the work runs ~100x too slowly. Suspects: core clock (0179 not
confirmed - its line is before the usbnet log), DDR/bus bandwidth (BW table "off" only).

## 0181 - measure the core clock
- RBBM_PERFCTR_CNTL 1, CP_PERFCTR_CP_SEL_0 = PERF_CP_ALWAYS_COUNT (0) at G6-b; every 5 s: RBBM_PERFCTR_CP_0
  (0x400/0x401) against CP_ALWAYS_ON_COUNTER (0x980/0x981, 19.2 MHz) -> "SWEET GPU: 5s: core clock N MHz (asked
  M MHz, acked)".

### 2026-12-02 23:32: 0181 - the clock request was never taken
"core clock 0 MHz (asked 800 MHz, not acked/not asked) ... aon 0x10e672": 0179's DCVS register+OOB request (mainline's
legacy path) got no ack, and CP_ALWAYS_ON_COUNTER (0x980) does not tick here (the 0 MHz is the measurement). Fences
still 1.3-2.5 s after submission.

## 0182 - the speed by HFI, as KGSL and hakios: H2F_MSG_GX_BW_PERF_VOTE (id 30)
- Sent right after H2F_MSG_TEST: {hdr, ack_type 1 (block), freq = PERF_TBL index (top; sweetgpulevel=N, 255 skip),
  bw 0xffffffff}. Boot log: "SWEET GPU: freq: GX_BW_PERF_VOTE level L of N (M MHz) acknowledged". 0179's OOB path
  only runs if this was not acknowledged.
- 5 s line: "core cycles/us N" = CP perf counter 0 (low word) against mach time (clock-gated: busy share x clock).

### 2026-12-02 23:57: 0182 - THE CORE RUNS AT 9.6 MHz
"core cycles/us 9599 (asked 800 MHz, not acked)" every 5 s, independent of load: the cycle counter ticks at
19.2 MHz / 2 - the a618 crawls at ~1% of its clock, which is the whole 1-2.5 s per frame. The HFI
GX_BW_PERF_VOTE (id 30) was not acknowledged either. On this family the GMU sets the GX clock; nothing it took.

## 0183 - DCVS request where mainline does it for the a618 (sc7180)
- a6xx_gmu_resume: a6xx_hfi_start -> a6xx_gmu_set_initial_freq BEFORE the gpu OOB. sweet_gpu_set_freq (registers +
  DCVS OOB) now runs right after H2F_MSG_TEST (after the HFI vote attempt), not after the gpu OOB.
- DCVS_RETURN kept and printed in the 5 s line.

### 2026-12-03 00:21: 0183 boot - GPU did not come up; log (recovery pull) shows why
FW_VER/PERF_TBL/BW_VOTE_TBL/TEST acked err=0, intr only 0x1. H2F_MSG_GX_BW_PERF_VOTE: no ack, intr 0 (v1 firmware does
not know id 30). DCVS OOB right after: TIMED OUT with intr_info 0x00800000 = CM3_FAULT (the GMU firmware faulted on the
speed request); then the gpu OOB timed out too -> no G10, no SweetGPU/HakiosGPU services.
Our PERF_TBL matches mainline's v1 layout (0,180,267,355,430,565,650,800 MHz). Our BW_VOTE_TBL had ZERO commands;
mainline's a618_build_bw_table sends one "off" level WITH 3 DDR commands + 1 CNOC command (hakios: SH0/MC0/ACV/CN0).

## 0184 - BW table as a618_build_bw_table; no HFI perf vote
- cmddb_bcm_addr(name): BCM addresses of SH0, MC0, ACV, CN0 from this phone's cmd-db (logged "G5-c cmd-db X -> addr").
- BW_VOTE_TBL: bw_level_num 1, cnoc_cmds 1 (CN0, wait 1, data 0x40000000 / 0x60000001), ddr_cmds 3 (MC0, SH0, ACV,
  wait 1, data 0x40000000 each).
- H2F_MSG_GX_BW_PERF_VOTE removed. The DCVS register+OOB request stays at mainline's spot (after HFI start).
- If the GPU still does not come up: sweetgpulevel=255 skips the speed request (0181 behaviour).

### 2026-12-03 00:45: 0184 boot - BW table accepted, DCVS still faults the GMU
cmd-db: SH0 0x5003c, MC0 0x50000, ACV 0x5000c (= mainline's a618_build_bw_table addresses), CN0 0x500a8. BW_VOTE_TBL
acked err 0. DCVS OOB: TIMED OUT, intr_info 0x00800001 (CM3_FAULT), gpu OOB timed out -> no GPU.
Mainline source checked (torvalds/linux master, a6xx_gmu.c): a618 is ADRENO_6XX_GEN1 -> legacy = true (HFI v1 +
register DCVS: ACK_OPTION 0, PERF_SETTING 3<<28|idx, BW 0xff, OOB 23/31, RETURN) - what we send. fw_start: CM3_CFG
0x4052 and HFI_SFR_ADDR chipid - we write both. Differences left: a6xx_gmu_gfx_rail_on votes the TOP level
(gx_arc_votes[nr_gpu_freqs-1]) at boot, we vote ARC 2/2 (180 MHz); AHB_FENCE_RANGE_0 mainline a6xx = BIT31|0xa<<18|0xa0,
ours BIT31|0x28<<18|0x8a0.

## 0185 - the remaining mainline differences as boot-args (one kernel, quick boots)
- sweetgxtop=1: boot rail vote = top level's vote (mainline). sweetfence=1: mainline a6xx AHB fence range.
- With sweetgpulevel=1 the DCVS asks for 180 MHz (the boot level): separates "DCVS itself faults" from "800 MHz faults".

### 2026-12-03 00:5x: the reference that settles the GPU clock - KGSL in surya's own kernel
LineageOS/android_kernel_xiaomi_sm6150 (lineage-23.2): adreno-gpulist a618 (a618_gmu.bin); sdmmagpie-gpu.dtsi sets
qcom,gpu-quirk-hfi-use-reg -> KGSL sends H2F_MSG_TEST and changes speed by a6xx_gmu_dcvs_nohfi (ACK_OPTION 0,
FREQ_VOTE(idx, ATLEAST 3), BW_VOTE(0xFF) = 0xFF0FF, oob_dcvs 7 -> a615 family set bit 23 / ack 31 / clear 31,
DCVS_RETURN) right after hfi_start ("Send DCVS level prior to reset"), at the DEFAULT level: initial-pwrlevel 7 of
9 = 180 MHz. Higher levels come later from the governor with the GPU running. We asked 800 MHz at boot.
Also: every boot since 2026-10-23 used cpus=6 = only the Cortex-A55s; the A76s (cpu 6-7) were never on. cpus=8
booted fine on 10-23. And sweetfb_hz=60 (CPU copy to the panel); the panel is 120 Hz.

## 0186 - GPU: KGSL's boot level, then ramp; CPU: OSM to the top on all domains
- sweet_gpu_dcvs(level): exactly a6xx_gmu_dcvs_nohfi (BW 0xFF0FF). At HFI start: sweetgpuboot (default 1 = 180 MHz).
  When the GPU is up (G10): ramp to sweetgpulevel (default top) if the boot request was acknowledged.
- sweet_cpufreq() at SweetGPU::start: OSM l3 0x18321000, pwrcl 0x18323000 (cpu 0-5), perfcl 0x18325800 (cpu 6-7),
  per-core DCVS_PERF_STATE_DESIRED 0x920+4n; sweetcpufreq=1 log, 2 A76 top, 3 all top; real clocks measured from
  the cycle counters 0x9c0 ("SWEET CPUFREQ: ... measured N MHz").
## 0187 - perf threads on the A76s first (ios-vayu 0156 scheduler hunk, mask 0xc0); sweetplace=0 turns it off.

## 0188 - safe B: BW_VOTE_TBL grown from 1 to 12 levels, same vote at every level

Workflow A-I (SURYA_NOTES - new section): the DCVS fault is because KGSL on surya votes DDR via the AP-side
msm_bus_scale (which writes RPMh TCS) BEFORE every DCVS, at pwrlevel 7's bus_freq=4 (~451 MHz DDR). We don't.
Without raw BCM TCS data values per bus level (step A needs a LineageOS dump), this safe step B just extends
the table to 12 levels with 0184's level-0 data repeated. Proves the firmware accepts the bigger table.
If GPU still boots -> 0189 fills one real level's vote values and DCVS uses bw=1 instead of 0xff.
If GPU faults -> table size was not the issue, go to step E (AP-side RPMh TCS write) directly.
Boot-arg: sweetbwlevels=N (default 12, 1 = 0184 behaviour).

## 0188-0194 - DCVS brought up to 800 MHz, IFPC disabled, floor thread (the "slow + glitchy" stack)

Sequence (all in iokit/Kernel/arm/SweetGPU.cpp):
- **0188** AP-side RPMh TCS vote before DCVS. apps_rsc at 0x18220000, TCS 0 at 0xd00, three BCM commands
  MC0/SH0/ACV written with the BCM_VOTE macro, standard clear-ENABLE / set-ENABLE+TRIGGER dance,
  TCS_AMC_MODE_ENABLE = BIT(16) (not BIT(0) - that was the first 0188's dead no-op). Reference:
  superboyyy/hakios-arm64e-dada redwood_cpufreq.c ddr_rpmh_write. Verified by `wrote MC0=0x50000
  SH0=0x5003c ACV=0x5000c vote=0x3fff -> ack`.
- **0189** DCVS_BW_SETTING encoding fix (BW_VOTE macro: 0xff -> 0xff0ff). Didn't move the needle on its own.
- **0190** DCVS_BW_SETTING = 0, matches ios-redfin sunfish (same SoC) for a618; AP already votes BW
  through 0188's TCS write.
- **0191** THE bug: DCVS register offsets were off by 4 words. ACK_OPTION 0x23f8 -> **0x23fc**,
  PERF_SETTING 0x23f9 -> **0x23fd**, BW_SETTING 0x23fa -> **0x23fe**, RETURN 0x23fd -> **0x23ff**.
  Found by comparing to ios-redfin sunfish (A6_GPU_BASE 0x5000000, GMU_PWRCOL_CTRL 0x1f8c0). All
  our prior DCVS writes landed on different GMU registers; the real DCVS block read defaults (=0 =
  "do not vote" sentinel) and the firmware silently rejected every request. After 0191: DCVS OOB
  `acknowledged, intr_info 0x80000001` (ACK bit 31 set), measured `core cycles/us 799999`.
- **0192** Clock floor re-asserted from the submit path, every 50 ms min. Not enough on its own.
- **0193** Background kernel thread re-asserts the floor every 20 ms. Still not enough; the measured
  average 5 s clock stayed at 42-187 MHz because the GMU firmware's own IFPC collapse timer raced
  our votes and kept winning during idle gaps.
- **0194** Disable GMU IFPC + SPTP power collapse at bringup: write
  A6XX_GMU_PWR_COL_INTER_FRAME_CTRL = 0x09C40400 (byte offset 0x14300, word 0x50c0 under our GMU
  base 0x506a000). Matches both LineageOS KGSL (adreno_a6xx_gmu.c:303) and mainline Linux
  (a6xx_gmu.c:835): base value with bits 0/1/2 clear = IFPC and SPTP disabled. KGSL OR's in
  IFPC_ENABLE_MASK (0x3) or SPTP_ENABLE_MASK (0x5) based on idle_level; we skip that so the
  GPU rail stays voted. After 0194: 5 s window sustained at 429999 (= 430 MHz = floor level 4).
Boot-args:
- `sweetbwap=0` disables 0188's AP-side vote.
- `sweetgpunoifpc=0` leaves the firmware's default IFPC on.
- `sweetgpufloor=N` floor perf-table index (default 4 = 430 MHz, 7 = 800 MHz, 0 = disabled).
- `sweetgpulevel=N` first-boot requested level.

## Userland: TU_DEBUG = noubwc,flushall kills the composite glitches
With 0194 pinning the clock, SpringBoard / Settings / App Library still had glitches (dock icons
rendered as blurry glow blobs with no texture; whole viewports came up as black rectangles; some
transitions left stale tiles). These are compositor-side symptoms, not clock-side.

ios-redfin's log for the same class of visuals ("CC slider striping, App Library search bar, dock
flicker") was fixed by HM_UBWC_RT=0 - disable UBWC compression for CoreAnimation's private render
targets. ios-vayu's HakiosMetal uses a different env plumbing: **/var/local/mtl2-tu-debug** holds a
single line that becomes TU_DEBUG for Turnip in every process on SweetMetal2 (read in
SweetMetal2.mm:237).

The working setting for surya as of 2026-12-06:
```
echo -n 'noubwc,flushall' > /var/local/mtl2-tu-debug
```
- `noubwc` - Turnip stops making UBWC render targets (iOS compositor was reading pre-decompressed
  linear and seeing garbage; dock backdrop blur was the UBWC flags layer rendered without the icon
  texture layer written behind it).
- `flushall` - flush GPU caches after every renderpass; needed on top of noubwc for the residual
  cross-pass sync artifacts.

The file persists across reboots (user partition). Verify at init:
```
MTL2[<pid> backboardd]: TU_DEBUG=noubwc,flushall, log /var/local/turnip-backboardd.log
```
Clear the pipeline cache if switching flags mid-run: `rm -rf /var/local/m2v-cache/backboardd/*`.

## 2026-12-12: 120 Hz works (handoff; branch `surya-fps120`, not merged)

**Result.** Panel and software vsync run at 120 Hz. Owner: "a bit better, crisper motion, more responsive, not 2x smoother"; no stutter or
wrong-speed animations. Scrolling frame rate is unchanged (limited by rendering, not the display).

- Patches: 0200 read-only INTF1 probe (`surya_vsync=1`), 0201 panel switch (`surya_fps120=1`, about a minute after the display driver starts;
  writes nothing unless the 60 Hz state matches; reverts if the frame counter is not near 120), 0202 software vsync 8333 us after that switch.
- Builds: CI 48981267050 (0200), 49004703016 (0201), 49018472628 (0202, commit 2456186). All passed.
- Image in use: `shim/out/shim-boot-surya-test5-cpu8-vsync120.img` = the fbthread args + `surya_fps120=1`:
  `CPUS=8 ARGS="sweetgpu=18 sweetzap=1 sweetusb=2 sweetmtl=1 sweetgpulevel=7 sweetbwap=1 sweetgpufloor=4 sweetmtlsyncsubmit=1 surya_fps120=1" tools/surya-test4.sh KERNEL 5`
- Measured: before 59.97 Hz (vtotal 4928); after 119.87 to 119.95 Hz (vtotal 2464); software vsync 119.99 to 120.02 Hz. Details:
  `evidence/2026-12-12-120hz-investigation.md`.
- `tools/sweet-usbnet.sh` now puts 192.168.7.1 back when NetworkManager or a phone reboot removes it.

**Screen off/on (tested):** picture and 120 Hz come back. The panel stayed lit when off because no image had `sweetbl=1`, so
SweetBacklight never started; `tools/surya-test4.sh` now adds it (variant 5). With it the owner sees full black and normal brightness on wake.
Current image: `shim/out/shim-boot-surya-test5-cpu8-vsync120-bl.img` (the args below; the script adds `sweetbl=1`).

**Not tested:** long sessions, battery and heat.

**Frame time.** Re-profile with the Vec-reserve bundle looks like 2026-12-09 (our Metal->Vulkan layer 48 % of the render thread's CPU,
QuartzCore 17 %, malloc 12 %, Turnip 12 %). Reusing work between draws: assessed, **not recommended**
(`evidence/2026-12-12-draw-path-reuse.md`). Performance work is closed for now.

**Phone and leftovers (owner decides).** The last boot was that image, from RAM. Live bundle: Vec-reserve (HakiosMetal 7427c51e); baseline backup
`/var/root/HakiosMetal.bundle.cabd902-0200-pre-newinode.bak`. Two SpringBoard Motion rows added to TCC.db (backup
`/var/root/TCC.mobile.pre-tcc.bak`). `surya-m2v-locked` not merged. Install bundles by temp file + `mv`, never `cp` in place.

**Do not** read `/dev/rufsroot0` from iOS: it panicked the phone on 12-09 and hung it again on 12-12.
