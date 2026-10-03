#pragma once

namespace RamLoader
{
    const int kMaxNameLength = 47;

    // Pod so the detours can read it without touching the heap. Steps live in one
    // shared list, which keeps the profile trivially copyable.
    struct RamProfile
    {
        int id;                 // -1 for native types, the registry knows their value
        char name[kMaxNameLength + 1];
        int nameLength;
        float voltageStandard;
        float voltageMax;
        int stepOffset;
        int stepCount;
        bool native;            // built-in DDR3, extends the game's own enum value
    };

    namespace Config
    {
        // Also switches Log debug output, Debug= lives in [General].
        void Load();

        bool EnableRamLoader();
        bool RaiseVoltageLimit();

        int RamTypeCount();
        // Stable once Load returned, nothing grows after that.
        const RamProfile* RamTypeAt(int index);
        const int* StepsOf(const RamProfile* profile);
    }
}