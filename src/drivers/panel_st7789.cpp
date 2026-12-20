#include "drivers/panel_st7789.h"

#include <Arduino.h>
#include <driver/spi_common.h>
#include <esp_err.h>
#include <esp_lcd_io_spi.h>
#include <esp_lcd_panel_dev.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_st7789.h>

#include "hal/log.h"

namespace drivers {
namespace panel_st7789 {
namespace {

constexpr int kSpiHost = SPI2_HOST;
constexpr int kMosi = 8;
constexpr int kSclk = 9;
constexpr int kDc = 14;
constexpr int kRst = 10;
constexpr int kBacklight = 48;
constexpr int kSpiHz = 80 * 1000 * 1000;
constexpr int kMaxTransferBytes = kWidth * 40 * 2;

esp_lcd_panel_io_handle_t g_io = nullptr;
esp_lcd_panel_handle_t g_panel = nullptr;
void (*g_done)(void*) = nullptr;
void* g_done_ctx = nullptr;

bool on_color_done(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*, void*) {
    if (g_done) g_done(g_done_ctx);
    return false;
}

} // namespace

void init() {
    spi_bus_config_t bus_cfg = {};
    bus_cfg.mosi_io_num = kMosi;
    bus_cfg.miso_io_num = -1;
    bus_cfg.sclk_io_num = kSclk;
    bus_cfg.quadwp_io_num = -1;
    bus_cfg.quadhd_io_num = -1;
    bus_cfg.max_transfer_sz = kMaxTransferBytes + 64;
    ESP_ERROR_CHECK(spi_bus_initialize((spi_host_device_t)kSpiHost, &bus_cfg, SPI_DMA_CH_AUTO));

    esp_lcd_panel_io_spi_config_t io_cfg = {};
    io_cfg.cs_gpio_num = -1;   // 面板 CS 直接接地
    io_cfg.dc_gpio_num = kDc;
    io_cfg.spi_mode = 3;   // ST7789 需 SPI mode 3（原 TFT_eSPI 同配置）
    io_cfg.pclk_hz = kSpiHz;
    io_cfg.trans_queue_depth = 2;
    io_cfg.on_color_trans_done = on_color_done;
    io_cfg.lcd_cmd_bits = 8;
    io_cfg.lcd_param_bits = 8;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)kSpiHost, &io_cfg, &g_io));

    // 背光在面板初始化期间保持关闭，避免上电花屏。
    pinMode(kBacklight, OUTPUT);
    digitalWrite(kBacklight, LOW);

    esp_lcd_panel_dev_config_t panel_cfg = {};
    panel_cfg.reset_gpio_num = kRst;
    panel_cfg.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR;
    panel_cfg.bits_per_pixel = 16;
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(g_io, &panel_cfg, &g_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(g_panel));
    delay(120);
    ESP_ERROR_CHECK(esp_lcd_panel_init(g_panel));
    delay(120);
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(g_panel, true));
    // 横屏 rotation 1：MX | MV | BGR，即 MADCTL=0x68。
    ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(g_panel, true));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(g_panel, true, false));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(g_panel, true));
    delay(120);
    digitalWrite(kBacklight, HIGH);
    hal::log::info("LCD", "st7789 ready");
}

void set_transfer_done(void (*cb)(void*), void* ctx) {
    g_done = cb;
    g_done_ctx = ctx;
}

bool push_area(int x, int y, int w, int h, void* pixels, bool swap_bytes) {
    if (!g_panel || !pixels || w <= 0 || h <= 0) return false;
    if (swap_bytes) {
        uint16_t* p = static_cast<uint16_t*>(pixels);
        const uint32_t n = static_cast<uint32_t>(w) * static_cast<uint32_t>(h);
        for (uint32_t i = 0; i < n; ++i) {
            const uint16_t v = p[i];
            p[i] = static_cast<uint16_t>((v << 8) | (v >> 8));
        }
    }
    esp_err_t err = esp_lcd_panel_draw_bitmap(g_panel, x, y, x + w, y + h, pixels);
    if (err != ESP_OK) {
        static bool reported = false;
        if (!reported) {
            reported = true;
            hal::log::warn("LCD", "push_area failed err=0x%x", static_cast<unsigned>(err));
        }
        return false;
    }
    return true;
}

} // namespace panel_st7789
} // namespace drivers
