#include <Windows.h>
#include "xpl_api.h"
#include "Hook.h"
#include "Il2Cpp.h"
#include "Log.h"
#include "Util.h"

namespace RamLoader
{
    namespace Hook
    {
        namespace
        {
            XplApi s_xpl = {};
            int s_attached = 0;
            volatile LONG s_active = 0;

            void Fail(const char* className, const char* methodName, const char* reason)
            {
                Log::Write(Util::Text("[-] Hook ").Add(className).Add(".").Add(methodName)
                    .Add(": ").Add(reason).Str());
            }
        }

        bool Init()
        {
            // Found by its exports; the game also loads the system version.dll.
            if (!XPL_ResolveApi(&s_xpl))
                return false;

            Log::Debug("[+] Using PCBS2.XPL hook service");
            return true;
        }

        bool Attach(const char* imageName, const char* namespaceName, const char* className,
            const char* methodName, int argCount, void* detour, void** original)
        {
            void* klass = Il2Cpp::ResolveClass(imageName, namespaceName, className);
            return AttachToClass(klass, className, methodName, argCount, detour, original);
        }

        bool AttachToClass(void* klass, const char* className,
            const char* methodName, int argCount, void* detour, void** original)
        {
            if (!s_xpl.CreateHook)
            {
                Fail(className, methodName, "hook service not initialised");
                return false;
            }

            if (!klass)
            {
                Fail(className, methodName, "class not found");
                return false;
            }

            void* method = Il2Cpp::ResolveMethod(klass, methodName, argCount);
            if (!method)
            {
                Fail(className, methodName, "method not found");
                return false;
            }

            void* target = Il2Cpp::GetMethodPointer(method);
            if (!target)
            {
                Fail(className, methodName, "no native pointer");
                return false;
            }

            if (!Il2Cpp::IsGameCode(target))
            {
                Fail(className, methodName, "native pointer outside GameAssembly.dll");
                return false;
            }

            if (!s_xpl.CreateHook(target, detour, original))
            {
                Fail(className, methodName, "XPL_CreateHook failed");
                return false;
            }

            ++s_attached;
            Log::Debug(Util::Text("[+] Hooked ").Add(className).Add(".").Add(methodName).Str());
            return true;
        }

        int AttachedCount()
        {
            return s_attached;
        }

        void SetActive(bool active)
        {
            InterlockedExchange(&s_active, active ? 1 : 0);
        }

        // Hot path: an aligned LONG read is atomic on x64, no locked instruction needed.
        bool Active()
        {
            return s_active != 0;
        }

        void Fault(volatile long* flag, const char* where)
        {
            if (InterlockedExchange(flag, 1) == 0)
                Log::Write(Util::Text("[-] Fault in ").Add(where)
                    .Add("; feature disabled for this session").Str());
        }
    }
}