// SPDX-License-Identifier: GPL-3.0-or-later
// Vanilla optional WSU1 kind 13, independent implementation of its wire
// fields. DSU units and Cafe VPAD layout verified against WUT 1.9.1 headers
// and published Cemu DSU/Cafe conventions. No Cemu source code is embedded.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cmath>

namespace wsu {
constexpr uint8_t kMotionPacketType = 13;
constexpr size_t kMotionPacketBytes = 22;
constexpr uint32_t kMotionFreshMs = 150;

struct MotionWire {
    bool valid = false;
    uint64_t timeUs = 0;
    int16_t accel[3]{}, gyro[3]{}; // DSU acceleration G*2048, angular velocity deg/s*16
};
inline uint16_t motionU16(const uint8_t *p) {
    return uint16_t(uint16_t(p[0]) << 8 | p[1]);
}
inline bool parseMotion(const uint8_t *p, size_t n, MotionWire &out) {
    if (!p || n != kMotionPacketBytes || p[0] != 0 || p[1] > 1) return false;
    MotionWire m{};
    m.valid = p[1] != 0;
    if (m.valid) {
        for (unsigned i = 0; i < 8; ++i) m.timeUs = (m.timeUs << 8) | p[2+i];
        if (!m.timeUs) return false;
        for (unsigned i = 0; i < 3; ++i) {
            m.accel[i] = static_cast<int16_t>(motionU16(p+10+2*i));
            m.gyro[i] = static_cast<int16_t>(motionU16(p+16+2*i));
        }
    }
    out = m;
    return true;
}

struct MotionSample {
    float accel[3]{}, gyro[3]{}, relativeAngle[3]{};
    float magnitude = 0, variation = 0;
};
// Cafe VPAD axes are not DSU axes. DSU x/y/z acceleration and pitch/yaw/roll
// angular velocity are mapped using the independently documented API units;
// the VPAD gyro and relative rotation outputs use turns/sec and turns.
// This does not claim absolute/fused attitude or magnetometer emulation.
inline MotionSample convertMotion(const MotionWire &w) {
    MotionSample m{};
    m.accel[0] = -float(w.accel[0])/2048.f;
    m.accel[1] =  float(w.accel[1])/2048.f;
    m.accel[2] = -float(w.accel[2])/2048.f;
    m.gyro[0] = -float(w.gyro[0])/5760.f;
    m.gyro[1] = -float(w.gyro[1])/5760.f;
    m.gyro[2] =  float(w.gyro[2])/5760.f;
    for (float a : m.accel) m.magnitude += a*a;
    m.magnitude = std::sqrt(m.magnitude);
    return m;
}

// Owns one trusted-session P1 motion stream; caller serializes access with
// the existing RemoteInput mutex. Duplicate sensor samples never extend
// freshness or get integrated twice. The packet sequence rejects reordering,
// including delayed invalid packets. Invalid or stale input releases motion.
class RemoteMotion {
  public:
    void reset() { *this = RemoteMotion{}; }
    bool update(const MotionWire &wire, uint16_t seq, uint32_t nowMs) {
        if (haveSeq_ && uint16_t(seq-lastSeq_) >= 0x8000u) return false;
        if (haveSeq_ && seq == lastSeq_) return false;
        haveSeq_ = true;
        lastSeq_ = seq;
        if (!wire.valid) { active_=false; return true; }
        if (haveTime_ && wire.timeUs <= timeUs_) return false;
        MotionSample m = convertMotion(wire);
        if (active_ && uint32_t(nowMs-freshMs_) < kMotionFreshMs && wire.timeUs > timeUs_ && wire.timeUs-timeUs_ <= 100000u) {
            float dt = float(wire.timeUs-timeUs_)/1000000.f;
            for (unsigned i=0;i<3;i++) {
                // Relative per-axis turns; no absolute orientation/fusion claim.
                m.relativeAngle[i] = std::remainder(sample_.relativeAngle[i]+.5f*(sample_.gyro[i]+m.gyro[i])*dt,1.f);
                float diff=m.accel[i]-sample_.accel[i];
                m.variation += diff*diff;
            }
            m.variation=std::sqrt(m.variation);
        }
        sample_=m;haveTime_=active_=true;timeUs_=wire.timeUs;freshMs_=nowMs;
        return true;
    }
    bool get(uint32_t nowMs, MotionSample &out) const {
        if (!active_ || uint32_t(nowMs-freshMs_) >= kMotionFreshMs) return false;
        out=sample_;return true;
    }
  private:
    bool haveSeq_=false,haveTime_=false,active_=false;
    uint16_t lastSeq_=0;
    uint64_t timeUs_=0;
    uint32_t freshMs_=0;
    MotionSample sample_{};
};
} // namespace wsu
