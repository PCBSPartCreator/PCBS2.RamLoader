#include <Windows.h>
#include "BiosHooks.h"
#include "Config.h"
#include "Hook.h"
#include "Il2Cpp.h"
#include "Il2CppLayout.h"
#include "Log.h"
#include "RamTypeRegistry.h"
#include "Util.h"

namespace RamLoader
{
    namespace BiosHooks
    {
        namespace
        {
            // void BiosConfig.SetRAMClock()
            typedef void (*SetRamClockFn)(void* self, void* method);
            // PartDescRAM ComputerSave.GetBaseRAM()
            typedef void* (*GetBaseRamFn)(void* computerSave, void* method);
            // static float ComputerSave.GetRAMVoltageRequirement(PartDescRAM ramDesc,
            //     int ramSpeed, int casLatency, float siliconLottery)
            typedef float (*GetRamVoltageFn)(void* ramDesc, int ramSpeed, int casLatency,
                float siliconLottery, void* method);

            SetRamClockFn s_originalClock = nullptr;
            GetRamVoltageFn s_originalVoltage = nullptr;

            GetBaseRamFn s_getBaseRam = nullptr;
            void* s_getBaseRamMethod = nullptr;

            volatile LONG s_setupDone = 0;
            volatile LONG s_clockFaulted = 0;
            volatile LONG s_voltageFaulted = 0;

            int s_offComputer = -1;
            int s_offXmp = -1;
            int s_offClock = -1;
            int s_offBaseClock = -1;
            int s_offTimings = -1;

            void* s_defaultBaseClockField = nullptr;

            void* s_memoryVmaxField = nullptr;
            float s_neededVoltage = 0.0f;
            bool s_voltageRaised = false;

            const float kNotHandled = -1.0f;

            float RoundHalfUp(float value)
            {
                return static_cast<float>(static_cast<int>(value + 0.5f));
            }

            // Same maths as SetRAMClock. False leaves the timings untouched, and the
            // caller then keeps the clock as well, so both always match.
            bool RecomputeTimings(void* bios, int clock, int defaultBaseClock)
            {
                unsigned char* self = reinterpret_cast<unsigned char*>(bios);

                void* array = *reinterpret_cast<void**>(self + s_offTimings);
                if (!array || Il2Cpp::ArrayLength(array) < 4)
                    return false;

                const int baseClock = *reinterpret_cast<int*>(self + s_offBaseClock);
                if (baseClock <= 0 || defaultBaseClock <= 0)
                    return false;

                const int scaled = static_cast<int>(
                    (static_cast<long long>(clock) * baseClock) / defaultBaseClock);

                const float cl = RoundHalfUp(static_cast<float>(scaled) * 0.003239f + 5.038f);
                const float sub = RoundHalfUp(cl * 1.024f + 1.344f);

                int* values = Il2CppLayout::ArrayData<int>(array);

                values[0] = static_cast<int>(cl);
                values[1] = static_cast<int>(sub);
                values[2] = static_cast<int>(sub);
                values[3] = values[2] * 2;
                return true;
            }

            // Null without xmp, the original already uses the rated speed then.
            void* ReadXmpComputer(void* self)
            {
                __try
                {
                    unsigned char* bios = reinterpret_cast<unsigned char*>(self);

                    if (!*reinterpret_cast<bool*>(bios + s_offXmp))
                        return nullptr;

                    return *reinterpret_cast<void**>(bios + s_offComputer);
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                    Hook::Fault(&s_clockFaulted, "BiosConfig.SetRAMClock");
                    return nullptr;
                }
            }

