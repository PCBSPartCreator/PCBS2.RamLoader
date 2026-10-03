#include <Windows.h>
#include "Config.h"
#include "Log.h"
#include "Paths.h"
#include "Util.h"

namespace RamLoader
{
    namespace Config
    {
        namespace
        {
            bool s_enabled = true;
            bool s_raiseVoltageLimit = true;
            bool s_enableDdr3 = false;

            Util::List<RamProfile> s_profiles;
            Util::List<int> s_steps;

            // Ini files here are a few hundred bytes, anything larger is a mistake.
            const int kMaxIniBytes = 32 * 1024;
            char s_content[kMaxIniBytes + 1];

            // Steps of the section currently being parsed.
            Util::List<int> s_pendingSteps;

            // DDR3 is in the game's enum but has no stock parts and no support. It is one
            // switch with fixed values on purpose, so every DDR3 part behaves the same.
            const char kDdr3Name[] = "DDR3";
            const int kDdr3Steps[] = { 800, 1066, 1333, 1600, 1866, 2133, 2400, 2666, 2933, 3200 };

            const char kRamTypePrefix[] = "RamType.";
            const int kRamTypePrefixLength = sizeof(kRamTypePrefix) - 1;

            const char kDefaultIni[] =
                "; PCBS2.RamLoader configuration\r\n"
                ";\r\n"
                "; [General]\r\n"
                ";   EnableRamLoader    true/false, turns the whole addon on or off.\r\n"
                ";   Debug              true/false, extra log lines and diagnostics.\r\n"
                ";   RaiseVoltageLimit  true/false, raises the BIOS RAM voltage cap to the\r\n"
                ";                      highest VoltageMax below.\r\n"
                ";   EnableDDR3         true/false, adds CPU, BIOS and RamWizz support for the\r\n"
                ";                      game's unused DDR3 type (1.50-1.65 V, 800-3200).\r\n"
                ";\r\n"
                "; [RamType.<Name>]     One section per custom RAM type.\r\n"
                ";   Enabled            true/false, default true.\r\n"
                ";   Id                 100 to 999, unique per type.\r\n"
                ";   DisplayName        Name in the part files and in game, default <Name>.\r\n"
                ";                      Plain ASCII, at most 47 characters, must not match\r\n"
                ";                      DDR3, DDR4 or DDR5.\r\n"
                ";   VoltageStandard    Stock voltage, e.g. 2.5\r\n"
                ";   VoltageMax         Highest voltage the BIOS allows, not below VoltageStandard.\r\n"
                ";   FrequencySteps     Comma separated clock steps for BIOS and RamWizz.\r\n"
                "\r\n"
                "[General]\r\n"
                "EnableRamLoader=true\r\n"
                "Debug=false\r\n"
                "RaiseVoltageLimit=true\r\n"
                "EnableDDR3=false\r\n"
                "\r\n"
                "[RamType.DDR1]\r\n"
                "Enabled=true\r\n"
                "Id=100\r\n"
                "DisplayName=DDR1\r\n"
                "VoltageStandard=2.5\r\n"
                "VoltageMax=3.0\r\n"
                "FrequencySteps=200,266,333,400,433,466,500,533,600\r\n"
                "\r\n"
                "[RamType.DDR2]\r\n"
                "Enabled=true\r\n"
                "Id=101\r\n"
                "DisplayName=DDR2\r\n"
                "VoltageStandard=1.8\r\n"
                "VoltageMax=2.3\r\n"
                "FrequencySteps=400,533,667,800,1066,1150,1200\r\n";

            void WriteDefaultIni()
            {
                HANDLE file = CreateFileW(Paths::IniFile(), GENERIC_WRITE, 0,
                    nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);

                if (file == INVALID_HANDLE_VALUE)
                    return;

                DWORD written = 0;
                WriteFile(file, kDefaultIni, sizeof(kDefaultIni) - 1, &written, nullptr);
                CloseHandle(file);
            }

            bool ReadIni()
            {
                HANDLE file = CreateFileW(Paths::IniFile(), GENERIC_READ, FILE_SHARE_READ,
                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

                if (file == INVALID_HANDLE_VALUE)
                    return false;

                LARGE_INTEGER size;
                if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 || size.QuadPart > kMaxIniBytes)
                {
                    CloseHandle(file);
                    return false;
                }

                DWORD read = 0;
                const BOOL ok = ReadFile(file, s_content, static_cast<DWORD>(size.QuadPart), &read, nullptr);
                CloseHandle(file);

                if (!ok)
                    return false;

                s_content[read] = '\0';
                return true;
            }

