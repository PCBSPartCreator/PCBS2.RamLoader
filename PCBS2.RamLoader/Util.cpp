#include <Windows.h>
#include "Util.h"

namespace RamLoader
{
    namespace Util
    {
        int Length(const char* text)
        {
            if (!text)
                return 0;

            int length = 0;
            while (text[length] != '\0')
                ++length;
            return length;
        }

        void Copy(char* destination, int size, const char* source)
        {
            if (!destination || size <= 0)
                return;

            int i = 0;
            if (source)
            {
                while (i < size - 1 && source[i] != '\0')
                {
                    destination[i] = source[i];
                    ++i;
                }
            }
            destination[i] = '\0';
        }

        bool EqualsNoCase(const char* a, const char* b)
        {
            if (!a || !b)
                return false;

            while (*a != '\0' && *b != '\0')
            {
                if (Lower(*a) != Lower(*b))
                    return false;
                ++a;
                ++b;
            }
            return *a == *b;
        }

        bool StartsWithNoCase(const char* text, const char* prefix)
        {
            if (!text || !prefix)
                return false;

            while (*prefix != '\0')
            {
                if (Lower(*text) != Lower(*prefix))
                    return false;
                ++text;
                ++prefix;
            }
            return true;
        }

        bool IsAscii(const char* text)
        {
            if (!text)
                return false;

            for (const char* p = text; *p != '\0'; ++p)
            {
                const unsigned char c = static_cast<unsigned char>(*p);
                if (c < 0x20 || c > 0x7E)
                    return false;
            }
            return true;
        }

        void* HeapGrow(void* block, int bytes)
        {
            if (bytes <= 0)
                return nullptr;

            HANDLE heap = GetProcessHeap();
            if (!heap)
                return nullptr;

            // HeapReAlloc moves the elements, hence trivially copyable types only.
            return block
                ? HeapReAlloc(heap, 0, block, static_cast<SIZE_T>(bytes))
                : HeapAlloc(heap, 0, static_cast<SIZE_T>(bytes));
        }

        void HeapRelease(void* block)
        {
            if (block)
                HeapFree(GetProcessHeap(), 0, block);
        }

        int ToInt(const char* text)
        {
            if (!text)
                return 0;

            while (*text == ' ' || *text == '\t')
                ++text;

            bool negative = false;
            if (*text == '-' || *text == '+')
            {
                negative = (*text == '-');
                ++text;
            }

            int value = 0;
            while (*text >= '0' && *text <= '9')
            {
                value = value * 10 + (*text - '0');
                ++text;
            }

            return negative ? -value : value;
        }

        float ToFloat(const char* text)
        {
            if (!text)
                return 0.0f;

            while (*text == ' ' || *text == '\t')
                ++text;

            bool negative = false;
            if (*text == '-' || *text == '+')
            {
                negative = (*text == '-');
                ++text;
            }

            double value = 0.0;
            while (*text >= '0' && *text <= '9')
            {
                value = value * 10.0 + (*text - '0');
                ++text;
            }

            if (*text == '.' || *text == ',')
            {
                ++text;
                double scale = 0.1;
                while (*text >= '0' && *text <= '9')
                {
                    value += (*text - '0') * scale;
                    scale *= 0.1;
                    ++text;
                }
            }

            return static_cast<float>(negative ? -value : value);
        }

        Text::Text() : m_length(0)
        {
            m_buffer[0] = '\0';
        }

        Text::Text(const char* start) : m_length(0)
        {
            m_buffer[0] = '\0';
            Add(start);
        }

        void Text::Put(const char* text, int length)
        {
            const int capacity = static_cast<int>(sizeof(m_buffer)) - 1;

            for (int i = 0; i < length && m_length < capacity; ++i)
                m_buffer[m_length++] = text[i];

            m_buffer[m_length] = '\0';
        }

        Text& Text::Add(const char* text)
        {
            if (text)
                Put(text, Length(text));
            return *this;
        }

        Text& Text::Add(int value)
        {
            char digits[12];
            int count = 0;

            bool negative = value < 0;
            unsigned int magnitude = negative
                ? static_cast<unsigned int>(-static_cast<long long>(value))
                : static_cast<unsigned int>(value);

            do
            {
                digits[count++] = static_cast<char>('0' + (magnitude % 10));
                magnitude /= 10;
            } while (magnitude != 0 && count < static_cast<int>(sizeof(digits)));

            if (negative)
                Put("-", 1);

            char ordered[12];
            for (int i = 0; i < count; ++i)
                ordered[i] = digits[count - 1 - i];

            Put(ordered, count);
            return *this;
        }

        Text& Text::Add(float value, int decimals)
        {
            if (decimals < 0)
                decimals = 0;
            if (decimals > 6)
                decimals = 6;

            bool negative = value < 0.0f;
            if (negative)
                value = -value;

            int scale = 1;
            for (int i = 0; i < decimals; ++i)
                scale *= 10;

            const long long total = static_cast<long long>(static_cast<double>(value) * scale + 0.5);
            const long long whole = total / scale;
            long long fraction = total % scale;

            if (negative)
                Put("-", 1);

            Add(static_cast<int>(whole));

            if (decimals > 0)
            {
                char digits[8];
                for (int i = decimals - 1; i >= 0; --i)
                {
                    digits[i] = static_cast<char>('0' + (fraction % 10));
                    fraction /= 10;
                }

                Put(".", 1);
                Put(digits, decimals);
            }

            return *this;
        }
    }
}