// TV audio capture via the AX device final-mix callback (PLAN.md §4A.3).
//
// AXRegisterDeviceFinalMixCallback(AX_DEVICE_TYPE_TV, ...) hands us every
// mixed TV audio block before output. The callback runs on the AX audio
// frame thread every 3 ms, so it must stay tiny: clamp to int16, take the
// first two channels, push into a lock-free SPSC ring buffer. The
// wsu-stream net thread drains the ring into AUDIO packets.
//
// wut declares the callback parameter as void*; the actual layout is the
// well-known AXDeviceFinalMixData (verified against decaf-emu's sndcore2
// implementation):
//   0x0  int32_t **data      per-channel sample buffers
//   0x4  uint16_t channels   channel count per device
//   0x6  uint16_t samples    samples per channel in this block
//   0x8  uint16_t numDevices
//   0xa  uint16_t channelsOut
//
// A previously registered callback (rare, but possible) is chained.
//
// This file is part of Wii-Sec-U (GPL-3.0-or-later).
#include <atomic>
#include <cstring>

#include <sndcore2/core.h>
#include <sndcore2/device.h>

#include "stream_state.h"
#include "audio_ring.h"
#include "wsu_wiiu.h"

namespace wsu {
namespace {

struct AXDeviceFinalMixData {
    int32_t **data;
    uint16_t channels;
    uint16_t samples;
    uint16_t numDevices;
    uint16_t channelsOut;
};

// Single-producer (AX frame thread) / single-consumer (net thread) ring
// of interleaved stereo pairs. 8192 pairs ≈ 170 ms at 48 kHz.
constexpr size_t kRingPairs = 8192;
AudioRing<kRingPairs> gRing;
std::atomic<bool> gEnabled{false};
std::atomic<bool> gRegistered{false};
AXDeviceFinalMixCallback gChainedCallback = nullptr;

void finalMixCallback(void *rawData) {
    if (gChainedCallback != nullptr) {
        gChainedCallback(rawData);
    }
    if (!gEnabled.load(std::memory_order_relaxed) || rawData == nullptr) {
        return;
    }

    const auto *mix = static_cast<const AXDeviceFinalMixData *>(rawData);
    if (mix->data == nullptr || mix->channels == 0 || mix->samples == 0) {
        return;
    }

    const int32_t *left = mix->data[0];
    const int32_t *right = mix->channels >= 2 ? mix->data[1] : mix->data[0];
    if (left == nullptr || right == nullptr) return;

    gRing.write(left,right,mix->samples);
}

} // namespace

size_t audioRead(int16_t *out, size_t maxPairs) {
    return gRing.readFull(out,maxPairs);
}

void audioEnsureRegistered() {
    if (!gConfig.audio.load() || !netHostActive() || gRegistered.load()) return;
    // AX is initialized by the game, not by us — poll until it is.
    if (!AXIsInit()) return;

    AXDeviceFinalMixCallback previous = nullptr;
    AXGetDeviceFinalMixCallback(gConfig.gamepad ? AX_DEVICE_TYPE_DRC : AX_DEVICE_TYPE_TV, &previous);
    if (previous == &finalMixCallback) {
        gRegistered.store(true);
        return;
    }
    gChainedCallback = previous;
    if (AXRegisterDeviceFinalMixCallback(gConfig.gamepad ? AX_DEVICE_TYPE_DRC : AX_DEVICE_TYPE_TV,
                                         &finalMixCallback) == AX_RESULT_SUCCESS) {
        gRegistered.store(true);
        WSU_LOG("stream: %s audio tap registered", gConfig.gamepad ? "GamePad" : "TV");
    }
}

void audioInit() {
    gRing.reset();
    gRegistered.store(false);
    gEnabled.store(false);
    gChainedCallback = nullptr;
}

// Single consumer calls this after connection/config transitions. Never
// capture idle audio; flush stale samples before the next trusted stream.
void audioSetStreaming(bool active) {
    bool enable=active&&gConfig.audio.load()&&gRegistered.load();
    bool previous=gEnabled.exchange(enable);
    if(!enable||!previous)gRing.discard();
}

void audioShutdown() {
    gEnabled.store(false);
    // Restore the chained callback if we are still the registered one.
    if (gRegistered.load() && AXIsInit()) {
        AXDeviceFinalMixCallback current = nullptr;
        AXGetDeviceFinalMixCallback(gConfig.gamepad ? AX_DEVICE_TYPE_DRC : AX_DEVICE_TYPE_TV, &current);
        if (current == &finalMixCallback) {
            AXRegisterDeviceFinalMixCallback(gConfig.gamepad ? AX_DEVICE_TYPE_DRC : AX_DEVICE_TYPE_TV,
                                             gChainedCallback);
        }
    }
    gRegistered.store(false);
}

} // namespace wsu