            char* Trim(char* text)
            {
                while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n')
                    ++text;

                char* end = text + Util::Length(text);
                while (end > text)
                {
                    const char c = *(end - 1);
                    if (c != ' ' && c != '\t' && c != '\r' && c != '\n')
                        break;
                    --end;
                }

                *end = '\0';
                return text;
            }

            void WarnValue(const char* section, const char* key, const char* value, const char* problem)
            {
                Log::Write(Util::Text("[!] [").Add(section).Add("] ").Add(key).Add("=").Add(value)
                    .Add(": ").Add(problem).Str());
            }

            // The whole value has to be the number, so "100x" is reported instead of read as 100.
            bool IsInteger(const char* text)
            {
                if (*text == '-' || *text == '+')
                    ++text;

                int digits = 0;
                while (*text >= '0' && *text <= '9')
                {
                    ++text;
                    ++digits;
                }

                // Nine digits always fit into an int.
                return digits > 0 && digits <= 9 && *text == '\0';
            }

            bool IsDecimal(const char* text)
            {
                if (*text == '-' || *text == '+')
                    ++text;

                bool digits = false;
                while (*text >= '0' && *text <= '9')
                {
                    ++text;
                    digits = true;
                }

                if (*text == '.' || *text == ',')
                {
                    ++text;
                    while (*text >= '0' && *text <= '9')
                    {
                        ++text;
                        digits = true;
                    }
                }

                return digits && *text == '\0';
            }

            bool ParseBool(const char* section, const char* key, const char* value, bool fallback)
            {
                if (Util::EqualsNoCase(value, "true") || Util::EqualsNoCase(value, "1")
                    || Util::EqualsNoCase(value, "yes") || Util::EqualsNoCase(value, "on"))
                    return true;

                if (Util::EqualsNoCase(value, "false") || Util::EqualsNoCase(value, "0")
                    || Util::EqualsNoCase(value, "no") || Util::EqualsNoCase(value, "off"))
                    return false;

                WarnValue(section, key, value, fallback ? "not true/false, using true" : "not true/false, using false");
                return fallback;
            }

            // Drops invalid entries with a warning, removes duplicates, sorts ascending.
            void ParseSteps(const char* section, char* csv)
            {
                s_pendingSteps.Release();

                char* cursor = csv;
                while (*cursor != '\0')
                {
                    char* item = cursor;
                    while (*cursor != '\0' && *cursor != ',')
                        ++cursor;
                    if (*cursor == ',')
                        *cursor++ = '\0';

                    item = Trim(item);
                    if (*item == '\0')
                        continue;

                    const int step = IsInteger(item) ? Util::ToInt(item) : 0;
                    if (step <= 0)
                    {
                        Log::Write(Util::Text("[!] [").Add(section).Add("] FrequencySteps: ").Add(item)
                            .Add(" ignored, not a positive whole number").Str());
                        continue;
                    }

                    bool known = false;
                    for (int i = 0; i < s_pendingSteps.Count(); ++i)
                    {
                        if (s_pendingSteps[i] == step)
                        {
                            known = true;
                            break;
                        }
                    }

                    if (!known)
                        s_pendingSteps.Add(step);
                }

                for (int i = 1; i < s_pendingSteps.Count(); ++i)
                {
                    const int value = s_pendingSteps[i];
                    int j = i - 1;
                    while (j >= 0 && s_pendingSteps[j] > value)
                    {
                        s_pendingSteps[j + 1] = s_pendingSteps[j];
                        --j;
                    }
                    s_pendingSteps[j + 1] = value;
                }
            }

            void ResetProfile(RamProfile& profile)
            {
                profile.id = -1;
                profile.name[0] = '\0';
                profile.nameLength = 0;
                profile.voltageStandard = 0.0f;
                profile.voltageMax = 0.0f;
                profile.stepOffset = 0;
                profile.stepCount = 0;
                profile.native = false;
                s_pendingSteps.Release();
            }

            bool Reject(const char* section, const char* reason)
            {
                Log::Write(Util::Text("[!] [").Add(section).Add("] ").Add(reason).Add("; skipped").Str());
                return false;
            }

