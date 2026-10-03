#include <Windows.h>
#include <cstdint>
#include "Il2Cpp.h"
#include "Il2CppLayout.h"
#include "Log.h"
#include "Util.h"

namespace RamLoader
{
    namespace Il2Cpp
    {
        namespace
        {
            typedef void* (*DomainGetFn)();
            typedef void** (*DomainGetAssembliesFn)(void* domain, size_t* size);
            typedef void* (*AssemblyGetImageFn)(void* assembly);
            typedef const char* (*ImageGetNameFn)(void* image);
            typedef void* (*ClassFromNameFn)(void* image, const char* ns, const char* name);
            typedef void* (*ClassGetMethodFromNameFn)(void* klass, const char* name, int argsCount);
            typedef void* (*ClassGetFieldFromNameFn)(void* klass, const char* name);
            typedef void (*FieldStaticGetValueFn)(void* field, void* value);
            typedef void (*FieldStaticSetValueFn)(void* field, void* value);
            typedef size_t(*FieldGetOffsetFn)(void* field);
            typedef void* (*ClassGetNestedTypesFn)(void* klass, void** iter);
            typedef const char* (*ClassGetNameFn)(void* klass);
            typedef void (*GcWbarrierSetFieldFn)(void* obj, void** targetAddress, void* value);
            typedef uint32_t(*ArrayLengthFn)(void* array);
            typedef unsigned short* (*StringCharsFn)(void* str);
            typedef int32_t(*StringLengthFn)(void* str);
            typedef void (*RuntimeClassInitFn)(void* klass);
            typedef void* (*StringNewFn)(const char* str);

            // Handle is uint32_t; void* would read garbage in the upper half of rax.
            typedef uint32_t(*GcHandleNewFn)(void* obj, bool pinned);
            typedef void (*GcHandleFreeFn)(uint32_t handle);

            void* s_domain = nullptr;
            void* s_defaultImage = nullptr;

            const unsigned char* s_codeStart = nullptr;
            const unsigned char* s_codeEnd = nullptr;

            DomainGetFn s_domainGet = nullptr;
            DomainGetAssembliesFn s_domainGetAssemblies = nullptr;
            AssemblyGetImageFn s_assemblyGetImage = nullptr;
            ImageGetNameFn s_imageGetName = nullptr;
            ClassFromNameFn s_classFromName = nullptr;
            ClassGetMethodFromNameFn s_classGetMethodFromName = nullptr;
            ClassGetFieldFromNameFn s_classGetFieldFromName = nullptr;
            ClassGetNestedTypesFn s_classGetNestedTypes = nullptr;
            ClassGetNameFn s_classGetName = nullptr;
            GcWbarrierSetFieldFn s_gcWbarrierSetField = nullptr;
            FieldStaticGetValueFn s_fieldStaticGetValue = nullptr;
            FieldStaticSetValueFn s_fieldStaticSetValue = nullptr;
            FieldGetOffsetFn s_fieldGetOffset = nullptr;
            ArrayLengthFn s_arrayLength = nullptr;
            StringCharsFn s_stringChars = nullptr;
            StringLengthFn s_stringLength = nullptr;
            RuntimeClassInitFn s_runtimeClassInit = nullptr;
            StringNewFn s_stringNew = nullptr;
            GcHandleNewFn s_gcHandleNew = nullptr;
            GcHandleFreeFn s_gcHandleFree = nullptr;

            template <typename T>
            bool Resolve(HMODULE module, const char* name, T& target)
            {
                target = reinterpret_cast<T>(GetProcAddress(module, name));
                if (target)
                    return true;

                Log::Write(Util::Text("[-] IL2CPP export missing: ").Add(name).Str());
                return false;
            }

            // Only one feature depends on these, so a miss is just a warning.
            template <typename T>
            void ResolveOptional(HMODULE module, const char* name, T& target)
            {
                target = reinterpret_cast<T>(GetProcAddress(module, name));
                if (!target)
                    Log::Write(Util::Text("[!] IL2CPP export missing: ").Add(name).Add(" (optional)").Str());
            }

