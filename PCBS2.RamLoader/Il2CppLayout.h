#pragma once
#include <cstdint>

namespace RamLoader
{
    // Runtime object headers on x64. Fields of game classes are resolved by name,
    // these are the only offsets that stay hard coded.
    namespace Il2CppLayout
    {
        const int kObjectHeader = 0x10;   // klass, monitor
        const int kArrayLength = 0x18;    // after the bounds pointer
        const int kArrayData = 0x20;

        static_assert(sizeof(void*) == 8, "x64 only");
        static_assert(kObjectHeader == 2 * sizeof(void*), "object header is klass plus monitor");
        static_assert(kArrayLength == kObjectHeader + sizeof(void*), "array bounds pointer follows the header");
        static_assert(kArrayData == kArrayLength + sizeof(uintptr_t), "array data follows max_length");

        inline void* ObjectClass(void* obj)
        {
            return *static_cast<void**>(obj);
        }

        // Payload of a boxed enum or int.
        inline int BoxedInt(void* boxed)
        {
            return *reinterpret_cast<int*>(static_cast<unsigned char*>(boxed) + kObjectHeader);
        }

        // max_length is pointer sized, the low half is enough for any real array.
        inline int ArrayLength(void* array)
        {
            return static_cast<int>(*reinterpret_cast<uint32_t*>(static_cast<unsigned char*>(array) + kArrayLength));
        }

        template <typename T>
        inline T* ArrayData(void* array)
        {
            return reinterpret_cast<T*>(static_cast<unsigned char*>(array) + kArrayData);
        }
    }
}