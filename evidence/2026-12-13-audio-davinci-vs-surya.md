# Audio head start: davinci (TFA9874) and yavuz's surya driver (TAS2562), 2026-12-13

Read only; nothing built or run. "Works"/"heard" are the other projects' claims unless marked ours.
Sources: davinci `drivers/board/{sound.c,tfa9874.h,adsp.c}` at kernel commit 870d7723; yavuzhanozyer/hakios-xnu-kernel
main: `devices/surya/drivers/audio/hakios.tas256x.c`, `drivers/audio/hakios.{adsp,sound,guard}.c`,
`userland/src/audio_plugin.c`.

## Main finding
Use yavuz's surya driver as the reference, not davinci's. It is for this phone: both TAS2562s, iOS playback and volume
heard (device.conf, 2026-11-03).

## TFA9874 (davinci) vs TAS2562 (surya)
| | davinci | surya |
|---|---|---|
| Amp | one TFA9874, 0x34, I2C by hand on GPIO 53/54 | 0x4c (bottom) and 0x4d (top; ours, A5c), QUP1 SE3 @0xa8c000 |
| Reset | GPIO 12, active high | 0x4c: GPIO 91; 0x4d: PM6150L GPIO 8 (SPMI write) |
| Port | primary MI2S, AFE 0x1000, clock 0x100, GPIO 49-52 | tertiary MI2S, AFE 0x1004, clock 0x104, GPIO 53-56 |
| Wire | 48 kHz, 24 in 32-bit slots, 3.072 MHz | same |
| Set-up | register script traced from Android (`tfa9874.seq`), no datasheet | plain registers, as Linux `tas2562.c` |
| Volume | none; samples attenuated in software, floor -30 dB | amp digital volume, book 0 page 2, 0x0c-0x0f |
| Faults | script's [ok] reads; reset pin as hard stop | reg 0x24 bit 0 over-temp, bit 1 over-current |

Nothing in the TFA register handling carries over. What does: stop on any fault and on panic, start the amp only while
the clock runs, fade in and out.

## TAS2562 sequence (yavuz)
Book 0, software reset; revision 0x7d high nibble 1 (the left one has read 0: they accept it if TDM_CFG0-2 are the
reset values 09 02 0a); PWR_CTL 0x02 low nibble 0x0e shutdown, 0x0c active (I/V sense off), upper nibble preserved
(left reads 0x8e); TDM_CFG0 = 48 kHz, I2S frame start; CFG1 offset 1; CFG2 channel | 24-bit | 32-bit slot; right amp
takes the right channel, left the left. Volume to muted before power-up.

## DSP side
- ADSP: PAS through TrustZone, memory 0x95700000 size **0x1e00000** on surya. davinci's `chip_sm7150()` hardcodes
  0x2600000, which on surya would overlap the WLAN MSA at 0x97500000: do not copy it.
- Our `fw-pull/audio-adsp/adsp.mdt` loadable span is 30.0 MB (linked at 0x93c00000, relocatable): exactly 0x1e00000.
- SMMU stream for audio: surya 0x1b21 (in surya's DT), davinci 0x1801. The same SMMU is used by Wi-Fi: share one lock.
- Stream path: ASM session, ADM device open (topology "none"), AFE port.

## Speaker protection
Neither runs the DSP's protection. Both feed samples through `guard.c`/`hakios.guard.c`: 200 Hz high-pass, three power
averages, peak limiter, and up to 12 dB gain by default (`sound_gain`). The surya device.conf line (11-03) says
"no speaker protection"; whether the guard was in that run is not checked. Keep levels low (`sound_below`) until checked.

## iOS side (likely the biggest saving)
`userland/src/audio_plugin.c` is a CoreAudio HAL plug-in (`/System/Library/Audio/Plug-Ins/HAL`) that presents
"Speaker", "Codec", "Actuator" and writes to `/dev/hakios-audio`. It avoids IOAudio2, where our stub work (patches
0090/0092) stopped at unknown structures. Surya playback was on an XNU 8796 kernel; which iOS version this copy of
the plug-in was tested with is not checked.

## Not read
The ADSP boot code in detail, microphones, sensors.
