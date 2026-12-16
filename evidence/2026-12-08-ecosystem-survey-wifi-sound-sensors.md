# Ecosystem survey: Wi-Fi, sound, sensors (2026-12-08)

Read-only reference work: GitHub API, local clones, the surya DTB/DTBO from `~/surya-backup` (decompiled in a scratch
directory). Nothing was built and the phone was not touched. **"Works" means what that repo claims; none of it was run here.**
Terrain only; no fixes proposed. Effort figures are rough guesses.

Method and limits: 41 repos, file trees filtered by name (all trees complete), then status sheets/READMEs/driver headers
for the relevant ones. A driver whose file name says nothing about its subsystem can be missed (hakios-sm8150 is an example:
0 name hits, but its README claims audio, haptics and Wi-Fi).

## 0. Corrections first

### Surya hardware, checked against this phone's DTB/DTBO and LineageOS `surya_defconfig`
| Item | Assumed | Found |
|---|---|---|
| Speaker amp | MAX98357A | **TI TAS256x (TAS2562)**, `tas256x@4c` on `qupv3_se9_i2c`; second amp at 0x4d (per ios-surya and HakiOS probes). No MAX98357A anywhere |
| Codec | WCD9375 | Correct: `qcom,wcd937x-codec`, SoundWire slaves under bolero rx/tx macros, card `sm6150-wcd9375-snd-card` |
| Haptics | (audio bus?) | `haptic@5A` on `qupv3_se1_i2c`, `awinic,aw8624_haptic` / `ti,drv2624`; `CONFIG_AW8624_HAPTIC=y`. Not on the audio path |
| Sensor hub | CDSP | **ADSP**: `qcom,fastrpc-adsp-sensors-pdr`; DSP images are `adsp`, `cdsp`, `modem` (no `slpi`). `CONFIG_SENSORS_SSC=y`. (SURYA_NOTES says "SLPI"; there is no SLPI image) |
| IMU / light | lsm6ds*, tmd3700 | Not in the AP device tree at all. SURYA_NOTES lists (multi-sourced) bmi160, bmi220, bmi26x, icm4x6xx, lsm6ds3c, lsm6dso; ALS/prox **stk3a5x**; SAR adux1050. I found no evidence for tmd3700 |
| Hall sensor | present | **None found**: `gpio-keys` has only `volume_up`; no hall node in DTB/DTBO |
| Fingerprint | fp_tee | `goodix,fingerprint` and `fpc,fpc1020` nodes; LineageOS builds FPC1020 + GF3208 (TEE) |
| Wi-Fi | WCN3998 | DT has only `qcom,icnss@18800000` (no chip string). HakiOS read **chip id 0x30214, firmware WLAN.HL.3.2.2-00650** on surya and calls it WCN3990 |

### Repo facts
- `Jagaimozito/ios-vayu` is the **POCO X3 Pro, SM8150-AC** (not Poco X2 / SM7250). My Dec 6 table also said SM7250: wrong.
- `HeliumStudio-Dev/hakios-xnu-kernel` does not exist; the repo is `HeliumStudio-Dev/hackios-xnu-kernel`.
- **The Dec 6 survey missed the most relevant repo:** `yavuzhanozyer/hakios-xnu-kernel`, a **surya** port of HakiOS (also cloned at
  `~/hakios-xnu-kernel`), with surya audio and Wi-Fi drivers. "Surya has no Wi-Fi code" was true only of ios-surya/ios-sweet.
  Our `origin/audio/hakios-surya-reference` branch already pointed to it.
- The sweet-specific repos (`dipa-studio/ios-sweet`, `yavuzhanozyer/ios-sweet`) have **no** Wi-Fi/audio/sensor files; the latter's last
  work is surya NT36672C touch (2026-10-25).

