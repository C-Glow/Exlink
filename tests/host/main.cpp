/**
 * @file main.cpp
 * @brief host 单测入口：只链接 src/domain 下的纯逻辑源文件，不依赖 Arduino / LVGL / SDL。
 *
 * 用例运行于开发机（bash tests/host/run.sh），覆盖换算系数、电荷累计、
 * 环形缓冲与菜单坐标等纯逻辑规则。
 */
#include <cstdio>

void test_units();
void test_ina_convert();
void test_freq_measure();
void test_fmt();
void test_spsc_ring();
void test_menu_model();
void test_every();
void test_game2048();
void test_settings();
void test_ota_protocol();
void test_ota_boot_guard();

namespace host {
extern int g_failures;
extern int g_checks;
} // namespace host

int main() {
    struct Case {
        const char* name;
        void (*fn)();
    } cases[] = {
        {"units", &test_units},
        {"ina_convert", &test_ina_convert},
        {"freq_measure", &test_freq_measure},
        {"fmt", &test_fmt},
        {"spsc_ring", &test_spsc_ring},
        {"menu_model", &test_menu_model},
        {"every", &test_every},
        {"game2048", &test_game2048},
        {"settings", &test_settings},
        {"ota_protocol", &test_ota_protocol},
        {"ota_boot_guard", &test_ota_boot_guard},
    };

    for (const Case& c : cases) {
        const int before = host::g_failures;
        c.fn();
        std::printf("[%s] %s\n", host::g_failures == before ? "PASS" : "FAIL", c.name);
    }

    std::printf("\n%d checks, %d failures\n", host::g_checks, host::g_failures);
    return host::g_failures == 0 ? 0 : 1;
}
