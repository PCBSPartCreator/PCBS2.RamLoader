#pragma once

namespace RamLoader
{
    // Custom type names out of the part xml, and the cpu memory profile for them.
    namespace PartDataHooks
    {
        // False only when the parse hook is missing, custom parts cannot import then.
        bool Install();
    }
}