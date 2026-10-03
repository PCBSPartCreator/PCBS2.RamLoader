#pragma once

namespace RamLoader
{
    namespace Hook
    {
        // Finds the PCBS2.XPL hook service, needed before the first Attach.
        bool Init();

        // Resolves by name and installs the detour, logging on the way.
        // imageName may be null, which means Assembly-CSharp.dll.
        bool Attach(const char* imageName, const char* namespaceName, const char* className,
            const char* methodName, int argCount, void* detour, void** original);

        // Same for a class resolved elsewhere, e.g. a nested compiler-generated one.
        // className is only used for the log.
        bool AttachToClass(void* klass, const char* className,
            const char* methodName, int argCount, void* detour, void** original);

        int AttachedCount();

        // One switch for all detours, they come and go together.
        void SetActive(bool active);
        bool Active();

        // For __except blocks: logs once and sets flag, the detour then only
        // forwards to the original for the rest of the session.
        void Fault(volatile long* flag, const char* where);
    }
}