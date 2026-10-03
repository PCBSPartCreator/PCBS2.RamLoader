#pragma once

namespace RamLoader
{
    namespace Il2Cpp
    {
        bool Init();

        // imageName may be null, which means Assembly-CSharp.dll.
        void* ResolveClass(const char* imageName, const char* namespaceName, const char* className);
        // Null when the class has no nested type of that name or the exports are missing.
        void* ResolveNestedClass(void* outer, const char* name);
        void* ResolveMethod(void* klass, const char* methodName, int paramCount);
        void* GetMethodPointer(void* method);
        void EnsureClassInitialized(void* klass);

        void* ResolveField(void* klass, const char* fieldName);
        int FieldOffset(void* field);
        void* GetStaticFieldObject(void* field);
        int GetStaticFieldInt(void* field);
        float GetStaticFieldFloat(void* field);
        // False when il2cpp_field_static_set_value is missing.
        bool SetStaticFieldFloat(void* field, float value);

        // Reads the klass pointer directly, no export involved.
        void* GetObjectClass(void* obj);

        // Reference stores into managed memory have to go through the GC write barrier,
        // the incremental GC misses them otherwise. Check CanWriteReferences first.
        bool CanWriteReferences();
        void WriteReference(void* obj, void** address, void* value);

        // True when address lies inside GameAssembly.dll.
        bool IsGameCode(const void* address);

        // Compares the raw length read with il2cpp_array_length. True when that
        // export is missing, there is nothing to compare against then.
        bool ArrayLayoutMatches(void* array);

        int ArrayLength(void* array);
        void* ArrayGetElement(void* array, int index);

        // Raw accessors, safe to call from a detour: no allocation, no metadata lookup.
        const unsigned short* StringChars(void* il2cppString);
        int StringLength(void* il2cppString);

        void StringToUtf8(void* il2cppString, char* buffer, int size);
        void* NewString(const char* text);

        // Strong, not pinned: boehm never moves objects, we only need liveness.
        unsigned int RootObject(void* obj);
        void FreeHandle(unsigned int handle);
    }
}