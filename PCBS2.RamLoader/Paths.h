#pragma once

namespace RamLoader
{
    // Everything sits next to the DLL, wherever it was installed.
    namespace Paths
    {
        bool Init();

        const wchar_t* LogFile();
        const wchar_t* IniFile();

        // For the log, which is UTF-8.
        void AddonDirUtf8(char* buffer, int size);
    }
}