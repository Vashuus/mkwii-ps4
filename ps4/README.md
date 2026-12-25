# PS4 bring-up

This directory is the PS4-specific build entry point. It is intentionally
separate from `ps5/`: the existing PS5 runtime, AGC renderer, and package
scripts are references, not PS4 implementations.

## Test console

Initial target reported for hardware validation: PS4 Slim, model family
CUH-20xxA (full suffix to confirm), firmware 14.04, GoldHEN v2.4b19.3. These
details have not been independently verified.

## Initial smoke target

`smoke/main.c` checks that a PS4-targeted executable reaches `main()` and can
write and flush standard error. It does not initialize graphics, read game
data, or represent a playable build.

The Docker build uses pinned revisions of [ps4-kit](https://github.com/iHaiDeeZ/ps4-kit),
the [OpenOrbis PS4 toolchain](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain),
and PacBrew's `ps4.cmake`, musl, and Orbis import libraries. The official
OpenOrbis release does not include the PacBrew CMake helper or the newer JIT
imports required by `ps4-kit`. It builds the PS4-targeted Clang/libc++
environment inside the image and does not install these tools on the host. The
first build downloads and compiles dependencies and may take several minutes.

```sh
./ps4/build-smoke-docker.sh
```

The expected output is
`artifacts/ps4-smoke/mkwii_ps4_smoke_eboot/eboot.bin` and
`artifacts/ps4-smoke/package/IV0000-MWPS40001_00-SMOKETEST0000000.pkg`.
The package is a fake/homebrew PKG with a smoke-specific title ID; it is checked
with `pkg_validate` and extracted to confirm it contains both the eboot and SFO.
The packaging image uses Ubuntu 20.04 only to satisfy OpenOrbis PkgTool's older
native runtime dependencies. It is separate from the compiler image and has no
network access when building the package.

## Diagnostics app

`diagnostics/main.cpp` is a separate CPU-framebuffer test app. It cycles through
color bars, checkerboard, and an animated RGB gradient; displays live
DualShock 4 buttons, sticks, and triggers; plays two short, low-level tones on
request; and shows the reported console family, firmware, current display
resolution, and recent logs. Audio opens in 48 kHz mono first, then retries
with the supported stereo format if mono fails. The firmware and resolution
are queried at runtime. The model string is the user's reported `CUH-20xxA`
family, not a hardware-detected value, and its exact suffix remains
unconfirmed.

Controls: D-pad left/right changes pages, up/down changes the screen pattern,
Cross plays the tones, Triangle requests a short low-intensity rumble, and
Options exits. No tone or vibration runs automatically. The generated tone is
limited to 8% digital amplitude; lower the TV/headphone volume before testing.
The on-screen ring buffer contains this app's own diagnostic messages, not
arbitrary GoldHEN/system Klog entries; those remain available from the host.
Application messages use the `[mkwii-ps4-diagnostics]` prefix for filtering
Klog, and button presses are logged by name.

The app does not open a network connection to the desktop. It writes
diagnostics to `stderr`; the host reads them through the console's separate
Klog service. Version `01.05` adds a unique startup marker so a fresh launch
can be distinguished from buffered messages left by earlier runs. It does not
change network behavior.

Build the diagnostics eboot and a separate fake/homebrew PKG with:

```sh
./ps4/build-diagnostics-docker.sh
```

This reuses the already-built pinned compiler and packaging images and does not
deploy or launch the app on the console. The PKG has title ID `MWPS40002`,
separate from the smoke package, and includes the ps4-kit license notice for
the bitmap font used by the diagnostic UI. The package is validated and
extracted locally before it is saved under
`artifacts/ps4-diagnostics/package/`.

## First console run

Run date: 2026-12-25. The user reported the diagnostics app running and the
screen/controller test succeeding. Filtered Klog confirms VideoOut initialized
at 1280x720, system software 14.040.001, a connected controller, button
events, and successful vibration start/stop calls (`rc=0`).

Audio remains unverified: the user had headphones connected to the controller
but heard no tone. `sceAudioOutInit` returned 0, but `sceAudioOutOpen`
returned `0x809b0001`; subsequent Cross presses logged that audio output was
unavailable, so this run never reached actual tone playback.

Follow-up console run: package version `01.01` was installed and launched.
The filtered Klog showed that both mono and the stereo fallback failed with
`0x809b0001`; later Cross presses confirmed that no output handle was
available, so no samples were submitted. This rules out mono-only formatting
as the cause, but does not establish why the port cannot be opened.

Follow-up console run: version `01.02` is confirmed by its startup marker,
`opening AudioOut after the first VideoOut frame`, and the system-state log.
`sceAudioOutGetSystemState` returned 0 and reported `loudness=-70.00`.
Changing AudioOut initialization to after the first VideoOut frame did not
resolve the failure: mono and stereo both still returned `0x809b0001`. Cross
presses again confirmed that no output handle was available, so the app did
not submit samples. The value `-70.00` is recorded as reported; its meaning
and the cause of the open failure have not been established.

The user confirmed that ordinary menu/game audio is audible over Chiaki while
the PS4 output device is set to TV/AV. This verifies the stream's normal audio
path, but not the diagnostics app's AudioOut handle, since it failed before
submitting any samples. Public PS4 source references commonly open the shared
MAIN port with `ORBIS_USER_SERVICE_USER_ID_SYSTEM` (`0xFF`); a public
implementation also labels `0x809b0001` as a device-service invalid-user
error. These are clues, not authoritative Sony documentation.

Version `01.03` console test: `sceAudioOutOpen` with SYSTEM user 255 and mono
returned handle `0x20000007`; the app then completed both test tones without
an `sceAudioOutOutput` error. The user reported hearing the tones but feeling
they sounded alike. They are 440 Hz and 880 Hz, an octave apart (the same note
class at different octaves). The initial-user attempts were skipped because
the SYSTEM attempt succeeded. This strongly suggests the MAIN port needs the
system user on this setup, though it does not establish a universal API rule.

Version `01.02` built successfully, and its PKG passed validation and
extraction checks. PKG SHA-256:
`d3b0f02b077ad753f444a96bf1b2c606f093aa4b555bb1dc00c76c8058c67c1f`;
eboot SHA-256:
`838015b7af6897171efd045011a04f84db3494595e59806ddddcbbe7b201ca7a`.

Version `01.03` tests the MAIN-port user-ID hypothesis. The local Docker build
completed and its PKG passed validation and extraction checks. The console
test result is recorded above. PKG SHA-256:
`425eef3417f1af671f82279c26997559e81ea55e6d84c7bf075a2b5ffd1c723d`;
eboot SHA-256:
`dd1cddd58ef73cb08ebfbcee03510926ab7623d04801d09b243c2f970b252c1b`.

The earlier `01.01` local Docker build completed and its PKG passed validation
and extraction checks. PKG SHA-256:
`c6187b63984c47aa05028cecbd745eb84210e63afd3e7a40131146ed17e5892e`;
eboot SHA-256:
`b5e56fbca650066bb071070b0f335d83bc0170acd026a77435bc344fdd9fafaf`.

The `sceVideoOutUnregisterBuffers` warning (`0x80290009`, `RESOURCE_BUSY`)
occurred when the user deliberately pressed Options to exit after the initial
test. Version `01.04` adds a bounded wait for the final submitted flip before
unregistering buffers and records wait failures explicitly. It also advances
the tracked flip argument only after `sceVideoOutSubmitFlip` succeeds. The
Docker build and package validation passed. Version `01.05` tested this cleanup
path on-console: the final-flip wait completed, but unregister still returned
`0x80290009` (`RESOURCE_BUSY`). The app logged its exit and closed; VideoOut
buffer cleanup is not yet clean. PKG SHA-256:
`91bdac2552c28dec05f5383d1644b96cc09595a4e39182acf6a96f9ac94d9f51`;
eboot SHA-256:
`4c9f8f6d73b4f6231b5c5fee02d1a680fca5a8d49cf10d0db8885b6bae0e42fe`.

Version `01.05` adds only the explicit startup marker for correlating a fresh
Klog capture; it is not a network fix. The local build and PKG validation
passed. The console Klog capture matched `diagnostics app starting (build
01.05)`, `VideoOut ready: 1280x720`, and controller button events, confirming
the log path and app startup. Pressing Options logged the expected app exit,
but buffer unregistration still failed as noted above. PKG SHA-256:
`b97d9054b3723e67482aaa024248e376f311d6d03afb8a5ad95b940772687d50`;
eboot SHA-256:
`d6567cefb5fd80f14e4ad018ecc68bccd6d1ff3133e26041b9565d34ee150ae1`.

The console is reported as a PS4 Slim CUH-20xxA family; the exact suffix is
unknown. Firmware was read from the console as 14.040.001. GoldHEN
v2.4b19.3 is user-reported. Build inputs were OpenOrbis v0.5.4 and ps4-kit
revision `4bdb08c`. The PKG for this run is
`IV0000-MWPS40002_00-PS4DIAGNOSTICS00.pkg`, SHA-256
`60a2de7fc8e4feb21c8c88d9bedf48045aaaea764236e0e53a0ac398cc58eeaf`;
its eboot SHA-256 is
`7711f1d5e7981030ddc8f4c3fb77adf971541b88c20d13004b33f5b3f6b58f8b`.
Only these relevant, user-ID-free results are recorded here; the raw Klog
capture is not retained.

Successful compilation and package validation do not prove full console
compatibility. The initial direct-framebuffer/controller run is recorded above;
the mono AudioOut open call matched the pinned ps4-kit example but failed on
the console with `0x809b0001`; the `01.01` stereo retry failed identically.
The `01.02` build was confirmed running on-console, but opening AudioOut after
the first frame still fails in both formats. System-state lookup succeeds and
reports loudness `-70.00`, whose interpretation remains unverified. Version
`01.03` opened the MAIN port with SYSTEM user and emitted both tones. The user's
report that they sounded alike is consistent with the chosen octave interval.
The shutdown warning is recorded separately. This script only creates local
artifacts; it does not deploy anything to the console, build Mesa/RADV, or
install any tools on the host.

## Planned layout

- `smoke/`: minimal toolchain and console bring-up programs.
- `diagnostics/`: direct-framebuffer, controller, audio-output, and system-info
  test app; it does not exercise RADV/Vulkan or the game runtime.
- `runtime/`: PS4 implementations of services shared with the translated game.
- `gpu/`: PS4 rendering backend experiments; RADV/Vulkan is the primary
  candidate, with small alternatives kept isolated until tested.
- `cmake/`: PS4 build helpers, separate from the existing PS5 CMake files.
- `tests/`: host-side and console-side checks for PS4-specific behavior.

The smoke and diagnostics targets are implemented as bring-up utilities. The
other directories will be added when their first implementation or test is
ready.
