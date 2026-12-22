# Before publishing

The maintainer has approved the public source repository; binary releases remain subject to the checks below.
- [x] Maintainer approved the public source repository.
- [ ] Choose explicit licenses for the independent Cemu adapter/profile and WASAPI helper; verify authorship/rights to all changes. The GPL-2.0-only client and GPL-3.0-or-later Wii U server retain upstream terms.
- [ ] Preserve upstream authorship notices, GPL license texts and source changes; retain Jost SIL OFL and Dear ImGui MIT notices.
- [ ] Verify binary distribution separately: toolchain/SDK and FFmpeg/x264 build flags, linked dependencies and GPL/LGPL obligations, corresponding source, notices and relinking materials as applicable. This source package does not include them.
- [ ] Do not add a Nintendo soundtrack, commercial icons/graphics, firmware, ROMs, keys or proprietary SDK. The included homebrew icon is original UI art; choose project name/branding to avoid misleading affiliation. Optional menu music is absent from the source distribution.
- [ ] Inspect any new settings/config/archive for personal IPs, saved pairing credentials, device IDs, user paths, private logs, downloads or build artifacts. Do not publish SD settings or telemetry files. Synthetic example addresses and standardized upstream network constants are not personal endpoint settings.
- [ ] Clearly document the current hardware test scope, notably that public silent v0.20 build remains compile-tested only, real Wii U LAN unverified and native pairing not implemented. Record actual test results without personal endpoints.
- [ ] Review upstream CI workflow and configure public repositories deliberately before enabling CI secrets, release automation or binary uploads.
- [ ] Build/test on a clean environment from README. Use the actual Nintendo Switch 2 hardware and Wii U only with independently authorized homebrew environments.
- [ ] Verify and approve each distributable binary before publishing release assets.

## Independently installed dependencies
Reference original project and dependency license pages for the exact versions you build: Vanilla upstream GPLv2, Wii-Sec-U GPLv3+, devkitPro/devkitA64 and portlibs, libounce/libnx, FFmpeg (configuration-dependent GPL/LGPL), x264 (GPL/commercial terms), dav1d, libopus/opusfile/libogg, zlib, Python, pillow, windows-capture, PyAV, Cemu, Windows SDK. Do not assume one project license covers all dependencies.

## Export verification recorded
- Native v0.20 silent build succeeded using the pinned devkitPro/libounce toolchain. menu.opus and menu_music_data.o absent; no generated NRO/ELF/object is packaged.
- Final Cemu bridge and helper example Python files parsed without syntax errors. Prior final host tests and private physical Cemu session are documented separately; this packaging pass did not repeat hardware tests.
- Source-only content audit excludes compiled binaries, SDK, runtime, archives containing executables, private menu audio, saved settings and diagnostic logs. The homebrew icon and open-font files are intentional assets.

The upstream automated release workflow is intentionally omitted from this public repository; all release assets will be reviewed and published manually. Upstream project links remain in LICENSE-NOTICES.md.
