# Windows Cemu bridge (final-test source)

This directory contains the final v20-test bridge (entry point `bridge_v19_fresh.py`), its older comparison scripts, generated-pattern/loopback tests, a controller profile, and optional Windows WASAPI helper source. No Cemu, Python runtime, wheel, helper binary or game files are included. See source-availability notice and root license notices.

1. Independently install Cemu, Python 3.13 x64, Pillow, windows-capture and PyAV 19.1.0; use a virtual environment. For example:
   `python -m pip install Pillow windows-capture av==19.1.0`.
2. Load `Vanilla-Switch2.xml` as a Wii U GamePad controller profile in Cemu. `INSTALL-CEMU-PROFILE.cmd` can copy it without overwriting an existing profile. Open Cemu's Separate GamePad view.
3. For optional process audio, build `audio-helper/cemu_audio_loopback.cpp` as described in its README and place the executable beside the scripts. Without it, disable audio with `VANILLA_AUDIO=0`; the provided START-CEMU.cmd disables audio automatically if the helper is absent. The helper captures only the exact Cemu process tree, not system or microphone audio.
4. Launch START-CEMU.cmd, or from the environment `python -u -B bridge_v19_fresh.py`. Enter your own PC LAN IPv4 and exact trusted Switch LAN IPv4, then on Switch choose Cemu, Setup, enter PC IP, Back, Connect.
5. Keep the ports private (WSU UDP 4404/4406; local DSU 26760). Do not forward them to the Internet. This mode requires a Cemu PC.

Tests: `python -B test_fresh_video_v19.py` and `python -B test_bridge_v19_loopback.py` use generated data and loopback; `test_cemu_capture_v19.py` is intended only for the isolated Cemu tester window. See README-v20-tests.txt for recorded host results. Actual physical test scope is in ../STATUS.md.