            bool Validate(const char* section, const RamProfile& profile)
            {
                // Same range as the SocketLoader, well clear of the native enum.
                if (profile.id < 100 || profile.id > 999)
                    return Reject(section, "Id must be between 100 and 999");

                if (profile.nameLength == 0)
                    return Reject(section, "DisplayName missing");

                // Copy truncates, and a cut name would never match the part files.
                if (profile.nameLength > kMaxNameLength)
                    return Reject(section, "DisplayName longer than 47 characters");

                // ResolveName compares ascii, so anything else would never match.
                if (!Util::IsAscii(profile.name))
                    return Reject(section, "DisplayName must be plain ascii");

                if (profile.voltageStandard <= 0.0f)
                    return Reject(section, "VoltageStandard must be greater than zero");

                if (profile.voltageMax <= 0.0f)
                    return Reject(section, "VoltageMax must be greater than zero");

                if (profile.voltageMax < profile.voltageStandard)
                    return Reject(section, "VoltageMax must not be below VoltageStandard");

                for (int i = 0; i < s_profiles.Count(); ++i)
                {
                    if (s_profiles[i].id == profile.id)
                        return Reject(section, "Id already used");

                    if (Util::EqualsNoCase(s_profiles[i].name, profile.name))
                        return Reject(section, "DisplayName already used");
                }

                return true;
            }

            void CommitProfile(const char* section, RamProfile& profile, bool enabled)
            {
                if (!enabled)
                    return;

                if (profile.nameLength == 0)
                {
                    const char* fallback = section + kRamTypePrefixLength;
                    Util::Copy(profile.name, sizeof(profile.name), fallback);
                    profile.nameLength = Util::Length(fallback);
                }

                if (Util::EqualsNoCase(profile.name, kDdr3Name))
                {
                    Reject(section, "DDR3 is built in, use EnableDDR3 in [General] instead");
                    return;
                }

                if (!Validate(section, profile))
                    return;

                profile.stepOffset = s_steps.Count();
                profile.stepCount = 0;

                for (int i = 0; i < s_pendingSteps.Count(); ++i)
                {
                    if (!s_steps.Add(s_pendingSteps[i]))
                        break;
                    ++profile.stepCount;
                }

                if (!s_profiles.Add(profile))
                {
                    Log::Write("[-] Out of memory while storing RAM types");
                    return;
                }

                Log::Debug(Util::Text("[*] [").Add(section).Add("] Id=").Add(profile.id)
                    .Add(" DisplayName=").Add(profile.name)
                    .Add(" FrequencySteps=").Add(profile.stepCount).Str());

                if (profile.stepCount == 0)
                    Log::Write(Util::Text("[!] [").Add(section)
                        .Add("] has no FrequencySteps; BIOS and RamWizz keep native behaviour").Str());
            }

            void AddBuiltInDdr3()
            {
                RamProfile profile;
                ResetProfile(profile);
                Util::Copy(profile.name, sizeof(profile.name), kDdr3Name);
                profile.nameLength = Util::Length(kDdr3Name);
                profile.native = true;
                profile.voltageStandard = 1.50f;
                profile.voltageMax = 1.65f;
                profile.stepOffset = s_steps.Count();

                for (int step : kDdr3Steps)
                {
                    if (!s_steps.Add(step))
                        break;
                    ++profile.stepCount;
                }

                if (!s_profiles.Add(profile))
                    Log::Write("[-] Out of memory while storing RAM types");
            }

            void WarnUnknownKey(const char* section, const char* key)
            {
                Log::Write(Util::Text("[!] [").Add(section).Add("] Unknown key ignored: ").Add(key).Str());
            }

            void ParseDecimal(const char* section, const char* key, const char* value, float& target)
            {
                if (IsDecimal(value))
                    target = Util::ToFloat(value);
                else
                    WarnValue(section, key, value, "not a number");
            }

            void ParseGeneralKey(const char* section, const char* key, const char* value)
            {
                if (Util::EqualsNoCase(key, "EnableRamLoader"))
                    s_enabled = ParseBool(section, key, value, true);
                else if (Util::EqualsNoCase(key, "Debug"))
                    Log::SetDebug(ParseBool(section, key, value, false));
                else if (Util::EqualsNoCase(key, "RaiseVoltageLimit"))
                    s_raiseVoltageLimit = ParseBool(section, key, value, true);
                else if (Util::EqualsNoCase(key, "EnableDDR3"))
                    s_enableDdr3 = ParseBool(section, key, value, false);
                else
                    WarnUnknownKey(section, key);
            }