### Portability caveat (applies to all HakiOS-family code)
HakiOS common (`oosexgang`, and forks) starts from UEFI (Mu-Silicium) with its own loader, `CONFIG_HAKIOS_*` build and
`drivers/` tree on xnu-8796.121.2. ios-surya is an ABL + shim boot with a patch series on xnu-8796.141.3 and `SweetGPU`-style
drivers. Code is adaptable, not drop-in (loader-provided state such as UFS reads, SMMU setup and command DB must be replaced).
Licences of individual files were not checked.

---

## A. WI-FI

### Per repo
| Repo | Code / patches / userland | Latest Wi-Fi commit | Claim |
|---|---|---|---|
| **yavuzhanozyer/hakios-xnu-kernel** (surya) | `devices/surya/drivers/wifi/hakios.wcn3990.c` (2074 lines), `drivers/modem/` (mpss), `tools/modem_firmware.py`; in-kernel | 11-12 `c82aa71` surya's own board data `bdf_j20g.bin` sent first | **partial**: modem up; WLFW exchange to firmware-ready; copy engines; HTC ready; WMI SERVICE READY (11-05). WMI init + scan code exists (`wcn3990=5`); commits of 11-06 mention an SMMU global fault after the scan. No successful scan/join recorded in what I read |
| oosexgang/hakios-xnu-kernel (redwood) | `drivers/board/wifi.c`, `apple80211.c`, `qmi.c`, `BoardWLAN.cpp` | 11-29 `6744161` | Different chip (WCN6750, ath11k) |
| nomorecoolnicknames/hakios-sm8150 (vayu) | device repo on HakiOS common (new to this survey) | repo pushed 11-30 | **works** (WCN3990 on modem DSP): scan, WPA2 join, DHCP, HTTP 200 |
| qdizax-w/hakios-sm7125 (miatoll) | no wifi-named files; uses HakiOS `wifi/lx` Linux ath10k shim (`tools/mk-ath10k.sh`) | repo: 11-12 | **partial**: "not yet seen on the phone" (SMMU stream 0xc0, en0) |
| minhtritt1996/UniXNU-picasso (SM7250) | `wifi-ath10k/` (Linux ath10k port), `wifi-wcn3990/`, `drivers/NativeWlan`, handoff docs | 11-30 `8be7483` ath10k powersave off | **works-ish**: joins, DNS/NTP/TLS on the wire (v42 handoff); deauth/DHCP failures documented |
| HeliumStudio-Dev/hackios-xnu-kernel (raphael) | WCN3990/ath10k files (16) | not re-checked | picasso calls it connecting but unstable, re-enable fails |
| coreycusick/ios-guacamole | `userland/wland`, `wifisvc`, `xnu/patches/0139` | 11-29 `3ee7e4e` | **works**: WPA2, DHCP, HTTPS 200 |
| Jagaimozito/ios-vayu | `userland/wland`, `wifisvc`, `0138` pmem+RPMh, `0139`, iOS 27 wifi diffs | 11-27 `f6747cc` | **works** (README); "intermittently" in docs/ios27.md |
| NWylynko/ios-flame (Pixel 4) | `phone/wifi` (wland origin) | 10-22 `2f6311c` | **works** in Settings |
| hunterp110616-crypto/ios-redfin-pixel | `phone/wifi` (wland lineage) | 10-28 `f6fc88e` | code present; README "not working" list does not name Wi-Fi |
| defixoff/hakios-onyx | WCN7750 ath12k | **12-07** `2638afb` | new: scan, WPA2, DHCP, internet (different chip) |
| ios-surya / ios-sweet / android-a5y7lte/ios-vayu (default branch) | none | - | not started |

New since Dec 6: onyx WCN7750 bring-up (not our chip). Vayu's 12-06/12-07 commits are BT/audio/camera, not Wi-Fi.

### Mainline Linux reference
`drivers/net/wireless/ath/ath10k/` (`snoc.c`, `qmi.c`, `qmi_wlfw_v01.c`, `ce`, `htt`, `wmi`, `mac`). Binds `qcom,wcn3990-wifi`; no
WCN3998-specific ath10k code found. Downstream Android uses `drivers/soc/qcom/icnss.c` (`CONFIG_ICNSS=y`) plus Qualcomm's qcacld stack.

