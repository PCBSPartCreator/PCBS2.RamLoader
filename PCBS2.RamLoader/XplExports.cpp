#include "xpl_api.h"
#include "BiosHooks.h"
#include "Config.h"
#include "Diagnostics.h"
#include "Hook.h"
#include "Il2Cpp.h"
#include "Log.h"
#include "PartDataHooks.h"
#include "Paths.h"
#include "RamTypeRegistry.h"
#include "RamWizzHook.h"
#include "TypeNameHooks.h"
#include "Util.h"
#include "version.h"

// No DllMain on purpose: the CRT supplies a default one, and all setup has to
// wait for XPL_Initialize anyway.

// RTTI is off and type_info::name() is never called, so the CRT's cleanup has
// nothing to free; its own version would pull in the C++ name undecorator.
extern "C" void __cdecl __std_type_info_destroy_list(void*) {}

namespace
{
    using namespace RamLoader;

    // Hooks created up to a false return are removed by XPL, then the DLL is unloaded.
    bool Abort(const char* message)
    {
        Log::Write(message);
        Hook::SetActive(false);
        RamTypeRegistry::Release();
        Log::Shutdown();
        return false;
    }

    // Optional features: a failure only costs that feature.
    void InstallFeatures()
    {
        if (!TypeNameHooks::Install())
            Log::Write("[!] Custom RAM types may show the raw id");

        if (!BiosHooks::Install())
            Log::Write("[!] BIOS keeps native behaviour for custom RAM types");

        if (!RamWizzHook::Install())
            Log::Write("[!] RamWizz will not offer custom frequencies");

        if (Log::IsDebug() && !Diagnostics::Install())
            Log::Write("[!] Diagnostics not available");
    }
}

XPL_EXPORT const char* XPL_GetName()
{
    return "PCBS2.RamLoader";
}

XPL_EXPORT const char* XPL_GetVersion()
{
    return RL_VERSION_STR;
}

// Main thread, IL2CPP ready, before PartsDatabase.Load. The game folder is not
// needed, everything is resolved from this DLL's own location.
XPL_EXPORT bool XPL_Initialize(const char*)
{
    // No folder means no log either, so XPL's own log has to tell.
    if (!Paths::Init())
        return false;

    Log::Init();
    Config::Load();

    if (Log::IsDebug())
    {
        char dir[1024];
        Paths::AddonDirUtf8(dir, sizeof(dir));
        Log::Write(Util::Text("[*] Addon folder: ").Add(dir).Str());
    }

    if (!Config::EnableRamLoader())
    {
        Log::Write("[*] Disabled in config (EnableRamLoader=false)");
        return true;
    }

    if (Config::RamTypeCount() == 0)
    {
        Log::Write("[!] No RAM types configured; nothing to do");
        return true;
    }

    if (!Il2Cpp::Init())
        return Abort("[-] IL2CPP API not available; addon disabled");

    if (!Hook::Init())
        return Abort("[-] PCBS2.XPL hook service not found; addon disabled");

    if (!RamTypeRegistry::Initialize())
        return Abort("[-] No RAM type could be registered; addon disabled");

    // Without the parse hook no custom part can be imported, the rest is pointless.
    if (!PartDataHooks::Install())
        return Abort("[-] Part import hook missing; addon disabled");

    InstallFeatures();

    Hook::SetActive(true);
    Log::Write(Util::Text("[+] Hooks attached: ").Add(Hook::AttachedCount()).Str());
    Log::Write("[+] Ready");
    return true;
}

// Unity is quitting and the DLL stays loaded, so hooks and handles stay as they are.
XPL_EXPORT void XPL_Shutdown()
{
    Hook::SetActive(false);
    Log::Write("[*] Shutting down");
    Log::Shutdown();
}