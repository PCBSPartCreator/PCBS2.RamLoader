#include <Windows.h>
#include "Log.h"
#include "Paths.h"
#include "version.h"

namespace RamLoader
{
    namespace Log
    {
        namespace
        {
            HANDLE s_file = INVALID_HANDLE_VALUE;
            SRWLOCK s_lock = SRWLOCK_INIT;
            bool s_debug = false;

            // Caller holds s_lock.
            void WriteLine(const char* text)
            {
                DWORD written = 0;
                WriteFile(s_file, text, static_cast<DWORD>(lstrlenA(text)), &written, nullptr);
                WriteFile(s_file, "\r\n", 2, &written, nullptr);
            }
        }

        void Init()
        {
            AcquireSRWLockExclusive(&s_lock);

            if (s_file == INVALID_HANDLE_VALUE)
            {
                s_file = CreateFileW(Paths::LogFile(), GENERIC_WRITE, FILE_SHARE_READ,
                    nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

                if (s_file != INVALID_HANDLE_VALUE)
                    WriteLine(
                        "========================================\r\n"
                        "PCBS2.RamLoader v" RL_VERSION_STR " - Custom RAM Type Loader\r\n"
                        "========================================");
            }

            ReleaseSRWLockExclusive(&s_lock);
        }

        void Write(const char* message)
        {
            if (!message)
                return;

            AcquireSRWLockExclusive(&s_lock);

            // Inside the lock so Shutdown cannot close the handle in between.
            if (s_file != INVALID_HANDLE_VALUE)
                WriteLine(message);

            ReleaseSRWLockExclusive(&s_lock);
        }

        void Shutdown()
        {
            AcquireSRWLockExclusive(&s_lock);

            if (s_file != INVALID_HANDLE_VALUE)
            {
                CloseHandle(s_file);
                s_file = INVALID_HANDLE_VALUE;
            }

            ReleaseSRWLockExclusive(&s_lock);
        }

        void SetDebug(bool enabled) { s_debug = enabled; }
        bool IsDebug() { return s_debug; }

        void Debug(const char* message)
        {
            if (s_debug)
                Write(message);
        }
    }
}