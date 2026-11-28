#pragma once

/**
 * 极简断言宏：host 单测不引第三方框架（不新增依赖，也不用把 gtest 拖进 CI）。
 * 失败只打印文件行与表达式，不中断 —— 一次跑完看到所有问题比逐个修快。
 */
#include <cmath>
#include <cstdio>
#include <cstring>

namespace host {
inline int g_failures = 0;
inline int g_checks = 0;
} // namespace host

#define CHECK(expr)                                                              \
    do {                                                                         \
        ++host::g_checks;                                                        \
        if (!(expr)) {                                                           \
            ++host::g_failures;                                                  \
            std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #expr);         \
        }                                                                        \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                    \
    do {                                                                         \
        ++host::g_checks;                                                        \
        double va_ = (double)(a), vb_ = (double)(b);                             \
        if (!(std::fabs(va_ - vb_) <= (eps))) {                                  \
            ++host::g_failures;                                                  \
            std::printf("  FAIL %s:%d  %s=%.6f 与 %s=%.6f 差 %.6f > %.6f\n",      \
                        __FILE__, __LINE__, #a, va_, #b, vb_,                    \
                        std::fabs(va_ - vb_), (double)(eps));                    \
        }                                                                        \
    } while (0)

#define CHECK_STR(a, b)                                                          \
    do {                                                                         \
        ++host::g_checks;                                                        \
        if (std::strcmp((a), (b)) != 0) {                                        \
            ++host::g_failures;                                                  \
            std::printf("  FAIL %s:%d  \"%s\" != \"%s\"\n", __FILE__, __LINE__,   \
                        (a), (b));                                               \
        }                                                                        \
    } while (0)
