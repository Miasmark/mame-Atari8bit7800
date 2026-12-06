# speakjet

An emulation of the Magnevation SpeakJet, the AtariVox's speech chip, by
Andrew Davie (MIT licence, see `LICENSE`), measured from two real AtariVoxes.

- Upstream: https://github.com/andrew-davie/SpeakJet
- Version: 0.5.10, commit `5e00b80` (2026-12-05)
- Files: `speakjet.c`, `speakjet.h`, `speakjet_tables.c` (included by
  `speakjet.c`) and `LICENSE`, unchanged. The upstream documentation,
  samples, tests and tools are not copied.

MAME builds it as the `speakjet` library (`scripts/src/3rdparty.lua`), with
`-ffp-contract=off` as upstream does, so that every compiler gives the same
samples. It is the voice of `atarivox_voice_device`
(`src/devices/bus/vcs_ctrl/atarivox.cpp`).
