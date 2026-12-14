#include "notification_sound.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

using WaveData = std::vector<unsigned char>;
constexpr uint32_t SAMPLE_RATE = 22050;
constexpr double PI = 3.14159265358979323846;

void Write16(WaveData& data, size_t offset, uint16_t value) {
    data[offset] = static_cast<unsigned char>(value & 0xff);
    data[offset + 1] = static_cast<unsigned char>((value >> 8) & 0xff);
}

void Write32(WaveData& data, size_t offset, uint32_t value) {
    Write16(data, offset, static_cast<uint16_t>(value & 0xffff));
    Write16(data, offset + 2, static_cast<uint16_t>((value >> 16) & 0xffff));
}

WaveData BuildPreset(int preset) {
    const double duration = preset == NotificationSound::WARM_DOUBLE ? 0.27 : 0.21;
    const size_t frameCount = static_cast<size_t>(SAMPLE_RATE * duration);
    WaveData wave(44 + frameCount * sizeof(int16_t), 0);

    std::memcpy(wave.data(), "RIFF", 4);
    Write32(wave, 4, static_cast<uint32_t>(wave.size() - 8));
    std::memcpy(wave.data() + 8, "WAVEfmt ", 8);
    Write32(wave, 16, 16);
    Write16(wave, 20, 1);
    Write16(wave, 22, 1);
    Write32(wave, 24, SAMPLE_RATE);
    Write32(wave, 28, SAMPLE_RATE * sizeof(int16_t));
    Write16(wave, 32, sizeof(int16_t));
    Write16(wave, 34, 16);
    std::memcpy(wave.data() + 36, "data", 4);
    Write32(wave, 40, static_cast<uint32_t>(frameCount * sizeof(int16_t)));

    double phase = 0.0;
    for (size_t i = 0; i < frameCount; ++i) {
        const double time = static_cast<double>(i) / SAMPLE_RATE;
        const double progress = time / duration;
        double frequency = 0.0;
        double harmonic = 0.0;

        switch (preset) {
        case NotificationSound::WARM_DOUBLE:
            frequency = time < 0.105 ? 660.0 : 880.0;
            harmonic = 0.12;
            break;
        case NotificationSound::GENTLE_SLIDE:
            frequency = 1160.0 - 470.0 * progress;
            harmonic = 0.0;
            break;
        default:
            frequency = 760.0 + 250.0 * progress;
            harmonic = 0.18;
            break;
        }

        phase += (2.0 * PI * frequency) / SAMPLE_RATE;
        const double attack = std::min(1.0, time / 0.012);
        const double release = std::min(1.0, (duration - time) / 0.045);
        const double envelope = std::max(0.0, attack * release) * std::exp(-time * 4.2);
        const double tone = std::sin(phase) + harmonic * std::sin(phase * 2.0);
        const double sample = tone * envelope * 0.075 * 32767.0;
        const int16_t pcm = static_cast<int16_t>(std::clamp(sample, -32767.0, 32767.0));
        Write16(wave, 44 + i * sizeof(int16_t), static_cast<uint16_t>(pcm));
    }

    return wave;
}

const std::array<WaveData, NotificationSound::PRESET_COUNT>& Presets() {
    static const std::array<WaveData, NotificationSound::PRESET_COUNT> presets = {
        BuildPreset(NotificationSound::SOFT_CHIME),
        BuildPreset(NotificationSound::WARM_DOUBLE),
        BuildPreset(NotificationSound::GENTLE_SLIDE),
    };
    return presets;
}

} // namespace

void NotificationSound::Play(int preset) {
    if (preset < 0 || preset >= PRESET_COUNT) {
        preset = SOFT_CHIME;
    }

    const WaveData& wave = Presets()[static_cast<size_t>(preset)];
    ::PlaySoundW(reinterpret_cast<LPCWSTR>(wave.data()), nullptr,
                 SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}
