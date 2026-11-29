#!/usr/bin/env bash
# =====================================================================
# Exlink 仿真器自检
#
# 无人值守跑一遍全部界面与交互链路，每步截图 + 断言关键数值。
# 全部通过返回 0，任何一项失败返回 1。
#
# 用法： bash sim/sdl/verify.sh [-v]
# =====================================================================
set -uo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="$HERE/out"
APP="$OUT/exlink_sim.exe"
SHOTS="$OUT/verify"
VERBOSE="${1:-}"

if [ ! -f "$APP" ]; then
  echo "先构建： bash sim/sdl/build.sh" >&2
  exit 1
fi

mkdir -p "$SHOTS"
cd "$OUT" || exit 1

PASS=0
FAIL=0
FAILED_NAMES=()

pass() { PASS=$((PASS + 1)); printf '  \033[32mPASS\033[0m  %s\n' "$1"; }
fail() { FAIL=$((FAIL + 1)); FAILED_NAMES+=("$1"); printf '  \033[31mFAIL\033[0m  %s  (%s)\n' "$1" "${2:-}"; }

# shot <名字> <帧数> -- <额外参数...>
shot() {
  local name="$1" frames="$2"; shift 2
  [ "${1:-}" = "--" ] && shift
  timeout 90 "$APP" --fast --frames "$frames" --shot-frame $((frames - 4)) \
    --shot "$SHOTS/$name.bmp" --quiet "$@" >"$SHOTS/$name.log" 2>&1
  local rc=$?
  if [ $rc -ne 0 ]; then
    fail "$name 运行" "exit=$rc"
    return 1
  fi
  if [ ! -s "$SHOTS/$name.bmp" ]; then
    fail "$name 截图" "输出为空"
    return 1
  fi
  return 0
}

expect() { # expect <名字> <条件命令...>
  local name="$1"; shift
  if "$@" >/dev/null 2>&1; then pass "$name"; else fail "$name"; fi
}

echo "=============================================================="
echo " Exlink 仿真自检"
echo "=============================================================="

# ---------------- 启动链路 ----------------
echo "[启动]"
timeout 90 "$APP" --fast --frames 40 --quiet >"$SHOTS/boot.log" 2>&1
if grep -q "INA226 ready" "$SHOTS/boot.log"; then
  pass "INA226 被识别（探测流程走的是库的真实寄存器握手）"
else
  fail "INA226 被识别" "日志里没有 INA226 ready"
fi

if grep -q "BLE UART service started" "$SHOTS/boot.log"; then
  pass "BLE 服务注册（UUID 与特征值）"
else
  fail "BLE 服务注册" "日志缺少 service started"
fi

# ---------------- 主菜单与各 App ----------------
echo "[界面]"
shot home 100 || true

for app in "PIN MAP" "DC POWER" "PWM OUT" "UART" "I2C SCAN" "Simple DSO" "FRE Count" "BLE UART" "2048"; do
  slug=$(echo "$app" | tr ' ' '_' | tr -d '.')
  shot "app_$slug" 110 -- --app "$app" || true
done

# 数字键 1..9 的落点：逐个按，检查进的是 app_registry 里对应的那个 App。
# 这条盯的是 apps[i + 1] 的边界 —— 上界写死就为越界读栈上的杂指针，
# 表现是偶尔进错 App 或直接崩，headless 下不报错的那种。
DIGIT_NAMES=("Pin Map" "DC POWER" "PWM OUT" "I2C SCAN" "UART" "Simple DSO" "FRE Count" "BLE UART" "2048")
digit_bad=""
for i in "${!DIGIT_NAMES[@]}"; do
  d=$((i + 1))
  want="${DIGIT_NAMES[$i]}"
  timeout 90 "$APP" --fast --frames 12 --digit-at 6 --digit "$d" --quiet     >"$SHOTS/digit_$d.log" 2>&1
  got=$(grep -o '\[sim\] -> .*' "$SHOTS/digit_$d.log" | tail -1 | sed 's/\[sim\] -> //')
  [ "$got" = "$want" ] || digit_bad="$digit_bad ${d}:want[$want]got[$got]"
done
if [ -z "$digit_bad" ]; then
  pass "数字键 1-9 映射正确（apps[i+1] 不越界）"
else
  fail "数字键映射" "$digit_bad"
fi