### Reusable
- Surya-specific bring-up up to WMI SERVICE READY (HakiOS surya driver), including modem boot, MSA assignment via TrustZone, board data.
- Radio layer: either the Linux-ath10k shim (picasso `wifi-ath10k/wifi/lx`, HakiOS `wifi/lx`) or the userland `wland` stack
  (+ `wifisvc`, `0139` en0/Apple80211). `wland` needs a `/dev/pmem` + RPMh kernel patch (`0138`); the in-kernel route does not.

### Missing on surya (ios-surya)
Modem PAS load and start (TrustZone), SMP2P, GLINK, QRTR; rmtfs/pd-mapper/TFTP services and UFS access for the modem file systems;
reserved memory for MPSS and WLAN MSA (`wlan_msa_region@97500000`, 1 MB) with SCM assign; SMMU context for the WLAN stream
(icnss `iommus` SID 0x240 mask 1 in the DT); WLFW client; copy engines/HTC/WMI/HTT radio driver; supplicant (WPA2) and an en0 +
Apple80211 face for wifid. ios-surya has none of these (its PAS patches are for TrustZone/GPU).

### Read before deciding
DT: `soc/qcom,icnss@18800000`, modem `qcom,pil-tz-generic` node, reserved-memory regions. Partitions: `modem` (FAT NON-HLOS: `modem.*`,
`wlanmdsp.mbn`, `bdwlan*`/`bdf_j20g.bin`), `modemst1`, `modemst2`, `fsg`, `fsc`, `persist` (backups of these exist in `~/surya-backup`;
keep out of git). HakiOS boot-args: `modem_sm7150=1 modem=1 ufs=2 wcn3990=N`.

---

## B. SOUND / AUDIO / HAPTICS

### Already on surya (ios-surya itself)
- `shim/surya_audio.c` (last 10-23 `d71cb72`): TAS256x probe, resets and **sound from both speakers** with CPU bit-banged I2S
  (SURYA_NOTES A5/A5c: 0x4c = bottom, 0x4d = earpiece). A test, not a playback path.
- `xnu/patches/0090`, `0092`: silent IOAudio2Device stub (10-24); mediaserverd stopped at "data exchange blocks".

### Per repo
| Repo | Code | Latest | Claim |
|---|---|---|---|
| **yavuzhanozyer/hakios-xnu-kernel** (surya) | `devices/surya/drivers/audio/hakios.tas256x.c` (1173 lines), common `drivers/audio/` (adsp, audio, sound, speaker, mic, guard), `drivers/haptic/` | 11-03 `480e4a3` left amplifier used | **works: both speakers, stereo, what iOS plays, volume** (ADSP + TERT MI2S, AFE 0x1004, SMMU SID 0x1b21). No speaker protection, **no mics**. Haptic: **missing** |
| qdizax-w/hakios-sm7125 | `hakios.miatoll_speaker.c`, `hakios.miatoll_haptic.c` | 10-30 / 10-29 | speaker **works** (TAS2562); **haptic works: AW8624 at 0x5a**, iOS Actuator (`aw8624=5`). No mic |
| nomorecoolnicknames/hakios-sm8150 (vayu) | HakiOS device repo + userland plugins | pushed 11-30 | speaker **and microphone work** (TAS2562/2564 via ADSP); jack silent; haptics work (PM8150B block, not AW8624) |
| Jagaimozito/ios-vayu | `userland/audio` (HAL plug-in), `vayu/patches/0013`, `userland/jb/haptic.c` | **12-07** `668013d` integrates BT/audio/cellular/camera from hakios-sm8150; `744f53d` default amp=1 | speaker **works**, haptics **work**, mic unconfirmed |
| coreycusick/ios-guacamole | `userland/audio`, `adsp`, `0226-0235` IOAudio2 stand-in | 11-16 `85adfbb` | in progress, no sound (TFA9874) |
| oosexgang/hakios-xnu-kernel (redwood) | `drivers/board/{audio,sound,speaker,mic,haptic}.c`, `components/audio/` | 11-18 `aa96236` | common base of the above |
| minhtritt1996/UniXNU-picasso | `hal/PicassoAudioPlugIn.c` etc., BT audio | 11-28 `eb6f489` | code present; no status claim found |
| wuxianlin/hakios_devices_dodge | AudioReach graph | - | works (AW88230); haptic works (PMIC) |
| superboyyy/hakios-arm64e-dada | `bsd/dev/redwood_{audio,sound,speaker,haptic}.c` | 10-30 `85896d8` | speakers work (CS35L43); mics in progress |
| GIT-LINCC/nx789j | AW88261 | repo 12-05 | "tuning" (speakers + earpiece route) |
| ios-redfin-pixel | `phone/audio` | - | README lists audio as not working |

