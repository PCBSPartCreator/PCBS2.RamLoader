#pragma once
#include "Config.h"

namespace RamLoader
{
    // PartDescRAM offsets, resolved by name so a shifted layout cannot go unnoticed.
    // -1 means not found.
    struct RamFields
    {
        int ramType;
        int speedMhz;
        int voltage;
        int maxVoltage;
        int maxSpeed;
        int factoryTimings;

        // factoryTimings is left out, only Diagnostics reads it.
        bool Valid() const
        {
            return ramType >= 0 && speedMhz >= 0 && voltage >= 0
                && maxVoltage >= 0 && maxSpeed >= 0;
        }
    };

    namespace RamTypeRegistry
    {
        bool Initialize();

        // Only for a failed XPL_Initialize, with the detours switched off.
        void Release();

        const RamFields& Fields();

        int Count();
        const RamProfile* ProfileAt(int index);
        // id is the enum value; for native types that differs from profile->id.
        const RamProfile* FindById(int id);

        // A stock type with CPU memory data, -1 if the game has none.
        int StockFallbackType();

        // Detour-safe lookups: no allocation, no il2cpp metadata calls.
        void* GetUiName(int id);
        bool IsRamNamesArray(void* array);
        int ResolveName(const unsigned short* chars, int length);

        // Largest step not above target, -1 when none fits.
        int ClampToStep(const RamProfile* profile, int target);
        int HighestStep(const RamProfile* profile);
    }
}