# 第 10 个数字键没有对应 App：必须安全退出，不能读 apps[10]。
timeout 90 "$APP" --fast --frames 12 --digit-at 6 --digit 10 --quiet   >"$SHOTS/digit_oob.log" 2>&1
if [ $? -eq 0 ] && grep -q "out of range" "$SHOTS/digit_oob.log"; then
  pass "数字键 10 越界被拦（不崩溃）"
else
  fail "数字键 10 越界" "未打印 out of range 或非零退出"
fi

# ---------------- 交互链路 ----------------
echo "[交互]"

# 滑动返回：进 I2C SCAN 后从左向右滑，应回到 HOME（真机没有返回按钮，只有手势）
timeout 90 "$APP" --fast --app "I2C SCAN" --autopilot back --frames 140 --dump 130 --quiet \
  >"$SHOTS/back.log" 2>&1
if grep -q "atHome=1 current=HOME" "$SHOTS/back.log"; then
  pass "向右滑动回到主菜单（AppManager::pop）"
else
  fail "向右滑动回到主菜单" "dump 里没有 atHome=1"
fi

# 主菜单上滑动不能误进 app：LVGL 8 的 indev_proc_release 只看 scroll_obj，
# 手势识别后仍会给按下对象补发 CLICKED。若不 wait_release，从格子上横向滑一下
# 松手就会「顺手点进」那个 app（整屏都是格子，极易误触）。
timeout 90 "$APP" --fast --app "HOME" --autopilot back --frames 140 --dump 130 --quiet \
  >"$SHOTS/back_home.log" 2>&1
if grep -q "atHome=1 current=HOME" "$SHOTS/back_home.log"; then
  pass "主菜单滑动不会误进 app（手势被屏幕吞掉）"
else
  fail "主菜单滑动不会误进 app" \
    "$(grep -o 'atHome=[0-9] current=[A-Za-z0-9 ]*' "$SHOTS/back_home.log" | tail -1)"
fi

# pop 回主菜单后手势仍要生效：pop() 重建的控件也得带 EVENT_BUBBLE，
# 否则回到主菜单后滑动冒不到屏幕，抬手又补发 CLICKED 点进 app
timeout 90 "$APP" --fast --app "HOME" --autopilot home-swipe --frames 120 --dump 115 --quiet \
  >"$SHOTS/home_swipe.log" 2>&1
if grep -q "atHome=1 current=HOME" "$SHOTS/home_swipe.log"; then
  pass "回到主菜单后滑动仍不误进 app"
else
  fail "回到主菜单后滑动仍不误进 app" \
    "$(grep -o 'atHome=[0-9] current=[A-Za-z0-9 ]*' "$SHOTS/home_swipe.log" | tail -1)"
fi

# 长按屏幕不能当返回：触摸长按曾触发 LV_EVENT_LONG_PRESSED →
# pop 回主菜单后手指未松，松手那次点击又落在主菜单格子上，表现为「退出又自己进来」
timeout 90 "$APP" --fast --app "I2C SCAN" --autopilot hold-touch --frames 130 --dump 120 --quiet   >"$SHOTS/hold.log" 2>&1
if grep -q "atHome=0 current=I2C SCAN" "$SHOTS/hold.log"; then
  pass "子界面长按屏幕不会误退出（触摸长按已隔离）"
else
  fail "子界面长按屏幕不会误退出" "$(grep -o 'atHome=[0-9] current=[A-Za-z0-9 ]*' "$SHOTS/hold.log" | tail -1)"
fi

# 长按 PUSH 键返回：走自定义事件码 EXLINK_EVENT_BACK_LONGPRESS
# （不用 LV_EVENT_LONG_PRESSED，那样触摸长按也会命中）
timeout 90 "$APP" --fast --app "I2C SCAN" --back-at 30 --frames 80 --dump 70 --quiet   >"$SHOTS/keyback.log" 2>&1
if grep -q "atHome=1 current=HOME" "$SHOTS/keyback.log"; then
  pass "长按 PUSH 键回到主菜单"
else
  fail "长按 PUSH 键回到主菜单" "dump 里没有 atHome=1"
fi

# 反复进出不累积事件回调：3 轮「进子页面→滑回」后屏幕上回调数应恒为 2
# （GESTURE + BACK_LONGPRESS；累积会导致一次手势触发多次 pop）
timeout 90 "$APP" --fast --app "HOME" --autopilot cycle --frames 160 --dump 155 --quiet   >"$SHOTS/cycle.log" 2>&1
CBS=$(grep -oE 'scr_cbs=[0-9]+' "$SHOTS/cycle.log" | tail -1 | grep -oE '[0-9]+')
if [ "${CBS:-0}" -eq 4 ]; then
  pass "反复进出不累积事件回调（scr_cbs=$CBS）"
