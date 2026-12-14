#pragma once

class NotificationSound {
public:
    static constexpr int SOFT_CHIME = 0;
    static constexpr int WARM_DOUBLE = 1;
    static constexpr int GENTLE_SLIDE = 2;
    static constexpr int PRESET_COUNT = 3;

    static void Play(int preset);
};
