#!/usr/bin/env bash
# =====================================================================
# host 单测：只编 src/domain/**，不链 Arduino / LVGL / SDL
#
# domain 层按契约（R2）不依赖任何平台头，所以可以直接用开发机编译器跑，
# 不需要仿真器、不需要板子。这些用例比 sim/sdl/verify.sh 快两个数量级，
# 适合改一行 domain 代码就立刻验一次。
#
# 用法： bash tests/host/run.sh [-v]
# =====================================================================
set -uo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
OUT="$ROOT/tests/host/out"
BIN="$OUT/host_tests.exe"
VERBOSE="${1:-}"

CXX_BIN="${CXX:-clang++}"
if ! command -v "$CXX_BIN" >/dev/null 2>&1; then
  echo "找不到编译器：$CXX_BIN（用 CXX 环境变量指定）" >&2
  exit 1
fi

mkdir -p "$OUT" || exit 1

# 自动发现：新增 domain 源文件或测试用例都不必改这个脚本。
# build.sh 曾经手工枚举源文件，加文件忘改就"构建通过但没编进去"。
SRC_LIST=()
while IFS= read -r -d '' f; do SRC_LIST+=("$f"); done < <(
  find "$ROOT/src/domain" -type f -name '*.cpp' -print0 | sort -z
)
TEST_LIST=()
while IFS= read -r -d '' f; do TEST_LIST+=("$f"); done < <(
  find "$HERE" -maxdepth 1 -type f -name 'test_*.cpp' -print0 | sort -z
)

if [ ${#SRC_LIST[@]} -eq 0 ] || [ ${#TEST_LIST[@]} -eq 0 ]; then
  echo "没找到源文件或测试用例" >&2
  exit 1
fi

echo "=============================================================="
echo " Exlink host 单测"
echo "=============================================================="
echo "  编译器 : $($CXX_BIN --version | head -1)"
echo "  domain : ${#SRC_LIST[@]} 个源文件"
echo "  用例   : ${#TEST_LIST[@]} 个文件"
echo "--------------------------------------------------------------"

# -Wall -Wextra 是硬要求：domain 是纯逻辑层，留警告等于留隐患。
# 故意不开 -Werror，避免不同 clang 版本的警告集差异把 CI 卡成红灯。
"$CXX_BIN" -std=c++17 -O1 -g -Wall -Wextra \
  -I "$ROOT/src" -I "$HERE" \
  "${TEST_LIST[@]}" "$HERE/main.cpp" "${SRC_LIST[@]}" \
  -o "$BIN"
RC=$?
if [ $RC -ne 0 ]; then
  echo "编译失败（exit=$RC）" >&2
  exit $RC
fi

"$BIN"
RC=$?

echo "--------------------------------------------------------------"
if [ $RC -eq 0 ]; then
  echo " 全部通过"
else
  echo " 有用例失败（exit=$RC）" >&2
fi
echo "=============================================================="

if [ "$VERBOSE" = "-v" ]; then
  echo "产物： $BIN"
fi
exit $RC