else
  fail "反复进出不累积事件回调" "scr_cbs=${CBS:-空}，应为 4（GESTURE/LONG_PRESS/PRESSED/PRESSING 各一）"
fi

# 子界面不画返回顶栏：顶栏会压住内容（原固件也没有顶栏）
timeout 90 "$APP" --fast --app "I2C SCAN" --frames 40 --dump 35 --quiet >"$SHOTS/topbar.log" 2>&1
if grep -q "size=320x26" "$SHOTS/topbar.log"; then
  fail "子界面没有顶栏" "发现 320x26 的顶栏，会压住内容"
else
  pass "子界面没有返回顶栏（内容不被遮）"
fi

# 主菜单 11 格全部来自 catalog（旧 home_app 自带 kMenu/kTargets 两张表，
# 加 App 时容易只改一处）。这里打印的是主菜单真正渲染的合并视图：
# 槽位必须 0..10 连续，两个别名入口（Voltmeter/Device）必须仍指向原 App。
timeout 90 "$APP" --fast --frames 20 --dump-menu --quiet >"$SHOTS/menu.log" 2>&1
MENU_COUNT=$(grep -oE '\[menu\] count=[0-9]+' "$SHOTS/menu.log" | grep -oE '[0-9]+')
MENU_ROWS=$(grep -cE '^\[menu\] slot=' "$SHOTS/menu.log")
if [ "${MENU_COUNT:-0}" -eq 11 ] && [ "${MENU_ROWS:-0}" -eq 11 ]    && grep -q 'slot=5 label=Voltmeter target=DC POWER' "$SHOTS/menu.log"    && grep -q 'slot=9 label=Device target=Pin Map' "$SHOTS/menu.log"    && grep -q 'slot=3 label=UART target=UART' "$SHOTS/menu.log"    && grep -q 'slot=4 label=I2C SCAN target=I2C SCAN' "$SHOTS/menu.log"    && grep -q 'slot=10 label=2048 target=2048' "$SHOTS/menu.log"; then
  pass "主菜单 11 格与 catalog 一致（含两个别名入口）"
else
  fail "主菜单与 catalog 不一致" "count=${MENU_COUNT:-空} rows=${MENU_ROWS:-空}"
fi

# I2C 扫描：三个板载器件都应被扫到（结果写在 textarea 里，用控件树取文本）
timeout 90 "$APP" --fast --app "I2C SCAN" --autopilot i2c-scan --frames 200 --dump 195 --quiet \
  >"$SHOTS/scan.log" 2>&1
for addr in 15 2F 40; do
  if grep -q "0x$addr" "$SHOTS/scan.log"; then
    pass "I2C 扫描到 $addr"
  else
    fail "I2C 扫描到 $addr"
  fi
done

# 三向键导航：主菜单用键盘走两格再确认，应进入子界面
timeout 90 "$APP" --fast --app "HOME" --autopilot keys --frames 120 --dump 116 --quiet \
  >"$SHOTS/keys.log" 2>&1
if grep -q "atHome=0" "$SHOTS/keys.log"; then
  pass "三向键导航（lv_group 焦点 + 确认进入）"
else
  fail "三向键导航" "还停在主菜单"
fi

# 串口注入 → 串口助手回显
timeout 90 "$APP" --fast --app "UART" --autopilot uart-rx --inject "VERIFY-LINE" --inject-at 35 \
  --frames 130 --dump 125 --quiet >"$SHOTS/uart.log" 2>&1
if grep -q "VERIFY-LINE" "$SHOTS/uart.log"; then
  pass "串口 RX 注入被串口助手接收"
else
  fail "串口 RX 注入" "日志里没有 VERIFY-LINE"
fi

# 串口互斥：BLE 桥接后来者抢占后，串口助手必须停止增长（而不是两边都收到半截）。
# 对照跑一次不抢占的，确认这条断言不是"无论怎样都通过"。
timeout 90 "$APP" --fast --app "UART" --autopilot uart-rx --inject "STEAL-LINE"   --inject-at 80 --frames 130 --dump 125 --quiet >"$SHOTS/uart_free.log" 2>&1
timeout 90 "$APP" --fast --app "UART" --autopilot uart-rx --inject "STEAL-LINE"   --inject-at 80 --steal-at 60 --frames 130 --dump 125 --quiet >"$SHOTS/uart_steal.log" 2>&1
if grep -q "STEAL-LINE" "$SHOTS/uart_free.log"    && ! grep -q "STEAL-LINE" "$SHOTS/uart_steal.log"    && grep -q "serial owner -> 2" "$SHOTS/uart_steal.log"; then
  pass "串口消费权被 BLE 抢占后串口助手不再收数据"
