#include <Windows.h>
#include "RamWizzHook.h"
#include "Hook.h"
#include "Il2Cpp.h"
#include "Il2CppLayout.h"
#include "Log.h"
#include "Config.h"
#include "RamTypeRegistry.h"
#include "Util.h"

namespace RamLoader
{
    namespace RamWizzHook
    {
        namespace
        {
            // Dictionary<int, string> CareerStatus.GetAllRAMFrequencies()
            typedef void* (*GetAllRamFrequenciesFn)(void* self, void* method);
            // void Dictionary<int, string>.set_Item(int key, string value)
            typedef void (*SetItemFn)(void* dictionary, int key, void* value, void* method);
            // bool Dictionary<int, string>.ContainsKey(int key)
            typedef bool (*ContainsKeyFn)(void* dictionary, int key, void* method);
            // void RamWizz.<GetRamInfo>b__26_2(PartDescRAM x), one call per RAM part
            typedef void (*AddRamInfoFn)(void* self, void* ramDesc, void* method);
            // bool RamWizz.<>c__DisplayClass23_0.<OnRamModuleChange>b__0(int frequency)
            typedef bool (*FrequencyFilterFn)(void* closure, int frequency, void* method);

            GetAllRamFrequenciesFn s_original = nullptr;
            volatile LONG s_logged = 0;

            SetItemFn s_setItem = nullptr;
            void* s_setItemMethod = nullptr;
            ContainsKeyFn s_containsKey = nullptr;
            void* s_containsKeyMethod = nullptr;

            // Dictionary<int, string> internals, only needed for the sort. No managed call
            // is involved: Clear has no AOT code for this instantiation and crashes.
            int s_offBuckets = -1;
            int s_offEntries = -1;
            int s_offCount = -1;
            int s_offFreeCount = -1;
            int s_offVersion = -1;
            bool s_sortReady = false;
            volatile LONG s_sortFaulted = 0;

            struct Slot
            {
                int hash;
                int key;
                void* value;
            };

            const int kMaxSlots = 128;
            const int kMaxBuckets = 1024;
            const int kEntrySize = 24;      // hashCode, next, int key, padding, string value

            struct Frequency
            {
                int step;
                void* text;
                bool ours;      // inserted by us, not part of the game's own list
            };

            // RamWizz only knows (Base, Max) of the selected module, so the RAM type
            // is matched against what GetRamInfo handed out per part.
            struct Module
            {
                int base;
                float maxSpeed;
                int ramType;
            };

            AddRamInfoFn s_originalAddRamInfo = nullptr;
            FrequencyFilterFn s_originalFilter = nullptr;
            Util::List<Module> s_modules;
            int s_offRamInfo = -1;
            volatile LONG s_filterFaulted = 0;
            volatile LONG s_missLogged = 0;

            // Built once at install, the strings stay rooted for the whole session.
            Util::List<Frequency> s_frequencies;

            bool Known(int step)
            {
                for (int i = 0; i < s_frequencies.Count(); ++i)
                {
                    if (s_frequencies[i].step == step)
                        return true;
                }
                return false;
            }

            void PrepareFrequencies()
            {
                for (int i = 0; i < RamTypeRegistry::Count(); ++i)
                {
                    const RamProfile* profile = RamTypeRegistry::ProfileAt(i);
                    const int* steps = Config::StepsOf(profile);
                    if (!steps)
                        continue;

                    for (int s = 0; s < profile->stepCount; ++s)
                    {
                        // Types may share steps, one entry per frequency is enough.
                        if (Known(steps[s]))
                            continue;

                        Frequency entry;
                        entry.step = steps[s];
                        entry.ours = false;
                        entry.text = Il2Cpp::NewString(Util::Text().Add(entry.step).Str());

                        if (!entry.text || Il2Cpp::RootObject(entry.text) == 0)
                            continue;

                        s_frequencies.Add(entry);
                    }
                }
            }

