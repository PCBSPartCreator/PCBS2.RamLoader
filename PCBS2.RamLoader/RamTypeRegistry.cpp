#include "RamTypeRegistry.h"
#include "Il2Cpp.h"
#include "Log.h"
#include "Util.h"

namespace RamLoader
{
    namespace RamTypeRegistry
    {
        namespace
        {
            struct Entry
            {
                const RamProfile* profile;
                int id;                 // enum value, the native one for extended types
                void* uiString;         // null for native types, the game names them
                unsigned int uiHandle;
            };

            Util::List<Entry> s_entries;

            RamFields s_fields = { -1, -1, -1, -1, -1, -1 };

            void* s_originalNames = nullptr;
            int s_originalLength = 0;
            void* s_originalProbe = nullptr;
            int s_stockFallback = -1;

            bool ResolveFields()
            {
                void* klass = Il2Cpp::ResolveClass(nullptr, "", "PartDescRAM");
                if (!klass)
                {
                    Log::Write("[-] Class not found: PartDescRAM");
                    return false;
                }

                s_fields.ramType = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(klass, "m_ramType"));
                s_fields.speedMhz = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(klass, "m_speedMhz"));
                s_fields.voltage = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(klass, "m_voltage"));
                s_fields.maxVoltage = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(klass, "m_maxVoltage"));
                s_fields.maxSpeed = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(klass, "m_maxSpeed"));
                s_fields.factoryTimings = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(klass, "m_factoryTimings"));

                if (!s_fields.Valid())
                {
                    Log::Write("[-] PartDescRAM fields incomplete");
                    return false;
                }

                Log::Debug(Util::Text("[*] PartDescRAM offsets: ramType=").Add(s_fields.ramType)
                    .Add(" speedMhz=").Add(s_fields.speedMhz)
                    .Add(" voltage=").Add(s_fields.voltage)
                    .Add(" maxVoltage=").Add(s_fields.maxVoltage)
                    .Add(" maxSpeed=").Add(s_fields.maxSpeed)
                    .Add(" factoryTimings=").Add(s_fields.factoryTimings).Str());

                return true;
            }

            bool ReadNativeNames()
            {
                void* klass = Il2Cpp::ResolveClass(nullptr, "", "RAMTypeExt");
                if (!klass)
                {
                    Log::Write("[-] Class not found: RAMTypeExt");
                    return false;
                }

                // s_names is built lazily, so force the static ctor first.
                Il2Cpp::EnsureClassInitialized(klass);

                void* field = Il2Cpp::ResolveField(klass, "s_names");
                if (!field)
                {
                    Log::Write("[-] Field not found: RAMTypeExt.s_names");
                    return false;
                }

                s_originalNames = Il2Cpp::GetStaticFieldObject(field);
                s_originalLength = Il2Cpp::ArrayLength(s_originalNames);
                s_originalProbe = (s_originalLength > 1) ? Il2Cpp::ArrayGetElement(s_originalNames, 1) : nullptr;

                if (s_originalLength <= 0)
                {
                    Log::Write("[-] RAMTypeExt.s_names is empty");
                    return false;
                }

                // Every raw array read in the detours relies on this layout.
                if (!Il2Cpp::ArrayLayoutMatches(s_originalNames))
                {
                    Log::Write("[-] IL2CPP array layout differs from the expected one");
                    return false;
                }

                if (Log::IsDebug())
                {
                    Util::Text line("[*] Native RAM types:");
                    char name[64];
                    for (int i = 0; i < s_originalLength; ++i)
                    {
                        Il2Cpp::StringToUtf8(Il2Cpp::ArrayGetElement(s_originalNames, i), name, sizeof(name));
                        line.Add(i == 0 ? " " : ", ").Add(i).Add("=").Add(name);
                    }
                    Log::Write(line.Str());
                }

                return true;
            }

            const Entry* FindEntry(int id)
            {
                for (int i = 0; i < s_entries.Count(); ++i)
                {
                    if (s_entries[i].id == id)
                        return &s_entries[i];
                }
                return nullptr;
            }

            // Enum value of a built-in type, -1 if the game has no type of that name.
            int NativeIndexOf(const char* name)
            {
                char native[64];
                for (int i = 0; i < s_originalLength; ++i)
                {
                    Il2Cpp::StringToUtf8(Il2Cpp::ArrayGetElement(s_originalNames, i), native, sizeof(native));
                    if (native[0] != '\0' && Util::EqualsNoCase(native, name))
                        return i;
                }
                return -1;
            }

            bool AddCustom(const RamProfile* profile, Entry& entry)
            {
                if (profile->id < s_originalLength)
                {
                    Log::Write(Util::Text("[!] ").Add(profile->name)
                        .Add(" skipped: Id collides with a native RAM type").Str());
                    return false;
                }

                // The parse detour runs before the game's own lookup, so a custom type
                // named like a native one would take over all stock parts of that type.
                if (NativeIndexOf(profile->name) >= 0)
                {
                    Log::Write(Util::Text("[!] ").Add(profile->name)
                        .Add(" skipped: name collides with a native RAM type").Str());
                    return false;
                }

                entry.id = profile->id;
                entry.uiString = Il2Cpp::NewString(profile->name);
                entry.uiHandle = Il2Cpp::RootObject(entry.uiString);

                if (!entry.uiString || entry.uiHandle == 0)
                {
                    Log::Write(Util::Text("[!] ").Add(profile->name)
                        .Add(" skipped: could not create or root the UI string").Str());
                    return false;
                }
                return true;
            }

            // Name and parsing stay with the game, only the enum value is needed.
            bool AddNative(const RamProfile* profile, Entry& entry)
            {
                entry.id = NativeIndexOf(profile->name);
                if (entry.id < 0)
                {
                    Log::Write(Util::Text("[!] ").Add(profile->name)
                        .Add(" skipped: the game has no native type of that name").Str());
                    return false;
                }
                return true;
            }
        }

        bool Initialize()
        {
            s_entries.Release();

            if (!ResolveFields() || !ReadNativeNames())
                return false;

            for (int i = 0; i < Config::RamTypeCount(); ++i)
            {
                const RamProfile* profile = Config::RamTypeAt(i);
                if (!profile)
                    continue;

                Entry entry = {};
                entry.profile = profile;

                if (!(profile->native ? AddNative(profile, entry) : AddCustom(profile, entry)))
                    continue;

                if (!s_entries.Add(entry))
                {
                    Log::Write("[-] Out of memory while registering RAM types");
                    break;
                }
            }

            if (s_entries.Count() == 0)
                return false;

            // Last resort for CPUs that list no stock type at all.
            s_stockFallback = NativeIndexOf("DDR4");

            Util::Text line("[+] RAM types registered: ");
            for (int i = 0; i < s_entries.Count(); ++i)
            {
                const Entry& entry = s_entries[i];
                line.Add(i == 0 ? "" : ", ").Add(entry.profile->name)
                    .Add(entry.profile->native ? " (native " : " (").Add(entry.id).Add(")");
            }
            Log::Write(line.Str());

            return true;
        }

        void Release()
        {
            for (int i = 0; i < s_entries.Count(); ++i)
                Il2Cpp::FreeHandle(s_entries[i].uiHandle);

            s_entries.Release();
        }

        const RamFields& Fields() { return s_fields; }

        int StockFallbackType() { return s_stockFallback; }

        int Count() { return s_entries.Count(); }

        const RamProfile* ProfileAt(int index)
        {
            if (index < 0 || index >= s_entries.Count())
                return nullptr;
            return s_entries[index].profile;
        }

        const RamProfile* FindById(int id)
        {
            const Entry* entry = FindEntry(id);
            return entry ? entry->profile : nullptr;
        }

        void* GetUiName(int id)
        {
            const Entry* entry = FindEntry(id);
            return entry ? entry->uiString : nullptr;
        }

        bool IsRamNamesArray(void* array)
        {
            if (!array || !s_originalNames)
                return false;

            if (array == s_originalNames)
                return true;

            // Fallback if the game swaps the array: same length, same literal in slot 1.
            return s_originalProbe
                && Il2Cpp::ArrayLength(array) == s_originalLength
                && Il2Cpp::ArrayGetElement(array, 1) == s_originalProbe;
        }

        int ResolveName(const unsigned short* chars, int length)
        {
            if (!chars || length <= 0 || s_entries.Count() == 0)
                return -1;

            int start = 0;
            int end = length;
            while (start < end && chars[start] <= 0x20)
                ++start;
            while (end > start && chars[end - 1] <= 0x20)
                --end;

            const int trimmed = end - start;
            if (trimmed <= 0)
                return -1;

            for (int i = 0; i < s_entries.Count(); ++i)
            {
                // Native names already parse through the game's own lookup.
                const RamProfile* profile = s_entries[i].profile;
                if (profile->native || profile->nameLength != trimmed)
                    continue;

                bool match = true;
                for (int c = 0; c < trimmed; ++c)
                {
                    const unsigned short wide = chars[start + c];
                    if (wide > 0x7F || Util::Lower(static_cast<char>(wide)) != Util::Lower(profile->name[c]))
                    {
                        match = false;
                        break;
                    }
                }

                if (match)
                    return s_entries[i].id;
            }

            return -1;
        }

        int HighestStep(const RamProfile* profile)
        {
            const int* steps = Config::StepsOf(profile);
            if (!steps)
                return 0;

            int best = steps[0];
            for (int i = 1; i < profile->stepCount; ++i)
            {
                if (steps[i] > best)
                    best = steps[i];
            }
            return best;
        }

        int ClampToStep(const RamProfile* profile, int target)
        {
            const int* steps = Config::StepsOf(profile);
            if (!steps)
                return target;

            int best = -1;
            for (int i = 0; i < profile->stepCount; ++i)
            {
                if (steps[i] <= target && steps[i] > best)
                    best = steps[i];
            }

            // -1 means nothing fits, so the caller leaves the value alone.
            return best;
        }
    }
}