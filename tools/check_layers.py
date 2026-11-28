#!/usr/bin/env python3
"""分层依赖检查：把架构规则变成可执行的构建门。

用法：
    python tools/check_layers.py       # 全量检查，有违规则退出码 1
    python tools/check_layers.py -v    # 逐条打印判定过程

规则模型：源文件所在模块目录 -> 允许 include 的项目内路径前缀白名单。
白名单之外的一律违规（不用黑名单，避免漏项）。
第三方头（Arduino.h / lvgl.h / Wire.h ...）不参与前缀匹配，
由 R3 / R5 两条专项规则单独约束。

include 解析：工程统一用 `-I src`（见 sim/sdl/build.sh 的 INCS），
所以 `#include "hal/display.h"` 一律按 src 根相对解析；只有指向本文件
同目录的裸文件名（"home_app.h"）才按文件相对解析。`"../"` 形式直接判 R6。

目录搬迁（B2/B3）完成后，src/app/apps/ 与 src/app/services/ 两个过渡键
已经删除：留着它们会让"文件搬回旧目录"这种回退静默通过检查。
"""
import re
import sys
from pathlib import Path

# Windows 默认用 cp936 写 stdout，PIO/Git Bash 按 UTF-8 解码会变乱码。
# 统一成 UTF-8，两边都能读。
for _s in (sys.stdout, sys.stderr):
    try:
        _s.reconfigure(encoding="utf-8", errors="replace")
    except (AttributeError, ValueError):
        pass

# PIO 用 exec 执行 extra_scripts，没有 __file__；此时 cwd 是项目根，
# 退化为相对路径解析，结果一致。PIO 分支里还会用 $PROJECT_DIR 校正一次。
_HERE = Path(globals().get("__file__", "tools/check_layers.py")).resolve()
ROOT = _HERE.parent.parent
SRC = ROOT / "src"

INCLUDE_RE = re.compile(r'^\s*#\s*include\s+([<"])([^>"]+)[>"]', re.M)

PROJECT_PREFIXES = ("app/", "apps/", "domain/", "services/", "drivers/",
                    "hal/", "ui/", "assets/", "shell/")

_APP_DEPS = ("app/", "domain/", "services/", "drivers/", "hal/", "ui/", "assets/")
_SVC_DEPS = ("app/", "domain/", "drivers/", "hal/")

LAYERS = {
    # ---- 目标布局 ----
    "apps/":         _APP_DEPS,
    "services/":     _SVC_DEPS,
    "drivers/":      ("domain/", "hal/"),
    "hal/":          ("domain/",),
    "domain/":       (),
    "ui/":           ("domain/", "hal/", "assets/"),
    "assets/":       (),
    # 框架层（app.h / app_manager / app_registry / catalog）是组合根的邻居，
    # 允许看到 apps/（注册表天然要知道所有 App）
    "app/":          ("app/", "apps/", "domain/", "hal/", "ui/", "assets/"),
    "shell/":        ("*",),
}

# hal/ 的反向依赖例外：hal/display.cpp 不是硬件抽象，而是 **LVGL 绑定层**
# ——它回答"LVGL 要什么回调、回调怎么翻译成驱动调用"，天然在 drivers 之上。
# 让它 include 面板/触摸/按键驱动是设计意图（见设计文档 6.13），
# 但它仍然不许碰 LVGL 之外的上一层（services / apps）。
HAL_UPWARD_ALLOW = {"hal/display.cpp": ("drivers/",)}

# R3 例外：渲染与输入驱动自身实现必须碰 lvgl
LVGL_ALLOW = ("hal/display.h", "hal/display.cpp", "hal/input_events.h",
              "drivers/panel_st7789.cpp", "drivers/touch_cst816t.cpp")
LVGL_RE = re.compile(r'^\s*#\s*include\s*<(lvgl\.h|TFT_eSPI\.h|CST816T\.h)>', re.M)

# R2：domain 是纯计算层，平台头一个都不许进。
# 这些头不落在 PROJECT_PREFIXES 里，LAYERS 白名单抓不到，必须单列。
PLATFORM_RE = re.compile(
    r'^\s*#\s*include\s*[<"]'
    r'(Arduino\.h|Wire\.h|HardwareSerial\.h|Print\.h|SPI\.h|'
    r'lvgl\.h|TFT_eSPI\.h|CST816T\.h|'
    r'esp_[a-z0-9_]+\.h|driver/[a-z0-9_]+\.h)'
    r'[>"]', re.M)

# R5：BLE 第三方类型只允许出现在 PIMPL 实现里
BLE_SYMBOL = re.compile(r'\b(BLEDevice|BLEServer|BLECharacteristic|BLE2902)\b')
BLE_ALLOW = "drivers/ble_link.cpp"

# R4：导航单例只允许在组合根
NAV_CALL = "AppManager::instance"
NAV_ALLOW = ("shell/", "app/app_manager.", "main.cpp")

# 全部规则已清零（B6 验收），新增违规立即失败。
ENABLED = {"R1", "R2", "R3", "R4", "R5", "R6"}


def module_of(rel):
    """返回 (层前缀, 模块目录)。

    层前缀用于查白名单；模块目录用于判断"是否在自身模块内"。
    apps 的模块目录取到 App 名一层（apps/home/），其余与层前缀一致。
    """
    best = None
    for prefix in LAYERS:
        if rel.startswith(prefix) and (best is None or len(prefix) > len(best)):
            best = prefix
    if best is None:
        return None, None
    if best.startswith("apps/"):
        return best, "/".join(rel.split("/")[:2]) + "/"
    return best, best


