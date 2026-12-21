/* nt_test.h - Mini framework de testes de host, sem dependências. */
#ifndef NT_TEST_H
#define NT_TEST_H

#include <stdio.h>

static int nt_test_failures = 0;

#define NT_CHECK(cond)                                                     \
    do {                                                                   \
        if (!(cond)) {                                                     \
            fprintf(stderr, "%s:%d: falhou: %s\n", __FILE__, __LINE__, #cond); \
            nt_test_failures++;                                            \
        }                                                                  \
    } while (0)

#define NT_CHECK_EQ_U32(a, b)                                              \
    do {                                                                   \
        unsigned long nt_a_ = (unsigned long)(a), nt_b_ = (unsigned long)(b); \
        if (nt_a_ != nt_b_) {                                              \
            fprintf(stderr, "%s:%d: falhou: %s == %s (0x%08lX != 0x%08lX)\n", \
                    __FILE__, __LINE__, #a, #b, nt_a_, nt_b_);             \
            nt_test_failures++;                                            \
        }                                                                  \
    } while (0)

#define NT_TEST_RESULT() (nt_test_failures == 0 ? 0 : 1)

#endif /* NT_TEST_H */
