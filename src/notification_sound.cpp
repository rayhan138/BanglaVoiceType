#include "notification_sound.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include <array>
#include <string>

namespace {
constexpr wchar_t SOUND_FILE[] = L"582601__nezuai__ui-sound-4.wav";

std::wstring GetSoundPath() {
    std::array<wchar_t, MAX_PATH> executablePath = {};
    const DWORD length = GetModuleFileNameW(nullptr, executablePath.data(),
                                             static_cast<DWORD>(executablePath.size()));
    if (length == 0 || length >= executablePath.size()) return {};

    std::wstring path(executablePath.data(), length);
    const size_t separator = path.find_last_of(L"\\/");
    if (separator == std::wstring::npos) return {};
    path.resize(separator + 1);
    path += L"sounds\\";
    path += SOUND_FILE;
    return path;
}
}

void NotificationSound::Play(int preset) {
    if (preset != UI_SOUND) preset = UI_SOUND;

    const std::wstring path = GetSoundPath();
    if (path.empty() || !PlaySoundW(path.c_str(), nullptr,
                                    SND_FILENAME | SND_ASYNC | SND_NODEFAULT)) {
        OutputDebugStringW(L"[Sound] Could not play the bundled UI sound.\n");
    }
}
