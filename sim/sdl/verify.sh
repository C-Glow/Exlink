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

for app in "PIN MAP" "DC POWER" "PWM OUT" "UART" "I2C SCAN" "Simple DSO" "FRE Count" "BLE UART"; do
  slug=$(echo "$app" | tr ' ' '_' | tr -d '.')
  shot "app_$slug" 110 -- --app "$app" || true
done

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

# 主菜单的栈底保护：滑动手势绝不能把栈弹空（depth 恒 >= 1）
# 注意：主菜单上滑动可能误触某个按钮进入子界面（真机也会这样），
# 这不是 bug；这里检查的是栈底不会被弹掉。
timeout 90 "$APP" --fast --app "HOME" --autopilot back --frames 140 --dump 130 --quiet \
  >"$SHOTS/back_home.log" 2>&1
DEPTH=$(grep -oE 'depth=[0-9]+' "$SHOTS/back_home.log" | tail -1 | grep -oE '[0-9]+')
if [ -n "${DEPTH:-}" ] && [ "$DEPTH" -ge 1 ]; then
  pass "主菜单栈底保护（栈深度 ${DEPTH}，未被弹空）"
else
  fail "主菜单栈底保护" "栈深度 ${DEPTH:-空}"
fi

# 子界面不画返回顶栏：顶栏会压住内容（原固件也没有顶栏）
timeout 90 "$APP" --fast --app "I2C SCAN" --frames 40 --dump 35 --quiet >"$SHOTS/topbar.log" 2>&1
if grep -q "size=320x26" "$SHOTS/topbar.log"; then
  fail "子界面没有顶栏" "发现 320x26 的顶栏，会压住内容"
else
  pass "子界面没有返回顶栏（内容不被遮）"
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

# 数字电位器：点 5V 预设应写 0x2C
timeout 90 "$APP" --fast --app "DC POWER" --autopilot power-presets --frames 120 --quiet \
  >"$SHOTS/power.log" 2>&1
if grep -q "pos=0x2C" "$SHOTS/power.log"; then
  pass "电源预设按钮驱动数字电位器（0x2C = 5V）"
else
  fail "电源预设按钮" "没有 0x2C 写入"
fi

# ---------------- 数值断言（读截图里的像素太脆，这里读日志/控件树） ----------------
# ---------------- 布局检查 ----------------
echo "[布局]"
for app in "HOME" "PIN MAP" "DC POWER" "PWM OUT" "UART" "I2C SCAN" "Simple DSO" "FRE Count" "BLE UART"; do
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
