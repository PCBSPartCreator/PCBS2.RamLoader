#include <Windows.h>
#include "TypeNameHooks.h"
#include "Hook.h"
#include "Il2Cpp.h"
#include "Il2CppLayout.h"
#include "Log.h"
#include "RamTypeRegistry.h"

namespace RamLoader
{
    namespace TypeNameHooks
    {
        namespace
        {
            // string RAMTypeExt.GetUIName(this RAMType type)
            typedef void* (*GetUiNameFn)(int type, void* method);
            // string System.Enum.ToString()
            typedef void* (*EnumToStringFn)(void* self, void* method);

            GetUiNameFn s_originalUiName = nullptr;
            EnumToStringFn s_originalEnumToString = nullptr;

            void* s_ramTypeClass = nullptr;

            volatile LONG s_faulted = 0;

            void* TryGetName(int type)
            {
                __try
                {
                    return RamTypeRegistry::GetUiName(type);
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                    Hook::Fault(&s_faulted, "RAMTypeExt.GetUIName");
                    return nullptr;
                }
            }

            // The original indexes s_names and throws past the native types.
            void* UiNameDetour(int type, void* method)
            {
                if (Hook::Active() && !s_faulted)
                {
                    void* custom = TryGetName(type);
                    if (custom)
                        return custom;
                }

                return s_originalUiName(type, method);
            }

            int ReadBoxedValue(void* boxed)
            {
                __try
                {
                    return Il2CppLayout::BoxedInt(boxed);
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                    Hook::Fault(&s_faulted, "Enum.ToString");
                    return -1;
                }
            }

            // Shop and inventory filters label their entries with ToString(), which
            // renders a value without a metadata name as its number.
            void* EnumToStringDetour(void* self, void* method)
            {
                // Runs for every enum in the game, so only a raw klass compare up front.
                if (Hook::Active() && !s_faulted && self && Il2CppLayout::ObjectClass(self) == s_ramTypeClass)
                {
                    void* name = TryGetName(ReadBoxedValue(self));
                    if (name)
                        return name;
                }

                return s_originalEnumToString(self, method);
            }
        }

        bool Install()
        {
            bool ok = Hook::Attach(nullptr, "", "RAMTypeExt", "GetUIName", 1,
                reinterpret_cast<void*>(&UiNameDetour),
                reinterpret_cast<void**>(&s_originalUiName));

            s_ramTypeClass = Il2Cpp::ResolveClass(nullptr, "", "RAMType");
            if (!s_ramTypeClass)
            {
                Log::Write("[!] Class not found: RAMType; filters keep the raw id");
                return ok;
            }

            ok &= Hook::Attach("mscorlib.dll", "System", "Enum", "ToString", 0,
                reinterpret_cast<void*>(&EnumToStringDetour),
                reinterpret_cast<void**>(&s_originalEnumToString));

            return ok;
        }
    }
}