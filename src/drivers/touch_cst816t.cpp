#include "drivers/touch_cst816t.h"

#include <CST816T.h>

#include "hal/pins.h"
#include "hal/log.h"

namespace drivers {
namespace touch_cst816t {
namespace {

CST816T g_touch(hal::pins::TOUCH_SDA, hal::pins::TOUCH_SCL,
                hal::pins::TOUCH_RST, hal::pins::TOUCH_INT);

// 逻辑屏高，用于 Y 轴翻转；不包含 hal/display.h 以保持分层方向。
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
    if (!tp.touching) return p;   // pressed 默认为 false

    p.pressed = true;
    // 原始坐标为竖屏 240×320，rotation=1 后为横屏 320×240。
    // 四角实测标定：屏 X = 原始 Y，屏 Y = 屏高 - 原始 X；修改变换前需重新标定。
    p.x = tp.y;
    p.y = kScreenH - tp.x;
    return p;
}

} // namespace touch_cst816t
} // namespace drivers
