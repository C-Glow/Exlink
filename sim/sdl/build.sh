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
echo "[2/4] 编译工程源码（自动发现 src/**）..."
# 自动发现：新增/搬动源文件不再需要改这个脚本。
# sort 让编译顺序稳定，否则 find 的输出顺序随文件系统变化，diff 与增量构建不可复现。
# 三个文件在仿真里由替身接管，必须排除，否则会与 shim 重复定义符号：
#   src/main.cpp         -> sim/sdl/sim_main.cpp（同序启动流程 + 命令行/自动驾驶）
#   src/hal/display.cpp  -> sim/sdl/shim/hal_display_sdl.cpp（SDL3 窗口/触摸）
#   src/hal/perf.cpp     -> 无对应替身：仿真器自带计时（hal_display_sdl.cpp:149）
#   panel_st7789.cpp / touch_cst816t.cpp -> 面板与触摸芯片在 PC 上不存在，
#                        由 hal_display_sdl.cpp 整层替身接管，连编译都不该进来
# 排除项按后缀匹配文件名，目录搬动不影响。新增替身时在这里登记。
SIM_REPLACED=(main.cpp display.cpp perf.cpp panel_st7789.cpp touch_cst816t.cpp)

SRC_LIST=()
while IFS= read -r -d '' f; do
  base="${f##*/}"
  skip=0
  for ex in "${SIM_REPLACED[@]}"; do
    if [ "$base" = "$ex" ]; then skip=1; break; fi
  done
  [ "$skip" = 0 ] && SRC_LIST+=("$f")
done < <(
  find "$ROOT/src" -type f \( -name '*.cpp' -o -name '*.c' \) -print0 | sort -z
)
# 第三方库不参与目录发现：它不是工程 src/，也不保证其全部源文件都可独立编译
SRC_LIST+=("$ROOT/lib/INA-master/src/INA.cpp")
for s in "${SRC_LIST[@]}"; do
  compile_one "$s" "${CXXFLAGS[@]}"
done

# ---------------- [3/4] 仿真层 ----------------
echo "[3/4] 编译仿真层（硬件替身 + SDL 显示后端 + 入口）..."
SHIM_LIST=()
while IFS= read -r -d '' f; do SHIM_LIST+=("$f"); done < <(
  find "$HERE/shim" "$HERE/sim_main.cpp" -maxdepth 2 -type f \( -name '*.cpp' -o -name '*.c' \) -print0 | sort -z
)
for s in "${SHIM_LIST[@]}"; do
  compile_one "$s" "${CXXFLAGS[@]}"
done

# ---------------- [4/4] 链接 ----------------
echo "[4/4] 链接..."
find "$OBJ" -name '*.o' -print0 > "$OUT/objs.txt"
# 工程路径含空格且对象文件多，Windows 命令行长度有限：用响应文件逐个引用。
LINK_RSP="$OUT/link.rsp"
: > "$LINK_RSP"
while IFS= read -r -d '' obj; do
  printf '"%s"\n' "$(cygpath -m "$obj")" >> "$LINK_RSP"
done < "$OUT/objs.txt"
printf '"%s"\n' -o "$(cygpath -m "$OUT/exlink_sim.exe")" -L"$SDL_ROOT_W/lib" -lSDL3 -static-libgcc -static-libstdc++ >> "$LINK_RSP"
"$CXX" @"$LINK_RSP"

# 运行时需要 SDL3.dll 与 exe 同目录
if [ -f "$SDL_ROOT_W/bin/SDL3.dll" ]; then
  cp -f "$SDL_ROOT_W/bin/SDL3.dll" "$OUT/"
fi

echo "=============================================================="
ls -lh "$OUT/exlink_sim.exe"
echo "构建完成。运行： bash sim/sdl/run.sh"
