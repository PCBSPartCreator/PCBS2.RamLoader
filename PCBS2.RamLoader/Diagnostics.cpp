#include <Windows.h>
#include "Diagnostics.h"
#include "Hook.h"
#include "Il2Cpp.h"
#include "Il2CppLayout.h"
#include "Log.h"
#include "RamTypeRegistry.h"
#include "Util.h"

namespace RamLoader
{
    namespace Diagnostics
    {
        namespace
        {
            // PartDescRAM ComputerSave.GetBaseRAM()
            typedef void* (*GetBaseRamFn)(void* computerSave, void* method);

            GetBaseRamFn s_original = nullptr;

            struct RamInfo
            {
                int ramType;
                int speedMhz;
                float maxSpeed;
                float voltage;
                int timingCount;
                int timings[8];
            };

            // GetBaseRAM runs every frame in the BIOS, and the game hands out different
            // objects with the same values, so repeats are filtered by content.
            const int kMaxLines = 25;
            int s_lines = 0;

            enum LastReport { kNothing, kNull, kInfo };
            LastReport s_last = kNothing;
            RamInfo s_lastInfo = {};

            bool SameInfo(const RamInfo& a, const RamInfo& b)
            {
                if (a.ramType != b.ramType || a.speedMhz != b.speedMhz || a.maxSpeed != b.maxSpeed
                    || a.voltage != b.voltage || a.timingCount != b.timingCount)
                    return false;

                for (int i = 0; i < a.timingCount; ++i)
                {
                    if (a.timings[i] != b.timings[i])
                        return false;
                }
                return true;
            }

            // POD only: lives inside the seh frame.
            bool ReadRamInfo(void* desc, RamInfo* out)
            {
                __try
                {
                    const RamFields& f = RamTypeRegistry::Fields();
                    unsigned char* base = reinterpret_cast<unsigned char*>(desc);

                    out->ramType = *reinterpret_cast<int*>(base + f.ramType);
                    out->speedMhz = *reinterpret_cast<int*>(base + f.speedMhz);
                    out->maxSpeed = *reinterpret_cast<float*>(base + f.maxSpeed);
                    out->voltage = *reinterpret_cast<float*>(base + f.voltage);
                    out->timingCount = 0;

                    void* timings = f.factoryTimings >= 0
                        ? *reinterpret_cast<void**>(base + f.factoryTimings)
                        : nullptr;
                    if (timings)
                    {
                        int count = Il2CppLayout::ArrayLength(timings);
                        if (count > 8)
                            count = 8;

                        const int* values = Il2CppLayout::ArrayData<int>(timings);
                        for (int i = 0; i < count; ++i)
                            out->timings[i] = values[i];

                        out->timingCount = count;
                    }

                    return true;
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                    return false;
                }
            }

            void Report(void* result)
            {
                if (s_lines >= kMaxLines)
                    return;

                if (!result)
                {
                    if (s_last == kNull)
                        return;

                    s_last = kNull;
                    ++s_lines;
                    Log::Write("[*] Diag: GetBaseRAM returned null");
                    return;
                }

                RamInfo info;
                if (!ReadRamInfo(result, &info))
                {
                    s_last = kNothing;
                    ++s_lines;
                    Log::Write("[!] Diag: GetBaseRAM returned a part, reading its fields faulted");
                    return;
                }

                if (s_last == kInfo && SameInfo(info, s_lastInfo))
                    return;

                s_last = kInfo;
                s_lastInfo = info;
                ++s_lines;

                Util::Text line("[*] Diag: GetBaseRAM -> ramType=");
                line.Add(info.ramType)
                    .Add(" speedMhz=").Add(info.speedMhz)
                    .Add(" maxSpeed=").Add(info.maxSpeed, 0)
                    .Add(" voltage=").Add(info.voltage, 2)
                    .Add(" factoryTimings=");

                if (info.timingCount == 0)
                {
                    line.Add("none");
                }
                else
                {
                    for (int i = 0; i < info.timingCount; ++i)
                    {
                        if (i > 0)
                            line.Add("-");
                        line.Add(info.timings[i]);
                    }
                }

                Log::Write(line.Str());
            }

            void* Detour(void* computerSave, void* method)
            {
                void* result = s_original(computerSave, method);

                if (Hook::Active())
                    Report(result);

                return result;
            }
        }

        bool Install()
        {
            return Hook::Attach(nullptr, "", "ComputerSave", "GetBaseRAM", 0,
                reinterpret_cast<void*>(&Detour),
                reinterpret_cast<void**>(&s_original));
        }
    }
}