            void ParseRamTypeKey(const char* section, const char* key, char* value,
                RamProfile& pending, bool& enabled)
            {
                if (Util::EqualsNoCase(key, "Enabled"))
                    enabled = ParseBool(section, key, value, true);
                else if (Util::EqualsNoCase(key, "Id"))
                {
                    if (IsInteger(value))
                        pending.id = Util::ToInt(value);
                    else
                        WarnValue(section, key, value, "not a whole number");
                }
                else if (Util::EqualsNoCase(key, "DisplayName"))
                {
                    // Full length on purpose, Validate rejects names Copy had to cut.
                    Util::Copy(pending.name, sizeof(pending.name), value);
                    pending.nameLength = Util::Length(value);
                }
                else if (Util::EqualsNoCase(key, "VoltageStandard"))
                    ParseDecimal(section, key, value, pending.voltageStandard);
                else if (Util::EqualsNoCase(key, "VoltageMax"))
                    ParseDecimal(section, key, value, pending.voltageMax);
                else if (Util::EqualsNoCase(key, "FrequencySteps"))
                    ParseSteps(section, value);
                else
                    WarnUnknownKey(section, key);
            }

            // Skips the UTF-8 BOM, null when the file is UTF-16.
            char* TextStart()
            {
                const unsigned char* bytes = reinterpret_cast<const unsigned char*>(s_content);

                if ((bytes[0] == 0xFF && bytes[1] == 0xFE) || (bytes[0] == 0xFE && bytes[1] == 0xFF))
                    return nullptr;

                // A BOM would stick to the first section header and drop [General].
                if (bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF)
                    return s_content + 3;

                return s_content;
            }
        }

        void Load()
        {
            if (GetFileAttributesW(Paths::IniFile()) == INVALID_FILE_ATTRIBUTES)
            {
                WriteDefaultIni();
                Log::Write("[+] Created default config: PCBS2.RamLoader.ini (DDR1/DDR2 examples)");
            }

            if (!ReadIni())
            {
                Log::Write("[-] Config not readable; addon disabled");
                s_enabled = false;
                return;
            }

            char* cursor = TextStart();
            if (!cursor)
            {
                Log::Write("[-] Config is saved as UTF-16, please save it as UTF-8; addon disabled");
                s_enabled = false;
                return;
            }

            char section[64] = { '\0' };
            RamProfile pending;
            ResetProfile(pending);
            bool pendingEnabled = true;
            bool inRamType = false;
            bool inUnknown = false;

            while (*cursor != '\0')
            {
                char* line = cursor;
                while (*cursor != '\0' && *cursor != '\n')
                    ++cursor;
                if (*cursor == '\n')
                    *cursor++ = '\0';

                line = Trim(line);

                if (*line == '\0' || *line == ';' || *line == '#')
                    continue;

                if (line[0] == '[')
                {
                    char* end = line + Util::Length(line) - 1;
                    if (*end != ']')
                        continue;
                    *end = '\0';

                    // A new header closes the previous RamType section.
                    if (inRamType)
                        CommitProfile(section, pending, pendingEnabled);

                    Util::Copy(section, sizeof(section), Trim(line + 1));
                    inRamType = Util::StartsWithNoCase(section, kRamTypePrefix);
                    inUnknown = !inRamType && !Util::EqualsNoCase(section, "General");
                    if (inUnknown)
                        Log::Write(Util::Text("[!] Unknown section ignored: [").Add(section).Add("]").Str());

                    ResetProfile(pending);
                    pendingEnabled = true;
                    continue;
                }

                char* separator = line;
                while (*separator != '\0' && *separator != '=')
                    ++separator;
                if (*separator != '=')
                    continue;

                *separator = '\0';
                char* key = Trim(line);
                char* value = Trim(separator + 1);

                // The section itself was already reported.
                if (inUnknown)
                    continue;

                if (inRamType)
                    ParseRamTypeKey(section, key, value, pending, pendingEnabled);
                else
                    ParseGeneralKey(section[0] != '\0' ? section : "General", key, value);
            }

            if (inRamType)
                CommitProfile(section, pending, pendingEnabled);

            s_pendingSteps.Release();

            if (s_enableDdr3)
                AddBuiltInDdr3();

            if (s_enabled)
                Log::Write(Util::Text("[+] Config loaded: ").Add(s_profiles.Count())
                    .Add(" RAM type(s) enabled").Str());
        }

        bool EnableRamLoader() { return s_enabled; }
        bool RaiseVoltageLimit() { return s_raiseVoltageLimit; }

        int RamTypeCount() { return s_profiles.Count(); }

        const RamProfile* RamTypeAt(int index)
        {
            if (index < 0 || index >= s_profiles.Count())
                return nullptr;
            return &s_profiles[index];
        }

        const int* StepsOf(const RamProfile* profile)
        {
            if (!profile || profile->stepCount <= 0)
                return nullptr;
            return s_steps.Items() + profile->stepOffset;
        }
    }
}