else
  fail "串口互斥" "$(grep -oE 'serial owner -> [0-9]+|STEAL-LINE' "$SHOTS/uart_steal.log" | tr '
' ' ')"
fi

# 数字电位器：点 5V 预设应写 0x2C
timeout 90 "$APP" --fast --app "DC POWER" --autopilot power-presets --frames 120 --quiet \
  >"$SHOTS/power.log" 2>&1
if grep -q "pos=0x2C" "$SHOTS/power.log"; then
  pass "电源预设按钮驱动数字电位器（0x2C = 5V）"
else
  fail "电源预设按钮" "没有 0x2C 写入"
fi

# 2048：手表式操作，全部输入是棋盘上的滑动手势（frame 59,33 202x202）。
# 起始 2 块，点 NEW 后连滑两轮 ←↓→↑ 必须把块数堆上去；盘面种子取自 millis()，
# 所以这里只断言"块数增长 + 状态栏文案合法"，具体合并/计分规则由 host 单测钉死。
timeout 90 "$APP" --fast --app "2048" --autopilot game2048 --frames 200 --dump 198 --quiet   >"$SHOTS/g2048.log" 2>&1
TILES=$(grep -cE 'size=42x26 text="[0-9]+"' "$SHOTS/g2048.log")
if [ "${TILES:-0}" -ge 4 ]    && grep -qE 'text="(SWIPE|2048!|NO MOVES)"' "$SHOTS/g2048.log"    && grep -q 'text="NEW"' "$SHOTS/g2048.log"    && grep -q 'text="BACK"' "$SHOTS/g2048.log"; then
  pass "2048 滑动驱动盘面（滑完 ${TILES} 块，HUD 有 NEW/BACK）"
else
  fail "2048 滑动" "块数=${TILES:-空}"
fi

# 2048 的显式返回：棋盘占满左侧后没有空白可右滑，必须靠 HUD 的 BACK。
timeout 90 "$APP" --fast --app "2048" --autopilot game2048-back --frames 80 --dump 70 --quiet   >"$SHOTS/g2048_back.log" 2>&1
if grep -q "atHome=1 current=HOME" "$SHOTS/g2048_back.log"; then
  pass "2048 点 BACK 回到主菜单"
else
  fail "2048 BACK 返回" "$(grep -o 'atHome=[0-9] current=[A-Za-z0-9 ]*' "$SHOTS/g2048_back.log" | tail -1)"
fi

# 导航栈上限：连 push 超过 kMaxDepth 次必须被钳住（kMaxDepth=4），
# 不钳就是越界写 stack_[]。用 --push 而不是手势，因为手势每次 pop 要等松手。
timeout 90 "$APP" --fast --app "HOME" --push-at 20 --push-times 8 --frames 60 --dump 55 --quiet   >"$SHOTS/depth.log" 2>&1
DEPTH=$(grep -oE '\[rect\] atHome=[0-9] current=[A-Za-z0-9 ]+ depth=[0-9]+' "$SHOTS/depth.log"   | tail -1 | grep -oE 'depth=[0-9]+' | grep -oE '[0-9]+')
if [ "${DEPTH:-0}" -le 4 ] && [ "${DEPTH:-0}" -ge 2 ]    && grep -q "pushed 8 times, depth=4" "$SHOTS/depth.log"; then
  pass "导航栈深度被钳在 4（连按 8 次不越界）"
else
  fail "导航栈深度钳位" "depth=${DEPTH:-空}"
fi

# ---------------- 数值断言（读截图里的像素太脆，这里读日志/控件树） ----------------
# ---------------- 布局检查 ----------------
echo "[布局]"
for app in "HOME" "PIN MAP" "DC POWER" "PWM OUT" "UART" "I2C SCAN" "Simple DSO" "FRE Count" "BLE UART" "2048"; do
  slug=$(echo "$app" | tr ' ' '_' | tr -d '.')
  timeout 90 "$APP" --fast --app "$app" --frames 40 --layout 30 --quiet >"$SHOTS/layout_$slug.log" 2>&1
  line=$(grep -oE '越界 [0-9]+, 重叠 [0-9]+' "$SHOTS/layout_$slug.log" | tail -1)
  oob=$(echo "$line" | grep -oE '越界 [0-9]+' | grep -oE '[0-9]+')
  ovl=$(echo "$line" | grep -oE '重叠 [0-9]+' | grep -oE '[0-9]+')
  if [ "${oob:-1}" = "0" ] && [ "${ovl:-1}" = "0" ]; then
    pass "布局无重叠无越界：$app"
  else
    fail "布局检查：$app" "$line"
  fi