def resolve(rel, inc):
    """返回 include 目标在 src 下的路径；无法归入工程时返回 None。"""
    if inc.startswith(PROJECT_PREFIXES):
        return inc                                  # -I src 根相对
    same_dir = (Path(rel).parent / inc).as_posix()
    if same_dir.startswith(PROJECT_PREFIXES):
        return same_dir                             # 同目录裸文件名
    return None


def main():
    verbose = "-v" in sys.argv
    if not SRC.is_dir():
        print(f"[check_layers] src dir not found: {SRC}", file=sys.stderr)
        return 2

    files = sorted(p for p in SRC.rglob("*")
                   if p.suffix in (".c", ".cpp", ".h", ".hpp"))
    violations = []
    checked = 0

    for path in files:
        rel = path.relative_to(SRC).as_posix()
        text = path.read_text(encoding="utf-8", errors="replace")
        layer, module = module_of(rel)
        allowed = LAYERS.get(layer, ()) if layer else ()
        allowed = tuple(allowed) + HAL_UPWARD_ALLOW.get(rel, ())

        for m in INCLUDE_RE.finditer(text):
            inc = m.group(2)
            lineno = text[:m.start()].count("\n") + 1

            if "R6" in ENABLED and inc.startswith("../"):
                violations.append(f"{rel}:{lineno}: R6 relative include not allowed: \"{inc}\"")
                continue

            if layer is None:
                continue
            target = resolve(rel, inc)
            if target is None:
                continue  # 标准库 / 第三方，交给 R3 / R5

            checked += 1

            # R1：App 之间禁止互相 include（只在自己目录内合法）。
            # 先判 R1 再判白名单，否则会被通用白名单消息盖掉，报错读不出规则名。
            if layer.startswith("apps/") and target.startswith("apps/") \
                    and not target.startswith(module):
                violations.append(
                    f"{rel}:{lineno}: R1 app must not include another app: {target}")
                continue

            ok = allowed == ("*",) or target.startswith(module) \
                or any(target.startswith(a) for a in allowed)

            if verbose:
                print(f"  {'ok ' if ok else 'NG '} {rel}:{lineno} -> {target}")
            if not ok:
                violations.append(
                    f"{rel}:{lineno}: {module or '?'} must not include {target}"
                    f" (allowed: {', '.join(allowed) or 'own module only'})")

        if "R2" in ENABLED and rel.startswith("domain/"):
            for m in PLATFORM_RE.finditer(text):
                lineno = text[:m.start()].count("\n") + 1
                violations.append(
                    f"{rel}:{lineno}: R2 domain must not include platform header <{m.group(1)}>")

        if "R3" in ENABLED and rel.startswith(("hal/", "drivers/")) \
                and rel not in LVGL_ALLOW:
            for m in LVGL_RE.finditer(text):
                lineno = text[:m.start()].count("\n") + 1
                violations.append(f"{rel}:{lineno}: R3 non-render layer must not include <{m.group(1)}>")

        if "R4" in ENABLED and not rel.startswith(NAV_ALLOW):
            for i, ln in enumerate(text.splitlines(), 1):
                if NAV_CALL in ln and not ln.lstrip().startswith(("*", "//")):
                    violations.append(f"{rel}:{i}: R4 {NAV_CALL} used outside composition root")

        if "R5" in ENABLED and rel != BLE_ALLOW:
            for i, ln in enumerate(text.splitlines(), 1):
                if BLE_SYMBOL.search(ln) and not ln.lstrip().startswith(("*", "//")):
                    violations.append(
                        f"{rel}:{i}: R5 BLE type used outside {BLE_ALLOW}")

    print(f"[check_layers] scanned {len(files)} files, {checked} cross-module includes; "
          f"rules enabled: {sorted(ENABLED)}")
    if violations:
        print(f"[check_layers] {len(violations)} violation(s):")
        for v in violations:
            print("  " + v)
        return 1
    print("[check_layers] 0 violations")
    return 0


if __name__ == "__main__":
    sys.exit(main())


# ---- PlatformIO 集成 ----------------------------------------------------
# `extra_scripts = pre:tools/check_layers.py` 时，SCons 每次 `pio run` 都会
# 执行本文件一次。检查放在加载期而不是 AddPreAction("buildprog")：
# 后者只在 firmware.elf 需要重新链接时才触发，改了源码但没动 elf 就漏检，
# 而分层的违规恰恰可能只是 include 变化、不影响产物哈希。
try:
    Import("env")           # noqa: F821  —— 仅 PIO 环境下存在

    # 以 SCons 给出的项目根为准，避免依赖 cwd 或 __file__
    ROOT = Path(env.subst("$PROJECT_DIR")).resolve()   # noqa: F821
    SRC = ROOT / "src"

    _rc = main()
    if _rc != 0:
        # SCons 不认 env.Exit；抛异常才是让构建失败的正规做法。
        # 现在没有已知违规，任何一条都意味着新代码破坏了分层，必须拦住。
        raise SystemExit(f"[check_layers] layer rules violated, rc={_rc}")
except NameError:
    pass                    # 独立 CLI 模式（python tools/check_layers.py）
