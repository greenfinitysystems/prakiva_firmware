#pragma once
#include <cstdint>

namespace prakiva {
struct Dht11FrameStatus {
    const char *reason="none";
    unsigned pulse=0;
    uint32_t elapsedUs=0;
};
// Read an already-started DHT11 response. Deadlines use elapsed microseconds,
// not CPU-frequency-dependent loop counts. Callers protect only this bounded
// capture, never the 20 ms start signal. Unsigned subtraction handles rollover.
template<class Input>
bool readDht11Frame(Input &input,uint8_t (&bytes)[5],Dht11FrameStatus &status) {
    constexpr uint32_t pulseLimitUs=200,frameLimitUs=8000;
    const uint32_t frameStart=input.micros();
    status=Dht11FrameStatus{};
    auto finish=[&](bool valid){status.elapsedUs=uint32_t(input.micros()-frameStart);return valid;};
    for(auto &byte:bytes)byte=0;
    auto pulse=[&](bool high,uint32_t &duration,bool allowZero=false) {
        const uint32_t start=input.micros();
        for(;;) {
            const uint32_t now=input.micros();
            if(uint32_t(now-frameStart)>=frameLimitUs){status.reason="frame_timeout";return false;}
            if(uint32_t(now-start)>=pulseLimitUs){status.reason="pulse_timeout";return false;}
            if(input.high()!=high){duration=uint32_t(now-start);if(!duration&&!allowZero){status.reason="missing_pulse";return false;}return true;}
        }
    };
    uint32_t low=0,high=0;
    // Capture begins partway through the response LOW. Its remaining tail may
    // be arbitrarily short; a missing sensor is still rejected by the HIGH timeout.
    if(!pulse(false,low,true))return finish(false);
    status.pulse=1;
    if(!pulse(true,high))return finish(false);
    for(unsigned bit=0;bit<40;++bit) {
        status.pulse=2+bit*2;
        if(!pulse(false,low))return finish(false);
        ++status.pulse;
        if(!pulse(true,high))return finish(false);
        bytes[bit/8]=uint8_t((bytes[bit/8]<<1)|(high>low?1:0));
    }
    const bool valid=uint8_t(bytes[0]+bytes[1]+bytes[2]+bytes[3])==bytes[4];
    if(!valid)status.reason="checksum";
    return finish(valid);
}
}
