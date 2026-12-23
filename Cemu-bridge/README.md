# Windows Cemu bridge (final-test source)

This directory contains the final v20-test bridge (entry point `bridge_v19_fresh.py`), its older comparison scripts, generated-pattern/loopback tests, a controller profile, and optional Windows WASAPI helper source. No Cemu, Python runtime, wheel, helper binary or game files are included. See source-availability notice and root license notices.

1. Independently install Cemu, Python 3.13 x64, Pillow, windows-capture and PyAV 19.1.0; use a virtual environment. For example:
   `python -m pip install Pillow windows-capture av==19.1.0`.
2. Load `Vanilla-Switch2.xml` as a Wii U GamePad controller profile in Cemu. `INSTALL-CEMU-PROFILE.cmd` can copy it without overwriting an existing profile. Open Cemu's Separate GamePad view.
3. For optional process audio, build `audio-helper/cemu_audio_loopback.cpp` as described in its README and place the executable beside the scripts. Without it, disable audio with `VANILLA_AUDIO=0`; the provided START-CEMU.cmd disables audio automatically if the helper is absent. The helper captures only the exact Cemu process tree, not system or microphone audio.
4. Launch START-CEMU.cmd, or from the environment `python -u -B bridge_v19_fresh.py`. Enter your own PC LAN IPv4 and exact trusted Switch LAN IPv4, then on Switch choose Cemu, Setup, enter PC IP, Back, Connect.
5. Keep the ports private (WSU UDP 4404/4406; local DSU 26760). Do not forward them to the Internet. This mode requires a Cemu PC.

Tests: `python -B test_fresh_video_v19.py` and `python -B test_bridge_v19_loopback.py` use generated data and loopback; `test_cemu_capture_v19.py` is intended only for the isolated Cemu tester window. See README-v20-tests.txt for recorded host results. Actual physical test scope is in ../STATUS.md.

v0.20.2 improvements:
- Revalidate black letterbox bars on each non-native-size frame. A dark scene can no longer pin a crop that removes later edge content. To always preserve the full captured source area (including its original bars), run `START-CEMU.cmd --keep-bars` (or set `VANILLA_KEEP_BARS=1`).
- Reset queued compressed frames, PCM indices and motion/input on disconnect or replacement, including an immediate reconnect; never carry previous-session state into the new connection.
- Idle bridge waits on sockets rather than building DSU packets with no subscribers; active 60 FPS pacing is unchanged.
- Run `python -B test_session_and_crop.py` for regression tests using localhost and generated images. Both crop and immediate reconnect tests fail against the previous bridge. The full loopback test passed two three-second sessions with 179/181 decoded frames and 563 PCM packets each. In a separate two-second synthetic idle check, pump iterations dropped from 932 to 132 and unused DSU packets from 467 to zero. This is a Linux host observation, not a physical Switch 2 or Windows capture benchmark. Native-resolution images still take the unchanged no-copy path; revalidating black bars on a synthetic 1000x480 source added about 0.27 ms per frame on that host. This update does not establish a new physical-console performance result.