            // Setup only, a handful of calls, so no image cache with a fixed size.
            void* FindImage(const char* name)
            {
                size_t count = 0;
                void** assemblies = s_domainGetAssemblies(s_domain, &count);

                for (size_t i = 0; i < count; ++i)
                {
                    void* image = s_assemblyGetImage(assemblies[i]);
                    const char* imageName = image ? s_imageGetName(image) : nullptr;
                    if (imageName && lstrcmpA(imageName, name) == 0)
                        return image;
                }

                return nullptr;
            }
        }

        bool Init()
        {
            HMODULE gameAssembly = GetModuleHandleA("GameAssembly.dll");
            if (!gameAssembly)
            {
                Log::Write("[-] GameAssembly.dll not loaded");
                return false;
            }

            bool ok = true;
            ok &= Resolve(gameAssembly, "il2cpp_domain_get", s_domainGet);
            ok &= Resolve(gameAssembly, "il2cpp_domain_get_assemblies", s_domainGetAssemblies);
            ok &= Resolve(gameAssembly, "il2cpp_assembly_get_image", s_assemblyGetImage);
            ok &= Resolve(gameAssembly, "il2cpp_image_get_name", s_imageGetName);
            ok &= Resolve(gameAssembly, "il2cpp_class_from_name", s_classFromName);
            ok &= Resolve(gameAssembly, "il2cpp_class_get_method_from_name", s_classGetMethodFromName);
            ok &= Resolve(gameAssembly, "il2cpp_class_get_field_from_name", s_classGetFieldFromName);
            ok &= Resolve(gameAssembly, "il2cpp_field_static_get_value", s_fieldStaticGetValue);
            ok &= Resolve(gameAssembly, "il2cpp_field_get_offset", s_fieldGetOffset);
            ok &= Resolve(gameAssembly, "il2cpp_string_chars", s_stringChars);
            ok &= Resolve(gameAssembly, "il2cpp_string_length", s_stringLength);
            ok &= Resolve(gameAssembly, "il2cpp_runtime_class_init", s_runtimeClassInit);
            ok &= Resolve(gameAssembly, "il2cpp_string_new", s_stringNew);
            ok &= Resolve(gameAssembly, "il2cpp_gchandle_new", s_gcHandleNew);
            ok &= Resolve(gameAssembly, "il2cpp_gchandle_free", s_gcHandleFree);

            ResolveOptional(gameAssembly, "il2cpp_field_static_set_value", s_fieldStaticSetValue);
            ResolveOptional(gameAssembly, "il2cpp_array_length", s_arrayLength);
            ResolveOptional(gameAssembly, "il2cpp_class_get_nested_types", s_classGetNestedTypes);
            ResolveOptional(gameAssembly, "il2cpp_class_get_name", s_classGetName);
            ResolveOptional(gameAssembly, "il2cpp_gc_wbarrier_set_field", s_gcWbarrierSetField);

            if (!ok)
                return false;

            const unsigned char* base = reinterpret_cast<const unsigned char*>(gameAssembly);
            const IMAGE_DOS_HEADER* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
            const IMAGE_NT_HEADERS* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
            s_codeStart = base;
            s_codeEnd = base + nt->OptionalHeader.SizeOfImage;

            s_domain = s_domainGet();
            if (!s_domain)
            {
                Log::Write("[-] IL2CPP domain not available");
                return false;
            }

            s_defaultImage = FindImage("Assembly-CSharp.dll");
            if (!s_defaultImage)
            {
                Log::Write("[-] Image not found: Assembly-CSharp.dll");
                return false;
            }

            return true;
        }

        void* ResolveClass(const char* imageName, const char* namespaceName, const char* className)
        {
            void* image = imageName ? FindImage(imageName) : s_defaultImage;
            return image ? s_classFromName(image, namespaceName, className) : nullptr;
        }

        void* ResolveNestedClass(void* outer, const char* name)
        {
            if (!outer || !s_classGetNestedTypes || !s_classGetName)
                return nullptr;

            void* iter = nullptr;
            while (void* nested = s_classGetNestedTypes(outer, &iter))
            {
                const char* nestedName = s_classGetName(nested);
                if (nestedName && lstrcmpA(nestedName, name) == 0)
                    return nested;
            }
            return nullptr;
        }