**No repo drives WCD937x** (0 name hits for `wcd93`): wired headset, jack detection and the WCD analog mics have no ecosystem reference.

### Mainline / downstream reference
Mainline: `sound/soc/codecs/tas2562.c`, `wcd937x.c`, `wcd937x-sdw.c`, `wcd-mbhc-v2.c`, `lpass-rx-macro.c`, `lpass-tx-macro.c`,
`sound/soc/qcom/qdsp6/{q6afe,q6asm}.c`, `sdm845.c`/`sm8250.c` machine drivers, `drivers/soc/qcom/apr.c`, `drivers/remoteproc/qcom_q6v5_pas.c`.
Mainline has no `sm7150.dtsi` (only `pinctrl-sm7150.c`) and no AW8624 driver (`aw86927.c`, `drv260x.c` exist).
`msm-dai-q6-v2.c` is downstream (`techpack/audio`), not mainline; WSA883x is not on surya.
Surya downstream (`LineageOS/android_kernel_xiaomi_surya`, lineage-22.2): `techpack/audio/asoc/codecs/tas256x`, `.../wcd937x`; AW8624 enabled in defconfig.

### Reusable
- Speaker path proven on this model by HakiOS surya (adapt, see caveat); ios-surya's own amp/I2C/pin work agrees with it.
- CoreAudio HAL plug-in userland (`audio_plugin.c`, shared across guacamole/vayu/redfin/HakiOS) as an alternative to finishing the IOAudio2 stub.
- Haptics: miatoll's AW8624 driver is the same chip at the same address; bus, pins and reset differ.

### Missing on surya
ADSP PAS load/start, SMP2P, GLINK, APR (and QRTR); AFE/ASM/ADM client; TERT MI2S pins (GPIO 53-56) and DSP clock vote; SMMU context
for SID 0x1b21; in-kernel amp driver with a conservative level cap (no speaker protection); iOS-facing path (HAL plug-in or IOAudio2).
Earpiece/jack/mics: bolero macros + SoundWire + WCD937x, no reference. Haptics: GENI I2C on SE1 + AW8624 + iOS Actuator face.

### Read before deciding
DT: `tas256x@4c` (SE9), `haptic@5A` (SE1), `sm6150-wcd9375-snd-card`, ADSP `pil` node, `lpi_pinctrl@62b40000`. Firmware: `modem`
partition `image/adsp.*`; `/vendor/firmware` AW8624 waveforms and ACDB under vendor. Boot-args (HakiOS): `adsp=1 adsp_sm7150=1 sound=4 sound_below=96`.

---

## C. SENSORS

