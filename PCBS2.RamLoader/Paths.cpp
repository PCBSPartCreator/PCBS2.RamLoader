#include <Windows.h>
#include "Paths.h"

namespace RamLoader
{
    namespace Paths
    {
        namespace
        {
            const int kMaxChars = 1024;

            wchar_t s_addonDir[kMaxChars];
            wchar_t s_logFile[kMaxChars];
            wchar_t s_iniFile[kMaxChars];

            bool Join(wchar_t* destination, const wchar_t* fileName)
            {
                const int dirLength = lstrlenW(s_addonDir);
                const int fileLength = lstrlenW(fileName);
                if (dirLength + fileLength >= kMaxChars)
                    return false;

                for (int i = 0; i < dirLength; ++i)
                    destination[i] = s_addonDir[i];
                for (int i = 0; i <= fileLength; ++i)
                    destination[dirLength + i] = fileName[i];

                return true;
            }
        }

        bool Init()
        {
            // Any address inside this DLL identifies the module.
            HMODULE self = nullptr;
            if (!GetModuleHandleExW(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(&s_addonDir), &self))
                return false;

            const DWORD length = GetModuleFileNameW(self, s_addonDir, kMaxChars);
            if (length == 0 || length >= static_cast<DWORD>(kMaxChars))
                return false;

            wchar_t* slash = nullptr;
            for (wchar_t* p = s_addonDir; *p != L'\0'; ++p)
            {
                if (*p == L'\\' || *p == L'/')
                    slash = p;
            }

            if (!slash)
                return false;

            slash[1] = L'\0';

            return Join(s_logFile, L"PCBS2.RamLoader.log")
                && Join(s_iniFile, L"PCBS2.RamLoader.ini");
        }

        const wchar_t* LogFile() { return s_logFile; }
        const wchar_t* IniFile() { return s_iniFile; }

        void AddonDirUtf8(char* buffer, int size)
        {
            if (!buffer || size <= 0)
                return;

            const int written = WideCharToMultiByte(CP_UTF8, 0, s_addonDir, -1, buffer, size, nullptr, nullptr);
            if (written <= 0)
                buffer[0] = '\0';
        }
    }
}