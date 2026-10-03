#pragma once

namespace RamLoader
{
    // Prefixes like PCBS2.XPL.log: [+] success, [*] info, [!] warning, [-] error.
    namespace Log
    {
        void Init();
        void Write(const char* message);
        void Shutdown();

        // Set while the ini is parsed, Debug only writes when it is on.
        void SetDebug(bool enabled);
        bool IsDebug();
        void Debug(const char* message);
    }
}