### Per repo
| Repo | Code | Latest | Claim |
|---|---|---|---|
| **oosexgang/hakios-xnu-kernel** | `drivers/board/ssc.c` (Qualcomm SSC over QMI service 400, protobuf), `fastrpc.c` (serves the sensor registry), `sensors_core.h`, `lsm6dso_core.h`, `bmi160_core.h`, `userland/src/hid_gyro.h` | 11-29 `6744161` | code in common; one board README (redmi-note-10-je: QMC6308/ICM4x6xx/TMD2755) says compass and auto-brightness **seen working** |
| **hunterp110616-crypto/ios-redfin-pixel** | `phone/sensors/` userland `sensd` (SEE client for accel, gyro, ALS, prox, compass, pressure into SweetHID services, orientation); 39 fastrpc files | 10-26 `75d2982` | code present; its README still lists sensors as not working (possibly stale) |
| GIT-LINCC/nx789j (SM8750) | `redwood_sensors.c`, sensor hook patches, `redwood_fingerprint.c` | 12-05 | sensors **work** (5/5 ADSP SSC); fingerprint is "Phase F1" only |
| HeliumStudio-Dev, manysuq (dipper) | `ssc`-named files | - | not checked |
| wuxianlin/dodge | alert slider only | - | partial |
| Jagaimozito/ios-vayu, guacamole, ios-flame | no sensor code | - | "most onboard sensors" not working (vayu) |
| yavuzhanozyer (surya), miatoll, picasso, ios-surya, ios-sweet, sm7325 | no sensor drivers | - | not started (SURYA_NOTES: parked) |

**Fingerprint:** no port claims matching. nx789j documents that the sensor's SPI bus is TrustZone-only, driven by a signed vendor TA;
surya's TEE drivers suggest the same (not verified).

### Mainline / downstream reference
Upstream IIO has chip drivers (`st_lsm6dsx`, `bmi160`, `bmi270`, `inv_icm42600`, `stk3310` (different part from stk3a5x)), usable only if the AP
owns the bus, which on surya it does not. Mainline `drivers/misc/fastrpc.c` covers the transport. Downstream: `drivers/sensors/sensors_ssc.c`
(only loads the DSP side) + vendor sensor HAL blobs and SSC JSON registry. The open `libssc` protocol shapes are what `ssc.c` follows.

### Reusable
`ssc.c` + `fastrpc.c` (in-kernel) or `sensd` (userland over a QRTR device and a motion/HID injection device). Both sit on a running ADSP + QRTR.

### Missing on surya
ADSP up (shared with audio), QRTR; fastrpc listener to give the sensors PD its registry; SSC client; surya sensor config and calibration;
a motion/HID service feeding backboardd/locationd (rotation, auto-brightness, proximity).

### Read before deciding
DT: `qcom,fastrpc-adsp-sensors-pdr` and the fastrpc/ADSP nodes. Phone: `/vendor/etc/sensors/config/*.json` (which IMU/ALS this unit has),
`dsp` partition (sensor skeleton libs), `persist` sensor registry/calibration. None of these were read in this survey.

---

## Headlines and rough effort (guesses, assuming adaptation to the ios-surya tree)
| Subsystem | Working-ish reference | Closest match | Rough effort |
|---|---|---|---|
| Sound (speakers) | Yes, **on surya** | yavuzhanozyer surya HakiOS | medium: ~1-3 weeks. Earpiece through the amp comes with it; mics/jack: large, no WCD937x reference |
| Haptics | Yes, same chip | miatoll AW8624 | small: days |
| Wi-Fi | Partial on surya; full on sibling chips (vayu, flame, guacamole) | yavuzhanozyer surya (to WMI ready) + an ath10k/wland radio layer | large: ~3-6 weeks |
| Sensors | Yes on other SoCs, none on SM7150 | oosexgang `ssc.c`+`fastrpc.c`, redfin `sensd` | large: ~2-4 weeks after the ADSP is up; fingerprint: no path seen |

Shared dependency: audio, sensors and Wi-Fi all need DSP boot via TrustZone plus SMP2P/GLINK/QRTR (ADSP for the first two, modem for
Wi-Fi), none of which ios-surya has yet.
