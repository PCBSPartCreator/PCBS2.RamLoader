#pragma once

namespace RamLoader
{
    // Only installed when Debug=true. Observes, never changes the result.
    namespace Diagnostics
    {
        bool Install();
    }
}