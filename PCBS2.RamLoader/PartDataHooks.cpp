#include <Windows.h>
#include "PartDataHooks.h"
#include "Hook.h"
#include "Il2Cpp.h"
#include "Il2CppLayout.h"
#include "Log.h"
#include "RamTypeRegistry.h"

namespace RamLoader
{
    namespace PartDataHooks
    {
        namespace
        {
            // int HTMLTableReader.GetEnumFromString(GetString errorStack, string[] names, string value)
            typedef int (*GetEnumFromStringFn)(void* errorStack, void* namesArray, void* value, void* method);
            // MemSpecificData PartDescCPU.GetMemSpecificData(RAMType type)
            // Returns a 48 byte struct, so the caller passes a hidden buffer in rcx.
            typedef void* (*GetMemSpecificDataFn)(void* returnBuffer, void* self, int type, void* method);

            GetEnumFromStringFn s_originalParse = nullptr;
            GetMemSpecificDataFn s_originalMemData = nullptr;

            int s_offSupportedRamTypes = -1;

            volatile LONG s_parseFaulted = 0;
            volatile LONG s_memFaulted = 0;

            int TryResolveCustom(void* namesArray, void* value)
            {
                __try
                {
                    if (!RamTypeRegistry::IsRamNamesArray(namesArray))
                        return -1;

                    return RamTypeRegistry::ResolveName(
                        Il2Cpp::StringChars(value),
                        Il2Cpp::StringLength(value));
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                    Hook::Fault(&s_parseFaulted, "HTMLTableReader.GetEnumFromString");
                    return -1;
                }
            }

            // Going first keeps the game's "Unknown type" error out of the log.
            int ParseDetour(void* errorStack, void* namesArray, void* value, void* method)
            {
                if (Hook::Active() && !s_parseFaulted && value)
                {
                    const int id = TryResolveCustom(namesArray, value);
                    if (id >= 0)
                        return id;
                }

                return s_originalParse(errorStack, namesArray, value, method);
            }

            // ImportProp hardcodes DDR4/DDR5, so any other type gives IndexOf -1 and throws.
            // Borrow the first supported type the loader does not handle itself.
            int SubstituteType(void* self)
            {
                __try
                {
                    unsigned char* base = reinterpret_cast<unsigned char*>(self);
                    void* array = *reinterpret_cast<void**>(base + s_offSupportedRamTypes);

                    const int count = array ? Il2CppLayout::ArrayLength(array) : 0;
                    const int* types = count > 0 ? Il2CppLayout::ArrayData<int>(array) : nullptr;

                    for (int i = 0; i < count; ++i)
                    {
                        if (!RamTypeRegistry::FindById(types[i]))
                            return types[i];
                    }

                    // A retro CPU may list only DDR3 and custom types.
                    return RamTypeRegistry::StockFallbackType();
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                    Hook::Fault(&s_memFaulted, "PartDescCPU.GetMemSpecificData");
                    return -1;
                }
            }

            // First int is m_defaultMemorySpeed, which caps the clock SetRAMClock picks.
            void RaiseDefaultSpeed(void* returnBuffer, const RamProfile* profile)
            {
                __try
                {
                    const int want = RamTypeRegistry::HighestStep(profile);
                    int* speed = reinterpret_cast<int*>(returnBuffer);

                    if (want > *speed)
                        *speed = want;
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                    Hook::Fault(&s_memFaulted, "PartDescCPU.GetMemSpecificData");
                }
            }

            void* MemDataDetour(void* returnBuffer, void* self, int type, void* method)
            {
                if (Hook::Active() && !s_memFaulted && self)
                {
                    const RamProfile* profile = RamTypeRegistry::FindById(type);
                    if (profile)
                    {
                        const int substitute = SubstituteType(self);
                        if (substitute >= 0)
                        {
                            void* result = s_originalMemData(returnBuffer, self, substitute, method);

                            if (returnBuffer)
                                RaiseDefaultSpeed(returnBuffer, profile);

                            return result;
                        }
                    }
                }

                return s_originalMemData(returnBuffer, self, type, method);
            }
        }

        bool Install()
        {
            if (!Hook::Attach(nullptr, "", "HTMLTableReader", "GetEnumFromString", 3,
                reinterpret_cast<void*>(&ParseDetour),
                reinterpret_cast<void**>(&s_originalParse)))
                return false;

            void* cpuClass = Il2Cpp::ResolveClass(nullptr, "", "PartDescCPU");
            s_offSupportedRamTypes = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(cpuClass, "m_supportedRamTypes"));

            if (s_offSupportedRamTypes < 0)
                Log::Write("[!] Field not found: PartDescCPU.m_supportedRamTypes; CPU memory data stays native");
            else if (!Hook::Attach(nullptr, "", "PartDescCPU", "GetMemSpecificData", 1,
                reinterpret_cast<void*>(&MemDataDetour),
                reinterpret_cast<void**>(&s_originalMemData)))
                Log::Write("[!] CPU memory data stays native for custom RAM types");

            return true;
        }
    }
}