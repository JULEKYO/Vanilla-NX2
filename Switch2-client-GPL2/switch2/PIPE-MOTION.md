# Pipe audio and motion maintenance

The existing Pipe protocol remains unchanged. This is not a direct radio pairing feature. The upstream GUI at [pinned Vanilla source](https://github.com/vanilla-wiiu/vanilla/blob/9f205694e2f940278ae335adb370c8b660aa7195/gui/ui/ui_sdl.c) uses 48 kHz signed 16-bit little-endian stereo PCM, and passes accelerometer and gyro events through `vanilla_set_button` (SDL controller axes and SI units, see [SDL sensor convention](https://wiki.libsdl.org/SDL2/SDL_SensorType)). The NX2 client now supplies both using its existing public HID lifecycle and audio output worker.

- Pipe `inputs()` samples the existing six-axis hardware path, reverses the DSU coordinate/unit conversion and changes acceleration from native gravity-direction units to SDL acceleration units. `vanilla_set_motion` atomically updates the full six-axis snapshot; unavailable/stale/focus-loss samples clear the entire motion snapshot. Sensor teardown continues via the existing disconnect path. Wii U calibration, axis direction and gyro aiming accuracy require a physical test; this conversion is based on the documented coordinate convention, not a measured Wii U calibration.
- LibVanilla's 128-byte HID packet retains 16-bit little-endian accelerometer Z/X/Y at bytes 15..20 and signed 24-bit little-endian gyro roll/pitch/yaw at bytes 21..29. Existing upstream input packet scaling is unchanged. The new setter clamps extreme acceleration to the representable range and rejects non-finite samples. Final neutral input clears motion and buttons before closing the session.
- Audio starts on the first valid PCM event even when video has not appeared. Pipe's variable-length PCM packets use the existing bounded legacy PCM reassembly and independent AudioOut pump (unindexed; no Cemu sequence numbers). A worker startup failure retains direct AudioOut fallback. No new audio formats or microphone capture, no changed QoL volume/frame cap or Cemu protocol. Hardware output and actual RF transfer remain unverified.

Host test from Switch2-client-GPL2 (requires free local UDP ports):

```
cc -std=gnu11 -O2 -pthread -Ilib switch2/test_pipe_stream.c switch2/motion_sensor.c lib/vanilla.c lib/util.c lib/gamepad/*.c -lm -o /tmp/test_pipe_stream
/tmp/test_pipe_stream
```

This opens real loopback UDP sockets and exercises two Pipe CONNECT sessions, genuine HID serialization of distinct signed axes, invalid sample clear, signed PCM bytes reassembly, final neutral packet on disconnect while motion active, and reconnection. It does not open a Wii U connection. Existing Cemu HID conversion and bounded audio burst/re-prime tests are separate.
