#!/usr/bin/env bash
# =====================================================================
# Exlink PC 仿真器（SDL3 后端）运行脚本
#
# 用法：
#   bash sim/sdl/run.sh                     # 正常开窗口
#   bash sim/sdl/run.sh --app "DC POWER"    # 直接进某个界面
#   bash sim/sdl/run.sh --frames 120 --shot sim/sdl/out/home.bmp
#                                           # 跑 120 帧后截图退出（CI / 出图）
#
# 窗口里的操作：
#   鼠标左键       = 触摸（点按钮、拖列表）
#   ← / →          = 三向键的左右（列表焦点）
#   空格 / 回车     = 三向键的按下（确认）
#   滚轮           = 快速上下翻列表
#   1..9           = 直接跳到第 N 个 App
#   R              = 回主菜单
#   F1             = 数控电源输出开/关
#   F2             = BLE 连接状态切换
#   F3             = 串口注入一行测试数据
#   F4             = 切换模拟输入波形
#   S              = 截屏到 sim/sdl/out/
#   P              = 打印当前屏幕控件矩形
#   ESC            = 退出
# =====================================================================
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
EXE="$HERE/out/exlink_sim.exe"

if [ ! -f "$EXE" ]; then
  echo "还没构建。先跑： bash sim/sdl/build.sh" >&2
  exit 1
fi

# SDL3.dll 必需与 exe 同目录（build.sh 已复制一份）
if [ ! -f "$HERE/out/SDL3.dll" ]; then
  echo "缺少 $HERE/out/SDL3.dll，请重新运行 build.sh" >&2
  exit 1
fi

mkdir -p "$HERE/out"
cd "$HERE/out"
exec ./exlink_sim.exe "$@"
