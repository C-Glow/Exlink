#!/usr/bin/env bash
# =====================================================================
# Exlink PC 仿真器（SDL3 后端）构建脚本
#
# 做什么：
#   1. 用本机 clang（llvm-mingw）把工程里真实的 LVGL 8.2 全量源码编成 .o
#   2. 编译真实的 App / Service / HAL / UI 源码（不复制、不改写）
#   3. 链接 sim/sdl/shim 里的硬件替身 + sim_main.cpp，产出 exlink_sim.exe
#
# 与固件的对应关系：
#   固件                     仿真
#   src/main.cpp         →  sim/sdl/sim_main.cpp（同序启动流程）
#   src/hal/display.cpp  →  sim/sdl/shim/hal_display_sdl.cpp（SDL3 窗口）
#   TFT_eSPI / CST816T   →  SDL 纹理 + 鼠标
#   ESP32 LEDC/PCNT/BLE  →  sim/sdl/shim 下的模型
#
# 用法：
#   bash sim/sdl/build.sh              # 增量构建
#   bash sim/sdl/build.sh clean        # 清干净重建
#   JOBS=8 bash sim/sdl/build.sh       # 指定并行度
#   EXLINK_SDL=/path/to/SDL3 bash sim/sdl/build.sh
# =====================================================================
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
OUT="$HERE/out"
OBJ="$OUT/obj"

CC="${CC:-clang}"
CXX="${CXX:-clang++}"
JOBS="${JOBS:-$(nproc 2>/dev/null || echo 4)}"

# ---- SDL3 定位（可用 EXLINK_SDL 覆盖）----
SDL_ROOT="${EXLINK_SDL:-}"
if [ -z "$SDL_ROOT" ]; then
  for cand in "/d/PATH/SDL/SDL3-3.2.28/x86_64-w64-mingw32" \
              "/c/SDL3/x86_64-w64-mingw32" \
              "$ROOT/third_party/SDL3"; do
    if [ -f "$cand/include/SDL3/SDL.h" ]; then SDL_ROOT="$cand"; break; fi
  done
fi
if [ -z "$SDL_ROOT" ] || [ ! -f "$SDL_ROOT/include/SDL3/SDL.h" ]; then
  echo "找不到 SDL3。请设置 EXLINK_SDL 指向解压后的 SDL3 mingw 目录（含 include/SDL3 与 lib）。" >&2
  echo "下载： https://github.com/libsdl-org/SDL/releases  （选 SDL3-x.y.z-mingw.tar.gz）" >&2
  exit 1
fi
SDL_ROOT_W="$(cygpath -m "$SDL_ROOT" 2>/dev/null || echo "$SDL_ROOT")"

if [ "${1:-}" = "clean" ]; then
  rm -rf "$OUT"
  echo "已清理 $OUT"
fi

mkdir -p "$OBJ/lvgl" "$OBJ/src" "$OBJ/shim"

# ---- 头文件搜索顺序：仿真替身优先，其次工程源码，最后第三方库 ----
INCS=(
  -I"$HERE/shim"
  -I"$HERE"
  -I"$ROOT/src"
  -I"$ROOT/lib/lvgl"
  -I"$ROOT/lib/INA-master/src"
  -I"$SDL_ROOT_W/include"
)
DEFS=(-DLV_CONF_INCLUDE_SIMPLE)
WARN=(-w)

CFLAGS=(-O2 -g "${WARN[@]}" "${DEFS[@]}" "${INCS[@]}")
CXXFLAGS=(-O2 -g -std=c++17 "${WARN[@]}" "${DEFS[@]}" "${INCS[@]}")

echo "=============================================================="
echo " Exlink 仿真器构建"
echo "  工程根 : $ROOT"
echo "  SDL3   : $SDL_ROOT"
echo "  编译器 : $($CXX --version | head -1)"
echo "  并行度 : $JOBS"
echo "=============================================================="