            // Generic instantiation, so take the class off the live object.
            bool ResolveSetItem(void* dictionary)
            {
                if (s_setItem)
                    return true;

                void* klass = Il2Cpp::GetObjectClass(dictionary);
                if (!klass)
                    return false;

                s_setItemMethod = Il2Cpp::ResolveMethod(klass, "set_Item", 2);
                s_setItem = reinterpret_cast<SetItemFn>(Il2Cpp::GetMethodPointer(s_setItemMethod));

                if (!s_setItem)
                {
                    Log::Write("[-] RamWizz: Dictionary.set_Item not found; frequencies stay untouched");
                    return false;
                }

                // Optional: without it existing entries are overwritten with the same number.
                s_containsKeyMethod = Il2Cpp::ResolveMethod(klass, "ContainsKey", 1);
                s_containsKey = reinterpret_cast<ContainsKeyFn>(Il2Cpp::GetMethodPointer(s_containsKeyMethod));

                // Optional as well: without it the lists keep the insertion order.
                s_offBuckets = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(klass, "_buckets"));
                s_offEntries = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(klass, "_entries"));
                s_offCount = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(klass, "_count"));
                s_offFreeCount = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(klass, "_freeCount"));
                s_offVersion = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(klass, "_version"));

                s_sortReady = Il2Cpp::CanWriteReferences() && s_offBuckets >= 0 && s_offEntries >= 0
                    && s_offCount >= 0 && s_offFreeCount >= 0 && s_offVersion >= 0;
                if (!s_sortReady)
                    Log::Debug("[!] RamWizz: frequency sort not available");
                return true;
            }

            // What the sort works on: the slots in enumeration order plus the current chains.
            struct Snapshot
            {
                int count;
                int bucketCount;
                void* entries;
                int* buckets;
                Slot slots[kMaxSlots];
                int next[kMaxSlots];
                int bucketValues[kMaxBuckets];
            };

            // False when the dictionary is not in the expected shape. Every key must be a
            // frequency and every value a string, which also catches a different layout.
            bool ReadSnapshot(void* dictionary, void* stringClass, Snapshot* snap)
            {
                __try
                {
                    unsigned char* dict = static_cast<unsigned char*>(dictionary);
                    snap->count = *reinterpret_cast<int*>(dict + s_offCount);
                    snap->entries = *reinterpret_cast<void**>(dict + s_offEntries);
                    void* buckets = *reinterpret_cast<void**>(dict + s_offBuckets);
                    const int freeCount = *reinterpret_cast<int*>(dict + s_offFreeCount);

                    // Removals leave holes in _entries. The game never removes, so skip then.
                    if (!snap->entries || !buckets || freeCount != 0 || snap->count < 0
                        || snap->count > kMaxSlots || snap->count > Il2CppLayout::ArrayLength(snap->entries))
                        return false;

                    snap->bucketCount = Il2CppLayout::ArrayLength(buckets);
                    if (snap->bucketCount <= 0 || snap->bucketCount > kMaxBuckets)
                        return false;

                    snap->buckets = Il2CppLayout::ArrayData<int>(buckets);
                    for (int b = 0; b < snap->bucketCount; ++b)
                        snap->bucketValues[b] = snap->buckets[b];

                    const unsigned char* data = Il2CppLayout::ArrayData<unsigned char>(snap->entries);
                    for (int i = 0; i < snap->count; ++i)
                    {
                        const unsigned char* entry = data + i * kEntrySize;
                        Slot& slot = snap->slots[i];
                        slot.hash = *reinterpret_cast<const int*>(entry);
                        snap->next[i] = *reinterpret_cast<const int*>(entry + 4);
                        slot.key = *reinterpret_cast<const int*>(entry + 8);
                        slot.value = *reinterpret_cast<void* const*>(entry + 16);

                        if (slot.key <= 0 || !slot.value || Il2CppLayout::ObjectClass(slot.value) != stringClass)
                            return false;
                    }
                    return true;
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                    Hook::Fault(&s_sortFaulted, "Dictionary sort for RamWizz");
                    return false;
                }
            }

            // Same as Dictionary's own resize: walk the entries in index order and push each
            // onto its bucket. Newer runtimes store index + 1 with 0 as empty, older ones the
            // index with -1 as empty.
            void BuildChains(const Slot* slots, int count, int bucketCount, bool oneBased, int* buckets, int* next)
            {
                for (int b = 0; b < bucketCount; ++b)
                    buckets[b] = oneBased ? 0 : -1;

                for (int i = 0; i < count; ++i)
                {
                    const unsigned b = static_cast<unsigned>(slots[i].hash) % static_cast<unsigned>(bucketCount);
                    next[i] = oneBased ? buckets[b] - 1 : buckets[b];
                    buckets[b] = oneBased ? i + 1 : i;
                }
            }

            bool SameChains(const Snapshot& snap, const int* buckets, const int* next)
            {
                for (int b = 0; b < snap.bucketCount; ++b)
                {
                    if (buckets[b] != snap.bucketValues[b])
                        return false;
                }
                for (int i = 0; i < snap.count; ++i)
                {
                    if (next[i] != snap.next[i])
                        return false;
                }
                return true;
            }

            bool WriteSorted(void* dictionary, const Snapshot& snap, const int* buckets, const int* next)
            {
                __try
                {
                    unsigned char* data = Il2CppLayout::ArrayData<unsigned char>(snap.entries);
                    for (int i = 0; i < snap.count; ++i)
                    {
                        unsigned char* entry = data + i * kEntrySize;
                        *reinterpret_cast<int*>(entry) = snap.slots[i].hash;
                        *reinterpret_cast<int*>(entry + 4) = next[i];
                        *reinterpret_cast<int*>(entry + 8) = snap.slots[i].key;
                        Il2Cpp::WriteReference(snap.entries, reinterpret_cast<void**>(entry + 16), snap.slots[i].value);
                    }

                    for (int b = 0; b < snap.bucketCount; ++b)
                        snap.buckets[b] = buckets[b];

                    // Any enumerator still around has to notice the change.
                    ++*reinterpret_cast<int*>(static_cast<unsigned char*>(dictionary) + s_offVersion);
                    return true;
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                    Hook::Fault(&s_sortFaulted, "Dictionary sort for RamWizz");
                    return false;
                }
            }

            // RamWizz lists the keys in enumeration order, which puts ours behind the game's.
            // Reordering the entries sorts the list of every module at once.
            void SortDictionary(void* dictionary)
            {
                if (!s_sortReady || s_sortFaulted)
                    return;

                // Our own frequency strings tell which class a value has to be.
                void* stringClass = Il2Cpp::GetObjectClass(s_frequencies[0].text);

                static Snapshot snap;
                static int buckets[kMaxBuckets];
                static int next[kMaxSlots];

                if (!ReadSnapshot(dictionary, stringClass, &snap))
                {
                    s_sortReady = false;
                    Log::Debug("[!] RamWizz: dictionary layout not as expected; frequency sort disabled");
                    return;
                }

                bool sorted = true;
                for (int i = 1; i < snap.count && sorted; ++i)
                    sorted = snap.slots[i - 1].key < snap.slots[i].key;
                if (sorted)
                    return;

                // Only touch the dictionary if rebuilding its current order reproduces the
                // chains exactly, which proves the bucket scheme is understood.
                bool oneBased = true;
                BuildChains(snap.slots, snap.count, snap.bucketCount, oneBased, buckets, next);
                if (!SameChains(snap, buckets, next))
                {
                    oneBased = false;
                    BuildChains(snap.slots, snap.count, snap.bucketCount, oneBased, buckets, next);
                    if (!SameChains(snap, buckets, next))
                    {
                        s_sortReady = false;
                        Log::Debug("[!] RamWizz: unknown dictionary bucket scheme; frequency sort disabled");
                        return;
                    }
                }

                for (int i = 1; i < snap.count; ++i)
                {
                    const Slot current = snap.slots[i];
                    int j = i - 1;
                    while (j >= 0 && snap.slots[j].key > current.key)
                    {
                        snap.slots[j + 1] = snap.slots[j];
                        --j;
                    }
                    snap.slots[j + 1] = current;
                }

                BuildChains(snap.slots, snap.count, snap.bucketCount, oneBased, buckets, next);
                WriteSorted(dictionary, snap, buckets, next);
            }

            void AddCustomFrequencies(void* dictionary)
            {
                if (!ResolveSetItem(dictionary))
                    return;

                // DDR3 shares clocks with DDR4, whose entries keep the game's own text.
                int added = 0;
                for (int i = 0; i < s_frequencies.Count(); ++i)
                {
                    const int step = s_frequencies[i].step;
                    if (s_containsKey && s_containsKey(dictionary, step, s_containsKeyMethod))
                        continue;

                    // set_Item rather than Add, which throws on duplicate keys.
                    s_setItem(dictionary, step, s_frequencies[i].text, s_setItemMethod);
                    ++added;

                    // Without ContainsKey the game's own keys can't be told apart.
                    if (s_containsKey)
                        s_frequencies[i].ours = true;
                }

                if (InterlockedCompareExchange(&s_logged, 1, 0) == 0)
                    Log::Write(Util::Text("[+] RamWizz: added ").Add(added)
                        .Add(" frequency entries").Str());

                SortDictionary(dictionary);
            }

            bool AddedByLoader(int frequency)
            {
                for (int i = 0; i < s_frequencies.Count(); ++i)
                {
                    if (s_frequencies[i].step == frequency)
                        return s_frequencies[i].ours;
                }
                return false;
            }

            bool HasStep(const RamProfile* profile, int frequency)
            {
                const int* steps = Config::StepsOf(profile);
                for (int i = 0; steps && i < profile->stepCount; ++i)
                {
                    if (steps[i] == frequency)
                        return true;
                }
                return false;
            }

            bool ReadModule(void* ramDesc, Module* out)
            {
                __try
                {
                    const RamFields& f = RamTypeRegistry::Fields();
                    const unsigned char* desc = static_cast<const unsigned char*>(ramDesc);
                    out->base = *reinterpret_cast<const int*>(desc + f.speedMhz);
                    out->maxSpeed = *reinterpret_cast<const float*>(desc + f.maxSpeed);
                    out->ramType = *reinterpret_cast<const int*>(desc + f.ramType);
                    return true;
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                    Hook::Fault(&s_filterFaulted, "RamWizz.<GetRamInfo>b__26_2");
                    return false;
                }
            }

            void AddRamInfoDetour(void* self, void* ramDesc, void* method)
            {
                s_originalAddRamInfo(self, ramDesc, method);

                Module module;
                if (!Hook::Active() || s_filterFaulted || !ramDesc || !ReadModule(ramDesc, &module))
                    return;

                for (int i = 0; i < s_modules.Count(); ++i)
                {
                    if (s_modules[i].base == module.base && s_modules[i].maxSpeed == module.maxSpeed)
                    {
                        s_modules[i].ramType = module.ramType;
                        return;
                    }
                }
                s_modules.Add(module);
            }

            // Max is an int in the tuple and a float on the part, so allow the rounding.
            int FindModuleType(int base, int max)
            {
                for (int i = 0; i < s_modules.Count(); ++i)
                {
                    const float diff = static_cast<float>(max) - s_modules[i].maxSpeed;
                    if (s_modules[i].base == base && diff > -1.0f && diff < 1.0f)
                        return s_modules[i].ramType;
                }
                return -1;
            }

            bool ReadRamInfo(void* closure, int* base, int* max)
            {
                __try
                {
                    const int* tuple = reinterpret_cast<const int*>(
                        static_cast<const unsigned char*>(closure) + s_offRamInfo);
                    *base = tuple[0];
                    *max = tuple[1];
                    return true;
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                    Hook::Fault(&s_filterFaulted, "RamWizz.<OnRamModuleChange>b__0");
                    return false;
                }
            }

            // The game lists every frequency up to the module's max, so without this a
            // DDR4 stick shows the DDR1 clocks and a DDR3 stick those of DDR1 and DDR2.
            bool FilterDetour(void* closure, int frequency, void* method)
            {
                const bool shown = s_originalFilter(closure, frequency, method);
                if (!shown || !Hook::Active() || s_filterFaulted || !closure)
                    return shown;

                int base = 0;
                int max = 0;
                if (!ReadRamInfo(closure, &base, &max))
                    return shown;

                const int type = FindModuleType(base, max);
                if (type < 0)
                {
                    if (InterlockedCompareExchange(&s_missLogged, 1, 0) == 0)
                        Log::Debug(Util::Text("[!] RamWizz: no RAM type for module base=").Add(base)
                            .Add(" max=").Add(max).Add("; listing all frequencies").Str());
                    return shown;
                }

                const RamProfile* profile = RamTypeRegistry::FindById(type);
                return profile ? HasStep(profile, frequency) : !AddedByLoader(frequency);
            }

            // Compiler-generated names, tied to this game build. If an update renames
            // them, only the per-module filtering is lost.
            bool InstallModuleFilter()
            {
                void* wizz = Il2Cpp::ResolveClass(nullptr, "", "RamWizz");
                void* closure = Il2Cpp::ResolveNestedClass(wizz, "<>c__DisplayClass23_0");

                s_offRamInfo = Il2Cpp::FieldOffset(Il2Cpp::ResolveField(closure, "RamInfo"));
                if (s_offRamInfo < 0)
                    return false;

                return Hook::AttachToClass(wizz, "RamWizz", "<GetRamInfo>b__26_2", 1,
                    reinterpret_cast<void*>(&AddRamInfoDetour),
                    reinterpret_cast<void**>(&s_originalAddRamInfo))
                    && Hook::AttachToClass(closure, "RamWizz.<>c__DisplayClass23_0", "<OnRamModuleChange>b__0", 1,
                        reinterpret_cast<void*>(&FilterDetour),
                        reinterpret_cast<void**>(&s_originalFilter));
            }

            void* Detour(void* self, void* method)
            {
                void* result = s_original(self, method);

                if (Hook::Active() && result && s_frequencies.Count() > 0)
                    AddCustomFrequencies(result);

                return result;
            }
        }

        bool Install()
        {
            PrepareFrequencies();

            // No steps configured, so there is nothing to offer.
            if (s_frequencies.Count() == 0)
                return true;

            if (!Hook::Attach(nullptr, "", "CareerStatus", "GetAllRAMFrequencies", 0,
                reinterpret_cast<void*>(&Detour),
                reinterpret_cast<void**>(&s_original)))
                return false;

            if (!InstallModuleFilter())
                Log::Write("[!] RamWizz: module filter not available; every stick lists all custom frequencies");

            return true;
        }
    }
}