            void ApplyClock(void* self, void* ram, int defaultBaseClock)
            {
                __try
                {
                    unsigned char* bios = reinterpret_cast<unsigned char*>(self);
                    const RamFields& f = RamTypeRegistry::Fields();
                    unsigned char* desc = reinterpret_cast<unsigned char*>(ram);

                    const RamProfile* profile =
                        RamTypeRegistry::FindById(*reinterpret_cast<int*>(desc + f.ramType));
                    if (!profile)
                        return;

                    const int ceiling = static_cast<int>(*reinterpret_cast<float*>(desc + f.maxSpeed));
                    if (ceiling <= 0)
                        return;

                    const int target = RamTypeRegistry::ClampToStep(profile, ceiling);
                    if (target <= 0)
                        return;

                    int* clock = reinterpret_cast<int*>(bios + s_offClock);
                    if (*clock == target)
                        return;

                    if (RecomputeTimings(self, target, defaultBaseClock))
                        *clock = target;
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                    Hook::Fault(&s_clockFaulted, "BiosConfig.SetRAMClock");
                }
            }

            // GetBaseRAM is managed code and stays outside the seh frames.
            void CorrectClock(void* self, int defaultBaseClock)
            {
                void* computer = ReadXmpComputer(self);
                if (!computer)
                    return;

                void* ram = s_getBaseRam(computer, s_getBaseRamMethod);
                if (ram)
                    ApplyClock(self, ram, defaultBaseClock);
            }

            // s_memoryvmax caps the bios voltage row. It is filled during part loading,
            // so a later reload can lower it again; one static read per call covers that.
            void EnsureVoltageHeadroom()
            {
                if (!s_memoryVmaxField || s_neededVoltage <= 0.0f)
                    return;

                const float current = Il2Cpp::GetStaticFieldFloat(s_memoryVmaxField);
                if (current >= s_neededVoltage)
                    return;

                if (!Il2Cpp::SetStaticFieldFloat(s_memoryVmaxField, s_neededVoltage))
                {
                    Log::Write("[!] RAM voltage limit cannot be raised; BIOS keeps the native limit");
                    s_memoryVmaxField = nullptr;
                    return;
                }

                if (s_voltageRaised)
                {
                    Log::Debug(Util::Text("[*] RAM voltage limit was reset, raised again from ")
                        .Add(current, 3).Add(" to ").Add(s_neededVoltage, 3).Str());
                    return;
                }

                s_voltageRaised = true;
                Log::Write(Util::Text("[+] RAM voltage limit raised from ")
                    .Add(current, 3).Add(" to ").Add(s_neededVoltage, 3).Str());
            }

            void FirstCallSetup()
            {
                void* klass = Il2Cpp::ResolveClass(nullptr, "", "OverclockConstants");
                if (!klass)
                {
                    Log::Write("[-] Class not found: OverclockConstants");
                    return;
                }

                if (Config::RaiseVoltageLimit())
                {
                    for (int i = 0; i < RamTypeRegistry::Count(); ++i)
                    {
                        const RamProfile* profile = RamTypeRegistry::ProfileAt(i);
                        if (profile && profile->voltageMax > s_neededVoltage)
                            s_neededVoltage = profile->voltageMax;
                    }

                    s_memoryVmaxField = Il2Cpp::ResolveField(klass, "s_memoryvmax");
                    if (!s_memoryVmaxField)
                        Log::Write("[-] Field not found: OverclockConstants.s_memoryvmax");
                }

                s_defaultBaseClockField = Il2Cpp::ResolveField(klass, "s_defaultBaseClock");
                if (!s_defaultBaseClockField)
                    Log::Write("[!] Field not found: OverclockConstants.s_defaultBaseClock; XMP clock stays native for custom RAM types");
            }

            void ClockDetour(void* self, void* method)
            {
                s_originalClock(self, method);

                if (!Hook::Active() || !self)
                    return;

                if (InterlockedCompareExchange(&s_setupDone, 1, 0) == 0)
                    FirstCallSetup();

                EnsureVoltageHeadroom();

                if (s_clockFaulted || !s_defaultBaseClockField)
                    return;

                // Without it the timings could not follow, so the clock stays as the game set it.
                const int defaultBaseClock = Il2Cpp::GetStaticFieldInt(s_defaultBaseClockField);
                if (defaultBaseClock > 0)
                    CorrectClock(self, defaultBaseClock);
            }