# 编译一个源文件：目标文件按「相对路径镜像」到 obj/，按时间戳增量。
# C 与 C++ 共用同一组 include/define，只有 -std 与编译器不同，这里自动分流。
compile_one() {
  local src="$1"; shift
  local flags=("$@")
  local rel="${src#"$ROOT"/}"
  local obj="$OBJ/${rel//\//_}.o"
  if [ -f "$obj" ] && [ "$obj" -nt "$src" ] && [ -z "${FORCE:-}" ]; then
    return 0
  fi
  local cc="$CC"
  local final=("${flags[@]}")
  case "$src" in
    *.cpp|*.cc|*.cxx) cc="$CXX" ;;
    *.c)
      cc="$CC"
      # 用 C 编译器时剔除 C++ 专属开关
      final=()
      for f in "${flags[@]}"; do
        case "$f" in
          -std=c++*) ;;
          *) final+=("$f") ;;
        esac
      done
      ;;
  esac
  "$cc" -c "$src" -o "$obj" "${final[@]}" || { echo "FAILED: $src" >&2; return 1; }
}
export -f compile_one
export ROOT OBJ CC CXX

# ---------------- [1/4] LVGL ----------------
echo "[1/4] 编译 LVGL 8.2（$(find "$ROOT/lib/lvgl/src" -name '*.c' | wc -l) 个源文件）..."
find "$ROOT/lib/lvgl/src" -name '*.c' -print0 \
  | xargs -0 -P "$JOBS" -I{} bash -c 'compile_one "$1" "${@:2}"' _ {} "${CFLAGS[@]}"

LVGL_OBJS=$(find "$OBJ" -name 'lib_lvgl_*.o' | wc -l)
echo "      LVGL 目标文件：$LVGL_OBJS"

# ---------------- [2/4] 工程真实源码 ----------------
echo "[2/4] 编译工程源码（App / Service / HAL / UI，均为真实文件）..."
SRC_LIST=(
  "$ROOT/src/main_png.c"
  "$ROOT/src/ui/ui_common.cpp"
  "$ROOT/src/hal/buzzer.cpp"
  "$ROOT/src/hal/adc_stream.cpp"
  "$ROOT/src/app/app_manager.cpp"
  "$ROOT/src/app/apps/home_app.cpp"
  "$ROOT/src/app/apps/pinmap_app.cpp"
  "$ROOT/src/app/apps/power_app.cpp"
  "$ROOT/src/app/apps/tool_apps.cpp"
  "$ROOT/src/app/services/ina_service.cpp"
  "$ROOT/src/app/services/ble_uart_service.cpp"
  # 第三方库（PIO 的 lib/ 目录同样参与构建，这里显式列出）
  "$ROOT/lib/INA-master/src/INA.cpp"
)
for s in "${SRC_LIST[@]}"; do
  compile_one "$s" "${CXXFLAGS[@]}"
done

# ---------------- [3/4] 仿真层 ----------------
echo "[3/4] 编译仿真层（硬件替身 + SDL 显示后端 + 入口）..."
SHIM_LIST=(
  "$HERE/shim/sim_hw.cpp"
  "$HERE/shim/sim_ledc.cpp"
  "$HERE/shim/sim_serial.cpp"
  "$HERE/shim/shim_wire.cpp"
  "$HERE/shim/sim_devices.cpp"
  "$HERE/shim/sim_pcnt.cpp"
  "$HERE/shim/sim_autopilot.cpp"
  "$HERE/shim/layout_check.cpp"
  "$HERE/shim/hal_display_sdl.cpp"
  "$HERE/sim_main.cpp"
)
for s in "${SHIM_LIST[@]}"; do
  compile_one "$s" "${CXXFLAGS[@]}"
done

# ---------------- [4/4] 链接 ----------------
echo "[4/4] 链接..."
find "$OBJ" -name '*.o' -print0 > "$OUT/objs.txt"
# 工程路径含空格，必须用 NUL 分隔逐个传参
( IFS=$'\n'; readarray -d '' OBJS < "$OUT/objs.txt"; exec "$CXX" -o "$OUT/exlink_sim.exe" "${OBJS[@]}" \
    -L"$SDL_ROOT_W/lib" -lSDL3 -static-libgcc -static-libstdc++ )

# 运行时需要 SDL3.dll 与 exe 同目录
if [ -f "$SDL_ROOT_W/bin/SDL3.dll" ]; then
  cp -f "$SDL_ROOT_W/bin/SDL3.dll" "$OUT/"
fi

echo "=============================================================="
ls -lh "$OUT/exlink_sim.exe"
echo "构建完成。运行： bash sim/sdl/run.sh"
