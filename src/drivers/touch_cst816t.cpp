#include "drivers/touch_cst816t.h"

#include <CST816T.h>

#include "hal/pins.h"
#include "hal/log.h"

namespace drivers {
namespace touch_cst816t {
namespace {

CST816T g_touch(hal::pins::TOUCH_SDA, hal::pins::TOUCH_SCL,
                hal::pins::TOUCH_RST, hal::pins::TOUCH_INT);

/* 屏幕逻辑宽度，用于 Y 轴翻转。与 hal::display 的 SCREEN_H 同值；
 * 这里不 include hal/display.h 是为了不让驱动反向依赖 HAL 层（R3）。 */
constexpr int kScreenH = 240;

} // namespace

bool init() {
    g_touch.begin();
    hal::log::info("TOUCH", "cst816t begin");
    return true;
}

Point read() {
    TouchInfos tp = g_touch.GetTouchInfo();
    Point p;
    if (!tp.touching) return p;   // pressed 默认 false

    p.pressed = true;
    /* CST816T 原始坐标系是原生竖屏 240(x) × 320(y)，屏幕 rotation=1 后为横屏 320×240。
     * 实测校准（点四角 + 中心得到）：
     *   左上 (226,23)  右上 (224,275)
     *   左下 (4,40)    右下 (18,278)   中心 (117,129)
     * 结论：屏 X ← 原始 Y（正向），屏 Y ← 原始 X（反向）。
     * 这组数字是校准依据，改坐标变换前先照着复测一遍。 */
    p.x = tp.y;
    p.y = kScreenH - tp.x;
    return p;
}

} // namespace touch_cst816t
} // namespace drivers
