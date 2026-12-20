#include <stddef.h>
#include <stdint.h>

extern "C" {

void *memcpy(void *dest, const void *src, size_t n) {
    uint8_t *pdest = (uint8_t *)dest;
    const uint8_t *psrc = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) {
        pdest[i] = psrc[i];
    }
    return dest;
}

void *memset(void *s, int c, size_t n) {
    uint8_t *p = (uint8_t *)s;
    for (size_t i = 0; i < n; i++) {
        p[i] = (uint8_t)c;
    }
    return s;
}

void *memmove(void *dest, const void *src, size_t n) {
    uint8_t *pdest = (uint8_t *)dest;
    const uint8_t *psrc = (const uint8_t *)src;
    if (src > dest) {
        for (size_t i = 0; i < n; i++) {
            pdest[i] = psrc[i];
        }
    } else if (src < dest) {
        for (size_t i = n; i > 0; i--) {
            pdest[i - 1] = psrc[i - 1];
        }
    }
    return dest;
}

int memcmp(const void *s1, const void *s2, size_t n) {
    const uint8_t *p1 = (const uint8_t *)s1;
    const uint8_t *p2 = (const uint8_t *)s2;
    for (size_t i = 0; i < n; i++) {
        if (p1[i] != p2[i]) {
            return p1[i] < p2[i] ? -1 : 1;
        }
    }
    return 0;
}
size_t strlen(const char *s) {
    size_t len = 0;
    while (s[len]) len++;
    return len;
}

char *strchr(const char *s, int c) {
    while (*s != (char)c) {
        if (!*s++) return nullptr;
    }
    return (char *)s;
}
static uint8_t stb_heap[256 * 1024];
static size_t  stb_heap_offset = 0;

static void* stb_alloc(size_t size) {
    size = (size + 15) & ~15; 
    if (stb_heap_offset + size > sizeof(stb_heap)) {
        stb_heap_offset = 0; 
    }
    void* ptr = &stb_heap[stb_heap_offset];
    stb_heap_offset += size;
    return ptr;
}

static void stb_free(void* ptr) {
    (void)ptr;
}

    float sqrtf(float x) {
        if (x <= 0.0f) return 0.0f;
        float r = x;
        for (int i = 0; i < 10; i++) r = 0.5f * (r + x / r);
        return r;
    }

    float fmodf(float x, float y) {
        if (y == 0.0f) return 0.0f;
        return x - (int)(x / y) * y;
    }

    float cosf(float x) {
        const float PI = 3.14159265f;
        const float TWO_PI = 6.28318530f;
        x = fmodf(x, TWO_PI);
        if (x < 0) x += TWO_PI;
        if (x > PI) x -= TWO_PI;
        float x2 = x * x;
        return 1.0f - x2 / 2.0f + (x2 * x2) / 24.0f - (x2 * x2 * x2) / 720.0f;
    }

    float acosf(float x) {
        if (x <= -1.0f) return 3.14159265f;
        if (x >= 1.0f) return 0.0f;
        float negate = float(x < 0);
        x = x < 0 ? -x : x;
        float ret = -0.0187293f;
        ret = ret * x + 0.0742610f;
        ret = ret * x - 0.2121144f;
        ret = ret * x + 1.5707288f;
        ret = ret * sqrtf(1.0f - x);
        ret = ret - 2.0f * negate * ret;
        return negate * 3.14159265f + ret;
    }

    float powf(float base, float exp) {
        if (base == 0.0f) return 0.0f;
        bool neg = base < 0.0f;
        float a = neg ? -base : base;
        float r = a;
        for (int i = 0; i < 12; i++) r = (2.0f * r + a / (r * r)) / 3.0f;
        return neg ? -r : r;
    }


}
