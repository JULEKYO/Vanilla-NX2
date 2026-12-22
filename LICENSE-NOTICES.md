# Component licensing and origin

- `Switch2-client-GPL2/`: GNU General Public License version 2 only.
  Original Vanilla upstream: https://github.com/vanilla-wiiu/vanilla,
  commit 9f205694e2f940278ae335adb370c8b660aa7195. Preserve copyright
  notices, license and modifications; corresponding source is included.
  The native client independently implements the WSU1 wire protocol and
  does not embed GPLv3 Wii-Sec-U implementation code.
- The client's bundled Jost typefaces retain their SIL Open Font License
  1.1 in switch2/fonts/Jost-LICENSE.txt. The included homebrew icon is an
  original UI-render crop, not a Nintendo logo or commercial game asset.
- `WiiU-server-GPL3/`: Wii-Sec-U contributors,
  https://github.com/DoperDodge/Wii-Sec-U, commit d56b288,
  GPL-3.0-or-later, including separate modifications and patch,
  upstream README and COPYING/LICENSE. Bundled Dear ImGui retains
  its own MIT license in pc/third_party/imgui/LICENSE.txt.
- `Cemu-bridge/`: original independent adapter scripts and controller profile,
  plus the independent process-scoped WASAPI helper source. No explicit
  license header was present in the supplied adapter or helper.
  These separate components are included under source availability only;
  no additional explicit license grant is made. The project maintainer may
  choose a license for rights they control. See Cemu-bridge/SOURCE-AVAILABILITY.md.
  Do not assume proprietary third-party code or media is relicensed. This source-only
  candidate does not include Cemu, Python, Pillow, windows-capture, PyAV, Zig, Windows SDK or
  FFmpeg/x264 binaries. The helper uses documented Microsoft WASAPI APIs;
  source references are in Cemu-bridge/audio-helper/README-PL.txt. Each separately installed dependency has its own
  license. If releasing built binaries, review all linked library licenses
  and applicable GPL/LGPL obligations (including FFmpeg build flags and
  libx264 if used), supply the required corresponding sources, notices and
  installation/relinking information as applicable.
- No Nintendo firmware, proprietary console files, ROMs, game graphics or
  soundtrack are distributed. A private testing build used a local audio
  recording; it is deliberately not included in this package.
- Keep GPLv2-only client and GPLv3-or-later server separate work products.
  Their independent network communication is not source-level linking.

This export preserves existing license terms; no new license grant is made by preparing it.
