/* Host checks for applet/runtime.c, our stand-ins for libc and libgcc.
 * The file is included under other names so it cannot clash with the
 * host's own memcpy and friends. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define memcpy rt_memcpy
#define memmove rt_memmove
#define memset rt_memset
#define memcmp rt_memcmp
#define strlen rt_strlen
#define __mulsi3 rt_mulsi3
#include "../applet/runtime.c"
#undef memcpy
#undef memmove
#undef memset
#undef memcmp
#undef strlen

static int failures, checks;

#define CHECK(cond)                                              \
    do {                                                         \
        checks++;                                                \
        if (!(cond)) {                                           \
            failures++;                                          \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                        \
    } while (0)

static uint32_t rng = 2463534242u;
static uint32_t next(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static void test_moves(void)
{
    /* Every overlap shape, against the host's memmove. */
    for (size_t from = 0; from < 16; from++)
        for (size_t to = 0; to < 16; to++)
            for (size_t n = 0; n + from <= 16 && n + to <= 16; n++) {
                char a[16], b[16];
                for (int i = 0; i < 16; i++)
                    a[i] = b[i] = (char)('a' + i);
                rt_memmove(a + to, a + from, n);
                memmove(b + to, b + from, n);
                CHECK(memcmp(a, b, sizeof a) == 0);
            }

    char buf[8] = "xxxxxxx";
    CHECK(rt_memset(buf, 'z', 3) == buf && memcmp(buf, "zzzxxxx", 8) == 0);
    CHECK(rt_memcpy(buf, "abc", 3) == buf && memcmp(buf, "abcxxxx", 8) == 0);
}

static void test_compare(void)
{
    CHECK(rt_memcmp("abc", "abc", 3) == 0);
    CHECK(rt_memcmp("abc", "abd", 3) < 0);
    CHECK(rt_memcmp("\x80", "\x01", 1) > 0); /* bytes compare unsigned */
    CHECK(rt_memcmp("x", "y", 0) == 0);
    CHECK(rt_strlen("") == 0 && rt_strlen("vim") == 3);
}

static void test_multiply(void)
{
    static const uint32_t edges[] = {0, 1, 2, 10, 0xFFFF, 0x10000, 0x10001,
                                     99999, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF};
    size_t n = sizeof edges / sizeof edges[0];
    for (size_t i = 0; i < n; i++)
        for (size_t j = 0; j < n; j++)
            CHECK(rt_mulsi3(edges[i], edges[j]) == edges[i] * edges[j]);
    int wrong = 0;
    for (int i = 0; i < 100000; i++) {
        uint32_t a = next(), b = next() >> (next() & 31);
        wrong += rt_mulsi3(a, b) != a * b;
    }
    CHECK(wrong == 0);
}

int main(void)
{
    test_moves();
    test_compare();
    test_multiply();
    printf("%d/%d runtime checks passed\n", checks - failures, checks);
    return failures != 0;
}
