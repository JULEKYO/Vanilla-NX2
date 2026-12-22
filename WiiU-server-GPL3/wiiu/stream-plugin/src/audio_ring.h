// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>

// One producer (AX final-mix callback), one consumer (net worker).
// Reads are transactional: a short ring isn't consumed until a whole PCM
// packet is ready. Consumer may discard stale data when a session ends.
template<size_t Capacity> struct AudioRing {
    int16_t pcm[Capacity*2]{};
    std::atomic<uint32_t> head{0}, tail{0};
    void reset() { head.store(0); tail.store(0); }
    void discard() { tail.store(head.load(std::memory_order_acquire),std::memory_order_release); }
    void write(const int32_t *l,const int32_t *r,uint32_t n) {
        uint32_t h=head.load(std::memory_order_relaxed),t=tail.load(std::memory_order_acquire);
        uint32_t free=Capacity-(h-t);if(n>free)n=free;
        for(uint32_t i=0;i<n;++i){size_t pos=((h+i)%Capacity)*2;pcm[pos]=clamp(l[i]);pcm[pos+1]=clamp(r[i]);}
        head.store(h+n,std::memory_order_release);
    }
    size_t readFull(int16_t *out,size_t n) {
        uint32_t t=tail.load(std::memory_order_relaxed),h=head.load(std::memory_order_acquire);
        if(!n||n>Capacity||h-t<n)return 0;
        for(size_t i=0;i<n;++i){size_t pos=((t+i)%Capacity)*2;out[i*2]=pcm[pos];out[i*2+1]=pcm[pos+1];}
        tail.store(t+static_cast<uint32_t>(n),std::memory_order_release);return n;
    }
private:
    static int16_t clamp(int32_t v){return v>32767?32767:v<-32768?-32768:static_cast<int16_t>(v);}
};