        void* ResolveMethod(void* klass, const char* methodName, int paramCount)
        {
            return klass ? s_classGetMethodFromName(klass, methodName, paramCount) : nullptr;
        }

        // MethodInfo starts with methodPointer in every IL2CPP version.
        void* GetMethodPointer(void* method)
        {
            return method ? *reinterpret_cast<void**>(method) : nullptr;
        }

        void EnsureClassInitialized(void* klass)
        {
            if (klass)
                s_runtimeClassInit(klass);
        }

        void* ResolveField(void* klass, const char* fieldName)
        {
            return klass ? s_classGetFieldFromName(klass, fieldName) : nullptr;
        }

        int FieldOffset(void* field)
        {
            return field ? static_cast<int>(s_fieldGetOffset(field)) : -1;
        }

        void* GetStaticFieldObject(void* field)
        {
            if (!field)
                return nullptr;

            void* value = nullptr;
            s_fieldStaticGetValue(field, &value);
            return value;
        }

        int GetStaticFieldInt(void* field)
        {
            if (!field)
                return 0;

            int value = 0;
            s_fieldStaticGetValue(field, &value);
            return value;
        }

        float GetStaticFieldFloat(void* field)
        {
            if (!field)
                return 0.0f;

            float value = 0.0f;
            s_fieldStaticGetValue(field, &value);
            return value;
        }

        bool SetStaticFieldFloat(void* field, float value)
        {
            if (!field || !s_fieldStaticSetValue)
                return false;

            // Scalar field, no write barrier needed.
            s_fieldStaticSetValue(field, &value);
            return true;
        }

        void* GetObjectClass(void* obj)
        {
            return obj ? Il2CppLayout::ObjectClass(obj) : nullptr;
        }

        bool CanWriteReferences()
        {
            return s_gcWbarrierSetField != nullptr;
        }

        void WriteReference(void* obj, void** address, void* value)
        {
            s_gcWbarrierSetField(obj, address, value);
        }

        bool IsGameCode(const void* address)
        {
            const unsigned char* p = static_cast<const unsigned char*>(address);
            return p >= s_codeStart && p < s_codeEnd;
        }

        bool ArrayLayoutMatches(void* array)
        {
            if (!array)
                return false;

            if (!s_arrayLength)
                return true;

            return static_cast<int>(s_arrayLength(array)) == Il2CppLayout::ArrayLength(array);
        }

        int ArrayLength(void* array)
        {
            return array ? Il2CppLayout::ArrayLength(array) : 0;
        }

        void* ArrayGetElement(void* array, int index)
        {
            if (!array || index < 0 || index >= ArrayLength(array))
                return nullptr;

            return Il2CppLayout::ArrayData<void*>(array)[index];
        }

        const unsigned short* StringChars(void* il2cppString)
        {
            return il2cppString ? s_stringChars(il2cppString) : nullptr;
        }

        int StringLength(void* il2cppString)
        {
            return il2cppString ? static_cast<int>(s_stringLength(il2cppString)) : 0;
        }

        void StringToUtf8(void* il2cppString, char* buffer, int size)
        {
            if (!buffer || size <= 0)
                return;

            buffer[0] = '\0';

            const unsigned short* chars = StringChars(il2cppString);
            const int length = StringLength(il2cppString);
            if (!chars || length <= 0)
                return;

            const int written = WideCharToMultiByte(CP_UTF8, 0,
                reinterpret_cast<const wchar_t*>(chars), length, buffer, size - 1, nullptr, nullptr);

            buffer[(written > 0 && written < size) ? written : 0] = '\0';
        }

        void* NewString(const char* text)
        {
            return text ? s_stringNew(text) : nullptr;
        }

        unsigned int RootObject(void* obj)
        {
            return obj ? s_gcHandleNew(obj, false) : 0;
        }

        void FreeHandle(unsigned int handle)
        {
            if (handle != 0)
                s_gcHandleFree(handle);
        }
    }
}