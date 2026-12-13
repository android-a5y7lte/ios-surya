# Ecosystem check (2026-12-13), delta since 2026-12-11

Read-only `gh api` calls and sunfish's docs. Nothing built from other repos. "Works" = what a repo claims.
Commit titles were keyword-scanned; diffs were not read unless said.

## Flagged topics
| Topic | Finding |
|---|---|
| Wi-Fi spinner / status bar | **Solved in sunfish** (`docs/notes-history.md`, 2026-10-29 and 11-07): WiFiKit spins until it sees an IP under the en0 Wi-Fi service in `preferences.plist`. We had a mismatched service ID; fixed in `sweet-wlan.c` (e28ca7a). Result on the phone not yet confirmed |
| Remembering networks | sunfish: `tools/sweet-known-networks.py` (wifid "GET KNOWN NETWORKS LIST err=2", which we also log), `libhakios-scanage` shim for auto-join (scan timestamps 0), keychain items lost if reset minutes after saving, passwords in the AppleKeyStore stand-in's keychain |
| Audio (TAS2562 + ADSP) | No new surya/TAS2562 source (yavuzhanozyer unchanged since 11-22). sunfish: mic records through iOS's stack, `glink_ssr` cleanup "towards the audio DSP" (2f81f55). davinci b86913f only notes DSP wiring |
| Sensors | No new commits found by title |
| Safari / WebKit | Nothing by title |
| Wallpaper deadlock | Nothing by title. defixoff/hakios-onyx ad3c0b2 mentions an "assetsd" fix (we see assetsd aborts) |
| Turnip / mesa | defixoff/hakios-onyx: active Turnip tuning (submit preamble, concurrent binning, A8xx, not our A618). chenlumina/hakios-mesa-ci (11-22), xdtbp/judyln-ios (12-04) |

## Repos
- lopro104 sunfish kernel: commits 12-11 (modem restart `kern.sweet_mpss_restart`, baseband, camera); nothing since on
  `ios-sunfish`. Device repo: cameras, mic.
- Pistachio-Project/hakios-davinci: 3 commits (Wi-Fi by default, loader payload address, readme).
- oosexgang: one readme commit. guacamole: "continues as Project Relish". miatoll, sm7325, yavuz, dada, sm7125,
  sm8150: nothing new.
- **Jagaimozito/ios-vayu now returns 404** (we have a clone of 02ca0a5 in this session's scratch space only).
- redfin: no repository found by search.
- New since 12-11 (30 `hakios` hits), none inspected beyond title and README: many SM8250/8350/8475/8750, MTK,
  Exynos, Tensor ports. NoNameBuilder/hakios (Galaxy A71, XNU 26/27, SM780G per its README).
