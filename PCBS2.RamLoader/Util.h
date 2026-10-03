#pragma once

namespace RamLoader
{
    namespace Util
    {
        // ASCII only, which is all the ini and the RAM type names use.
        inline char Lower(char c)
        {
            return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : c;
        }

        int Length(const char* text);
        void Copy(char* destination, int size, const char* source);
        bool EqualsNoCase(const char* a, const char* b);
        bool StartsWithNoCase(const char* text, const char* prefix);
        bool IsAscii(const char* text);
        int ToInt(const char* text);
        float ToFloat(const char* text);

        // Keeps Windows.h out of every header that uses the List below.
        void* HeapGrow(void* block, int bytes);
        void HeapRelease(void* block);

        // Growable array for trivially copyable types, stands in for std::vector.
        template <typename T>
        class List
        {
        public:
            List() : m_items(nullptr), m_count(0), m_capacity(0) {}
            ~List() { Release(); }

            List(const List&) = delete;
            List& operator=(const List&) = delete;

            bool Add(const T& item)
            {
                if (m_count == m_capacity && !Grow())
                    return false;

                m_items[m_count++] = item;
                return true;
            }

            void Release()
            {
                HeapRelease(m_items);
                m_items = nullptr;
                m_count = 0;
                m_capacity = 0;
            }

            int Count() const { return m_count; }
            T* Items() const { return m_items; }

            T& operator[](int index) { return m_items[index]; }
            const T& operator[](int index) const { return m_items[index]; }

        private:
            bool Grow()
            {
                const int capacity = (m_capacity > 0) ? m_capacity * 2 : 8;
                void* block = HeapGrow(m_items, capacity * static_cast<int>(sizeof(T)));
                if (!block)
                    return false;

                m_items = static_cast<T*>(block);
                m_capacity = capacity;
                return true;
            }

            T* m_items;
            int m_count;
            int m_capacity;
        };

        // Builds log lines without std::string, and floats without sprintf_s.
        class Text
        {
        public:
            Text();
            explicit Text(const char* start);

            Text& Add(const char* text);
            Text& Add(int value);
            Text& Add(float value, int decimals);

            const char* Str() const { return m_buffer; }

        private:
            void Put(const char* text, int length);

            char m_buffer[256];
            int m_length;
        };
    }
}