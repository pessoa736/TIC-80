// The few C library functions a cart gets from this fork's compiler, built
// with every cart. Each one is weak: a cart may define its own.

#include "tic80.h"

#define WEAK __attribute__((weak))

WEAK void* memcpy(void* dest, const void* src, size_t size)
{
    // memory.copy, with -mbulk-memory
    __builtin_memcpy(dest, src, size);
    return dest;
}

WEAK void* memmove(void* dest, const void* src, size_t size)
{
    __builtin_memmove(dest, src, size);
    return dest;
}

WEAK void* memset(void* dest, int value, size_t size)
{
    __builtin_memset(dest, value, size);
    return dest;
}

WEAK int memcmp(const void* a, const void* b, size_t size)
{
    const uint8_t* x = a;
    const uint8_t* y = b;

    for(size_t i = 0; i < size; i++)
        if(x[i] != y[i])
            return x[i] - y[i];

    return 0;
}

WEAK size_t strlen(const char* text)
{
    size_t size = 0;

    while(text[size])
        size++;

    return size;
}

WEAK int itoa10(int32_t value, char* text)
{
    char digits[12];
    int count = 0, size = 0;
    uint32_t rest = value < 0 ? 0u - (uint32_t)value : (uint32_t)value;

    do
    {
        digits[count++] = (char)('0' + rest % 10);
        rest /= 10;
    } while(rest);

    if(value < 0)
        text[size++] = '-';

    while(count)
        text[size++] = digits[--count];

    text[size] = '\0';
    return size;
}

// sin on [-pi/2, pi/2], odd polynomial
static float sinHalf(float x)
{
    const float x2 = x * x;
    return x * (1.0f + x2 * (-1.0f / 6 + x2 * (1.0f / 120 + x2 * (-1.0f / 5040 + x2 * (1.0f / 362880)))));
}

WEAK float sinf(float x)
{
    // to [-pi, pi]
    x -= 2 * PI * __builtin_floorf((x + PI) / (2 * PI));

    if(x > PI / 2)
        x = PI - x;
    else if(x < -PI / 2)
        x = -PI - x;

    return sinHalf(x);
}

WEAK float cosf(float x)
{
    return sinf(x + PI / 2);
}

// atan on [-1, 1]
static float atanUnit(float x)
{
    const float x2 = x * x;
    return x * (0.99997726f + x2 * (-0.33262347f + x2 * (0.19354346f + x2 * (-0.11643287f + x2 * (0.05265332f + x2 * -0.01172120f)))));
}

WEAK float atan2f(float y, float x)
{
    if(x == 0 && y == 0)
        return 0;

    const float ax = __builtin_fabsf(x), ay = __builtin_fabsf(y);
    float angle = ax >= ay ? atanUnit(ay / ax) : PI / 2 - atanUnit(ax / ay);

    if(x < 0)
        angle = PI - angle;

    return y < 0 ? -angle : angle;
}
