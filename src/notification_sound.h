#pragma once

class NotificationSound {
public:
    static constexpr int UI_SOUND = 0;
    static constexpr int PRESET_COUNT = 1;

    static constexpr int SOFT_CHIME = UI_SOUND;

    static void Play(int preset);
};