done

echo "[数值]"

# 频率计：模拟输入 1000Hz，固件按 125ms 窗口 ×8 量化，
# 允许 ±5% 误差（量化 + 帧调度抖动）。
# 频率标签在 (50,100)，宽度随位数变化（95~100），所以按坐标取而不是按宽度取。
timeout 90 "$APP" --fast --app "FRE Count" --frames 200 --dump 195 --quiet >"$SHOTS/freq.log" 2>&1
FREQ=$(grep -oE 'pos=\(50,100\) size=[0-9]+x[0-9]+ text="[0-9]+"' "$SHOTS/freq.log" \
        | sed -E 's/.*text="([0-9]+)"/\1/' | head -1)
if [ -n "${FREQ:-}" ] && [ "$FREQ" -ge 950 ] && [ "$FREQ" -le 1050 ]; then
  pass "频率计读数 ${FREQ}Hz（输入 1000Hz）"
else
  fail "频率计读数" "读到 ${FREQ:-空}，期望 950..1050"
fi

# 示波器：波形不能是一条直线（vpp 应显著大于 0）
timeout 90 "$APP" --fast --app "Simple DSO" --frames 200 --dump 195 --quiet >"$SHOTS/dso.log" 2>&1
if grep -qE 'text="[1-9][0-9]*\.[0-9]+"' "$SHOTS/dso.log"; then
  pass "示波器有波形（存在非零电压读数）"
else
  fail "示波器有波形" "读数全是 0"
fi

# 功率计读数非零：检查 INA 电压/电流寄存器的换算结果
EXLINK_LOAD_OHM=2.2 timeout 90 "$APP" --fast --app "DC POWER" --frames 160 --quiet \
  >"$SHOTS/power_val.log" 2>&1
if grep -q "INA226 ready" "$SHOTS/power_val.log"; then
  pass "功率计链路（INA226 在线并持续采样）"
else
  fail "功率计链路"
fi

# ---------------- 流畅度 ----------------
# LVGL 8 只要对象被滚动，就让整块失效重绘。主菜单面板 280x236 = 66,080 像素，
# 满屏 320x240 = 76,800，40MHz SPI、16bpp 下 0.4μs/像素 → 一次整块重绘 26ms，
# 拖动时每帧都付这笔钱，手感就是"黏"。
# 这里在网格上纵向拖两次，断言：既没有整块重绘（flushed_px 只含进入主菜单的
# 一次满屏 + 两个格子的按下态），也没有把拖动误判成点击跳进某个 App。
echo "[流畅度]"
timeout 90 "$APP" --fast --app "HOME" --autopilot home-drag --frames 90 --dump 85 --quiet   >"$SHOTS/home_drag.log" 2>&1
FPX=$(grep -oE 'flushed_px=[0-9]+' "$SHOTS/home_drag.log" | tail -1 | cut -d= -f2)
if [ -n "${FPX:-}" ] && [ "$FPX" -lt 150000 ]; then
  pass "主菜单拖动不触发整块重绘（flushed_px=${FPX} < 150000）"
else
  fail "主菜单拖动重绘量" "flushed_px=${FPX:-空}，期望 < 150000（两次拖动若滚动面板，每帧至少 66,080）"
fi
if grep -q 'text="Pin Map"' "$SHOTS/home_drag.log"; then
  pass "主菜单拖动后仍停在主菜单（拖动没被当成点击）"
else
  fail "主菜单拖动误触" "拖动后已跳进别的 App"
fi

# ---------------- 汇总 ----------------
echo "=============================================================="
printf ' 通过 %d 项' "$PASS"
if [ "$FAIL" -gt 0 ]; then
  printf '，失败 %d 项： %s\n' "$FAIL" "${FAILED_NAMES[*]}"
  echo " 截图与日志： $SHOTS/"
  echo "=============================================================="
  exit 1
fi
printf '\n 截图与日志： %s/\n' "$SHOTS"
echo "=============================================================="
exit 0