            // The original curve is calibrated for ddr4 and ddr5, so use the ini range.
            float ComputeVoltage(void* ramDesc, int ramSpeed)
            {
                __try
                {
                    const RamFields& f = RamTypeRegistry::Fields();
                    unsigned char* desc = reinterpret_cast<unsigned char*>(ramDesc);

                    const RamProfile* profile =
                        RamTypeRegistry::FindById(*reinterpret_cast<int*>(desc + f.ramType));
                    if (!profile)
                        return kNotHandled;

                    float base = *reinterpret_cast<float*>(desc + f.voltage);
                    if (base <= 0.0f)
                        base = profile->voltageStandard;

                    float top = *reinterpret_cast<float*>(desc + f.maxVoltage);
                    if (top <= base)
                        top = profile->voltageMax;
                    if (top <= base)
                        return base;

                    const int rated = *reinterpret_cast<int*>(desc + f.speedMhz);
                    if (ramSpeed <= rated)
                        return base;

                    int ceiling = RamTypeRegistry::HighestStep(profile);
                    if (ceiling <= rated)
                        ceiling = static_cast<int>(*reinterpret_cast<float*>(desc + f.maxSpeed));
                    if (ceiling <= rated)
                        return base;

                    float t = static_cast<float>(ramSpeed - rated) / static_cast<float>(ceiling - rated);
                    if (t < 0.0f)
                        t = 0.0f;
                    if (t > 1.0f)
                        t = 1.0f;

                    return base + (top - base) * t;
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                    Hook::Fault(&s_voltageFaulted, "ComputerSave.GetRAMVoltageRequirement");
                    return kNotHandled;
                }
            }

            float VoltageDetour(void* ramDesc, int ramSpeed, int casLatency,
                float siliconLottery, void* method)
            {
                if (Hook::Active() && !s_voltageFaulted && ramDesc)
                {
                    const float custom = ComputeVoltage(ramDesc, ramSpeed);
                    if (custom != kNotHandled)
                        return custom;
                }

                return s_originalVoltage(ramDesc, ramSpeed, casLatency, siliconLottery, method);
            }
        }

        bool Install()
        {
            void* computerClass = Il2Cpp::ResolveClass(nullptr, "", "ComputerSave");
            s_getBaseRamMethod = Il2Cpp::ResolveMethod(computerClass, "GetBaseRAM", 0);
            s_getBaseRam = reinterpret_cast<GetBaseRamFn>(Il2Cpp::GetMethodPointer(s_getBaseRamMethod));

            if (!s_getBaseRam)
            {
                Log::Write("[-] Method not found: ComputerSave.GetBaseRAM");
                return false;
            }

            void* biosClass = Il2Cpp::ResolveClass(nullptr, "", "BiosConfig");
            s_offComputer = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(biosClass, "m_computer"));
            s_offXmp = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(biosClass, "m_xmp"));
            s_offClock = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(biosClass, "m_RAMClock"));
            s_offBaseClock = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(biosClass, "m_baseClock"));
            s_offTimings = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(biosClass, "m_RAMTimings"));

            if (s_offComputer < 0 || s_offXmp < 0 || s_offClock < 0 ||
                s_offBaseClock < 0 || s_offTimings < 0)
            {
                Log::Write("[-] BiosConfig fields incomplete");
                return false;
            }

            bool ok = Hook::Attach(nullptr, "", "BiosConfig", "SetRAMClock", 0,
                reinterpret_cast<void*>(&ClockDetour),
                reinterpret_cast<void**>(&s_originalClock));

            ok &= Hook::Attach(nullptr, "", "ComputerSave", "GetRAMVoltageRequirement", 4,
                reinterpret_cast<void*>(&VoltageDetour),
                reinterpret_cast<void**>(&s_originalVoltage));

            return ok;
        }
    }
}