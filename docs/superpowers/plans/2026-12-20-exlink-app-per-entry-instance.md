# Exlink App 每次进入新建实例 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让每个 App 在每次进入（`start` / `push` / `pop` 返回）时由工厂新建实例、退出即销毁，栈里只保留 `AppId`，消除跨进入的单例状态并让 LVGL 回调通过 `user_data` 绑定到当前实例。

**Architecture:** `catalog.h` 的 `AppEntry` 改为 `App* (*create)()` 新实例工厂；`AppManager` 独占 `App* current_`，用 `createApp → destroyCurrent → activate` 统一 `start/push/pop`；每个 App 删除 `instance()`，回调改从 `lv_event_get_user_data(e)` 取 `this`。`AppManager` 自身仍为单例，后台服务仍常驻。

**Tech Stack:** C++17（ESP32-S3 Arduino 3.x / IDF v5.5）、LVGL 8.x、PlatformIO（`pio run -e esp32s3`）、PC clang/SDL3 仿真（`sim/sdl/`）、主机单测（`tests/host/run.sh`）。

**Spec:** `docs/superpowers/specs/2026-12-20-exlink-app-per-entry-instance-design.md`

## Global Constraints

- 只做本重构必需的改动：不动 UI 布局/文案/交互，不动 `domain/`、`services/`、`drivers/`、`hal/`，不引入新依赖、不加新日志（现有 `NAV enter` / `back to` 日志保留）。
- 唯一用户可见的行为变化：**UART 波特率每次进入回默认 `115200`**（不再是单例里的上次选择）。2048 最高分 `g_best`、BLE 服务波特率、`services::settings()` 设置项、`AppManager` 单例、Home 的 `inline static lv_style_t` 依旧跨进入保留。
- 所有权规则：`AppManager` 独占 App 实例；导航栈只存 `AppId`；任一时刻至多一个承载界面的 App 实例；创建失败必须保留当前界面与栈。
- 生命周期规则：App 构造函数零副作用（不碰 LVGL/硬件/服务）；副作用只在 `onEnter()`；`onExit()` 撤销 `onEnter()` 的全部外部登记；顺序固定 `onExit() → delete → lv_obj_clean(lv_scr_act())`。
- 注释用中文、只写“为什么”；不写改动总结。
- **不要执行 `git commit` / `git push`**（用户未要求）；每个任务结尾是“检查点”，确认改动与验证结果即可。
- 验证命令统一在仓库根目录执行：`bash sim/sdl/build.sh`、`bash sim/sdl/verify.sh`、`pio run -e esp32s3`、`bash tests/host/run.sh`、`python tools/check_layers.py`。MSYS 路径为 `/d/03 Code/01-embedded/Exlink_Tool/software/Exlink`。

## Review Focus

- **回调 `user_data` 与注册点必须成对**：改为 `lv_event_get_user_data(e)` 的每个回调，其 `lv_obj_add_event_cb` 必须传 `this`（或 `&self`、`&cellCtx_[idx]`）；漏传会拿到 `NULL` 或把整数当指针，表现为空指针解引用或随机崩溃。逐 App 用 `grep -n "lv_obj_add_event_cb"` 核对。
- **销毁顺序与 `onExit` 时机**：`onExit()` 必须在控件树仍完整、对象仍存活时调用；`lv_obj_clean` 在 `delete` 之后。Wireless 的 `s_active_` 必须在 `set_text_sink(nullptr)` 之后清空，否则常驻 BLE tick 可能写入已销毁的 textarea。
- **`pop()` 重建父页**：返回 HOME 时 Home 是新实例，布局/焦点必须从 `settings` 与 `catalog` 回读；`depth_--` 只在 `createApp` 成功后；`lv_indev_wait_release` 保持在销毁旧页之前。
- **UART 波特率重置**：新用例 `uart-baud-reset` 必须先红后绿；Settings 试响/静音、BLE 波特率、2048 最高分这些“应保留”的状态不能跟着被重置。
- **失败与边界路径**：栈满检查在 `createApp` 之前；`createApp` 返回 `nullptr` 时不许 `destroyCurrent`/改 `depth_`；`start()` 丢弃旧栈前要销毁旧实例并调用其 `onExit`。
- **ESP32 无异常环境**：工厂用 `new (std::nothrow)` 且各自 `#include <new>`，`AppManager` 检查 `nullptr`；真机目标必须编译通过。

---

### Task 1: 仿真诊断增强 + 新增 UART 波特率不跨进入用例（先红）

**Files:**
- Modify: `sim/sdl/sim_main.cpp`（`obj_text` 约 185–197 行；`dump_layout` 约 225–235 行）
- Modify: `sim/sdl/shim/sim_autopilot.cpp`（`load()` 内新增脚本，放在 `power-presets` 之后、`return false;` 之前，约 217 行处）
- Modify: `sim/sdl/verify.sh`（在“回到主菜单后滑动仍不误进 app”断言之后、“长按屏幕不能当返回”之前，约 145 行处插入新用例）

**Interfaces:**
- Consumes: `sim_auto::tap(frame,x,y)` / `swipe(frame,x1,y1,x2,y2,steps=12)`、`--app NAME --autopilot SCRIPT --frames N --dump M --quiet`、`lv_layer_top()`、`lv_dropdown_get_text()`。
- Produces: 新 autopilot 脚本名 `uart-baud-reset`；`dump_tree` 输出新增 `text="<dropdown 选中项>"`；`verify.sh` 新增断言项“UART 波特率不跨进入保留（重进回默认 115200）”。

- [ ] **1.1 记录基线**：不修改任何代码，先确认起点是绿的。

  ```bash
  bash sim/sdl/verify.sh 2>&1 | tail -5
  ```

  期望：最后汇总为“失败 0 项”（README 记 37 项，以实际输出为准）。若已有失败项，停下向用户报告，不要带着无关失败开工。

- [ ] **1.2 让仿真 dump 能看见 dropdown 选中项**：在 `sim/sdl/sim_main.cpp` 的 `obj_text()` 里、`lv_textarea_class` 分支之后追加：

  ```cpp
      if (lv_obj_check_type(obj, &lv_dropdown_class)) {
          const char* t = lv_dropdown_get_text(obj);
          return t ? std::string(t) : std::string();
      }
  ```

  并把函数上方注释改为：`// 取 label 文本、textarea 当前内容或 dropdown 选中项文本供无人值守断言，其它控件返回空。`

- [ ] **1.3 让弹出列表也能被 dump**：LVGL 8 的 dropdown 选项列表挂在 `lv_layer_top()` 下，不在 `lv_scr_act()` 子树里。在 `dump_layout()` 末尾 `dump_tree(lv_scr_act(), 0);` 之后追加（只在 top layer 有可见子对象时打印，平时不改变既有 dump 内容）：

  ```cpp
      // dropdown 的选项列表挂在 top layer 上，不在 scr 子树里；仅在有可见弹出物时打印。
      lv_obj_t* top = lv_layer_top();
      uint32_t topN = lv_obj_get_child_cnt(top);
      for (uint32_t i = 0; i < topN; i++) {
          lv_obj_t* c = lv_obj_get_child(top, i);
          if (!lv_obj_has_flag(c, LV_OBJ_FLAG_HIDDEN)) {
              dump_tree(top, 0);
              break;
          }
      }
  ```

- [ ] **1.4 先写探针脚本，实测 baud 下拉选项坐标**：在 `sim/sdl/shim/sim_autopilot.cpp` 的 `load()` 里加入：

  ```cpp
      if (!strcmp(name, "uart-baud-reset")) {
          // 先只展开 baud 下拉框，实测 9600 选项坐标后补齐后续步骤。
          tap(20, 237, 50);   // baud 下拉框 (190,30) 94x40 的中心
          return true;
      }
  ```

  构建并探测：

  ```bash
  bash sim/sdl/build.sh
  cd sim/sdl/out && timeout 60 ./exlink_sim.exe --fast --app "UART" --autopilot uart-baud-reset --frames 40 --dump 32 --quiet 2>&1 | grep -n 'text=\|pos=' | head -60
  ```

  实测结论（与最初设想不同）：LVGL 8.2 下拉展开后，选项不是独立控件，而是 top layer 上一个 `pos=(190,70) size=94x170` 的列表 + 一个 `text="1200\n…\n921600"` 的 label；`obj_text` 读不到单个选项。点击由 `lv_dropdown_list_event` → `list_release_handler` 取点后按 `get_id_on_point`（`y - label.y1 + line_space/2` 再除以行高）换算成选项下标。列表被滚到当前选中项（115200）附近，9600 不在可见区；实测 `tap(40, 237, 154)` 选中并显示 `text="230400"`（index 9）。因此用例改用 230400，不选 9600。

- [ ] **1.5 补齐脚本**：把探针脚本替换为完整流程（`PX`、`PY` 用上一步实测的整数）：

  ```cpp
       if (!strcmp(name, "uart-baud-reset")) {
           // 串口助手：展开 baud 下拉框，选中弹出列表里可见的 230400（列表 190,70 94x170，
           // 该项行中心在 y=154；列表被滚到当前选中项附近，9600 不在可见区），
           // 再右滑回主菜单重进 UART。常驻单例会保留 230400；每次进入新建实例应回默认 115200。
           tap(20, 237, 50);   // baud 下拉框 (190,30) 94x40 的中心
           tap(40, 237, 154);  // 选 230400，弹出列表关闭
           swipe(80, 20, 120, 280, 120, 14);   // 右滑返回主菜单
           tap(120, 252, 42);  // 主菜单 UART 格子 (221,4) 63x76 的中心
           return true;
       }
  ```

  说明：`tap(frame,x,y)` 在指定帧按下、+3 帧抬起触发点击；`swipe(frame,x1,y1,x2,y2,steps)` 从该帧起每帧推进一步、走完 steps 后抬手触发 `pop`。实测帧号 20/40/80/120 足够：选完 230400 后下拉列表已关闭，右滑 pop 回 HOME，再点 UART 格 push。弹层/重绘节奏不同时只调这些帧号，不要改被测代码。

- [ ] **1.6 在 `sim/sdl/verify.sh` 加入断言**：紧随 `home_swipe.log` 的断言块之后插入：

  ```bash
  # UART 每次进入都是新实例：先选 baud=230400，返回主菜单再进 UART，应回到默认 115200。
  # 旧实现把 UartApp 做成常驻单例，重进时 baud_ 成员仍是 230400，此用例会失败。
  timeout 90 "$APP" --fast --app "UART" --autopilot uart-baud-reset --frames 170 --dump 160 --quiet \
    >"$SHOTS/uart_reset.log" 2>&1
  if [ "$(grep -c 'enter UART, depth=2' "$SHOTS/uart_reset.log")" -eq 2 ] \
     && grep -q 'text="115200"' "$SHOTS/uart_reset.log" \
     && ! grep -q 'text="230400"' "$SHOTS/uart_reset.log"; then
    pass "UART 重进后波特率回到默认 115200"
  else
    fail "UART 重进波特率" "$(grep -oE 'enter UART, depth=[0-9]+|text="(115200|230400)"' "$SHOTS/uart_reset.log" | tr '\n' ' ')"
  fi
  ```

- [ ] **1.7 确认新用例在旧实现下变红**：

  ```bash
  bash sim/sdl/build.sh
  cd sim/sdl/out && timeout 90 ./exlink_sim.exe --fast --app "UART" --autopilot uart-baud-reset --frames 170 --dump 160 --quiet 2>&1 | grep -E 'enter UART|current=|text="(115200|230400)"'
  cd ../.. && bash sim/sdl/verify.sh 2>&1 | grep -E 'UART 重进|通过|失败' | tail -5
  ```

  期望（红）：dump 末尾为 `atHome=0 current=UART depth=2`，日志有两条 `enter UART, depth=2`（首次进入 + 重进），但 dump 里波特率是 `text="230400"`；`verify.sh` 汇总为“失败 1 项： UART 重进波特率…”，其余既有项仍全绿。实测旧实现输出 `[1533][I][NAV] enter UART, depth=2`（第二次进入）与 `text="230400"`，红因确为“旧实例保留了 230400”。注意：断言前必须 `bash sim/sdl/build.sh`，否则 verify.sh 用的是旧 exe。

- [ ] **1.8 检查点**：`git diff --stat -- sim/sdl` 只应包含 `sim_main.cpp`、`sim_autopilot.cpp`、`verify.sh` 三个文件；不提交。

---

### Task 2: 框架与 11 个 App 迁移到每次进入新建实例（原子改动，完成后用例转绿）

**Files:**
- Modify: `src/app/catalog.h`、`src/app/catalog.cpp`
- Modify: `src/app/app_manager.h`、`src/app/app_manager.cpp`
- Modify: `src/apps/pinmap/pinmap_app.h|.cpp`、`src/apps/settings/settings_app.h|.cpp`、`src/apps/home/home_app.h|.cpp`、`src/apps/power/power_app.h|.cpp`、`src/apps/pwm/pwm_app.h|.cpp`、`src/apps/uart/uart_app.h|.cpp`、`src/apps/i2c/i2c_app.h|.cpp`、`src/apps/dso/dso_app.h|.cpp`、`src/apps/freq/freq_app.h|.cpp`、`src/apps/wireless/wireless_app.h|.cpp`、`src/apps/game2048/game2048_app.h|.cpp`
- Modify: `sim/sdl/sim_main.cpp`（`enter_app_by_digit`）
- Test: `sim/sdl/verify.sh`（Task 1 的新用例 + 现有全部回归）、`tests/host/run.sh`、`pio run -e esp32s3`

**Interfaces:**
- Consumes: `App` 基类（`name/set_context/onEnter/onExit/onLoop`，不变）、`AppContext`、`AppManager::instance()`（框架内部与组合根/仿真使用，不变）。
- Produces: `struct AppEntry { AppId id; App* (*create)(); const char* name; const char* menu_label; const void* icon; int8_t menu_slot; };`；11 个工厂 `App* <name>_create();`（`home_create / pinmap_create / power_create / pwm_create / uart_create / i2c_create / dso_create / freq_create / wireless_create / game2048_create / settings_create`），每个返回 `new (std::nothrow) XxxApp` 或 `nullptr`；`AppManager::current()` 返回 `App*`。

> 这些改动必须一次性完成才能编译（工厂签名、调用点、栈成员互相牵连）。按 2.1 → 2.7 顺序编辑，全部完成后再构建验证。

- [ ] **2.1 改注册表**

  `src/app/catalog.h` 替换 `AppEntry`：

  ```cpp
  struct AppEntry {
      AppId         id;
      App*        (*create)();    ///< 每次调用返回全新实例，所有权移交 AppManager；失败返回 nullptr
      const char*   name;         ///< 必须与 App::name() 逐字节一致
      const char*   menu_label;   ///< 主菜单文字；nullptr 表示不进菜单
      const void*   icon;         ///< const lv_img_dsc_t*；nullptr 表示无图标
      int8_t        menu_slot;    ///< 主菜单槽位（0 起）；-1 表示不进菜单
  };
  ```

  `src/app/catalog.cpp` 的 `kAppCatalog` 每行第 2 列由 `&xxx_app` 改为 `&xxx_create`（顺序、`AppId`、字符串、图标、`menu_slot` 一律不动）：

  ```cpp
  const AppEntry kAppCatalog[] = {
      {AppId::Home,     &home_create,     "HOME",       nullptr,        nullptr,          -1},
      {AppId::PinMap,   &pinmap_create,   "Pin Map",    "Pin Map",      &home_pinmap_png,       0},
      {AppId::Power,    &power_create,    "DC POWER",   "DC POWER",     &home_power_png,        1},
      {AppId::Pwm,      &pwm_create,      "PWM OUT",    "PWM OUT",      &home_pwm_png,          2},
      {AppId::I2c,      &i2c_create,      "I2C SCAN",   "I2C SCAN",     &home_i2c_png,          4},
      {AppId::Uart,     &uart_create,     "UART",       "UART",         &home_usarthelper_png,  3},
      {AppId::Dso,      &dso_create,      "Simple DSO", "Simple DSO",   &home_DSO_png,          6},
      {AppId::Freq,     &freq_create,     "FRE Count",  "FRE Count",    &home_FREcounter_png,   8},
      {AppId::Wireless, &wireless_create, "BLE UART",   "BLE UART",     &home_wireless_png,     7},
      {AppId::Game2048, &game2048_create, "2048",       "2048",         &home_game2048_png,    10},
      {AppId::Settings, &settings_create, "Settings",   "Settings",     &home_settings_icon_png, 11},
  };
  ```

  （以当前文件为准核对每行，特别是 `&home_settings_icon_png` 这一列。）

- [ ] **2.2 改 `AppManager` 头文件** `src/app/app_manager.h`：

  - `current()` 改为 `App* current() { return current_; }`；
  - 删除私有 `void enter(AppId id);`，新增私有声明：`static App* createApp(AppId id); void destroyCurrent(); void activate(App* app);`
  - 成员 `App* stack_[kMaxDepth]={};` 替换为：

    ```cpp
        App*  current_ = nullptr;                 ///< 唯一存活的 App 实例，AppManager 独占所有权
        AppId stack_[kMaxDepth] = {};             ///< 导航栈只存身份；界面在进入时新建
        int   depth_ = 0;
    ```

  - 类头部的 `AppManager` 职责注释补一句：App 实例在每次进入时新建、退出时销毁，`push/pop/start` 统一走 `createApp → destroyCurrent → activate`（按现有注释风格写一行即可）。

- [ ] **2.3 改 `AppManager` 实现** `src/app/app_manager.cpp`：

  - `current_name()`：

    ```cpp
    const char* AppManager::current_name() const {
        return (current_ && current_->name()) ? current_->name() : "-";
    }
    ```

  - 删除旧的 `enter(AppId id)`（约 52–67 行），替换为以下四个函数（保留 `enableSwipeBack()` 及其后的所有手势回调与 `nav_*` 静态函数原样不动）：

    ```cpp
    // 工厂只构造对象，不碰 LVGL/硬件/服务，所以可以先建新实例再拆旧界面：
    // 创建失败时当前界面原样保留，栈与实例不会失配。
    App* AppManager::createApp(AppId id) {
        const AppEntry* e = catalog_find(id);
        if (!e || !e->create) {
            hal::log::error("NAV", "unknown app id=%u", static_cast<unsigned>(id));
            return nullptr;
        }
        App* app = e->create();
        if (!app) {
            hal::log::error("NAV", "create failed id=%u", static_cast<unsigned>(id));
            return nullptr;
        }
        return app;
    }

    // 旧实例先 onExit（此时控件树仍完整，可安全注销回调/释放外部占用），
    // 再 delete，最后清屏；顺序不能颠倒。
    void AppManager::destroyCurrent() {
        if (current_) {
            current_->onExit();
            delete current_;
            current_ = nullptr;
        }
        lv_obj_clean(lv_scr_act());
    }

    // 激活新实例：注入上下文、建界面、恢复手势。压栈/出栈由调用方维护，
    // 因为 pop 恢复父页面是复用已有栈位而不是再压一次（否则 depth 会越返回越长）。
    void AppManager::activate(App* app) {
        app->set_context(&ctx_);
        current_ = app;
        app->onEnter();
        enableSwipeBack();
    }

    void AppManager::start(AppId home) {
        App* app = createApp(home);
        if (!app) return;
        destroyCurrent();   // 启动 / 仿真重入时丢弃旧栈，旧实例同样要 onExit + delete
        depth_ = 0;
        stack_[depth_++] = home;
        activate(app);
        hal::log::info("NAV", "enter %s, depth=%d", current_name(), depth_);
    }

    void AppManager::push(AppId id) {
        if (depth_ >= kMaxDepth) {
            hal::log::warn("NAV", "stack full (%d), drop id=%u", kMaxDepth, static_cast<unsigned>(id));
            return;
        }
        App* app = createApp(id);
        if (!app) return;   // 创建失败：当前界面与栈保持不变
        destroyCurrent();
        stack_[depth_++] = id;
        activate(app);
        hal::log::info("NAV", "enter %s, depth=%d", current_name(), depth_);
    }

    void AppManager::pop() {
        if (depth_ <= 1) return;
        // 抬手前先等释放，避免松手事件派发给刚重建的界面造成“退出后又进入”。
        lv_indev_t* indev = lv_indev_get_act();
        if (indev) lv_indev_wait_release(indev);

        const AppId parent = stack_[depth_ - 2];
        App* app = createApp(parent);
        if (!app) return;   // 父页创建失败：保留当前页
        destroyCurrent();
        depth_--;
        activate(app);
        // 保留原 pop 日志格式：既有自检按 "back to" 断言返回路径。
        hal::log::info("NAV", "back to %s, depth=%d", current_name(), depth_);
    }
    ```

  - `loop(uint32_t now_ms)` 第一行改为 `if (current_) current_->onLoop(now_ms);`，服务 tick 循环不变。
  - `at_home()` 仍为 `depth_ <= 1`（头文件内联，不改）。

- [ ] **2.4 统一改造 11 个 App 的工厂（每个文件都做）**：

  对每个 `<name>_app.h`：把 `App& <name>_app();`（及原“App 实例”注释）替换为

  ```cpp
  /** @brief 新建一个 <中文说明> App 实例；所有权移交调用方，失败返回 nullptr。 */
  App* <name>_create();
  ```

  对每个 `<name>_app.cpp`：
  1. 顶部 `#include` 区加 `#include <new>`；
  2. 删除类内的 `static XxxApp& instance() { static XxxApp app; return app; }` 及其上方“单例访问”注释；
  3. 文件末尾的 `App& <name>_app() { return XxxApp::instance(); }`（`pinmap`/`settings` 是函数内 `static` 写法，`settings` 可能跨两行）替换为 `App* <name>_create() { return new (std::nothrow) XxxApp; }`。

  然后按 App 逐个处理回调（只列有差异的；无需实例的纯静态回调保持原样）：

  - [ ] **pinmap**：仅 2.4 通用改动，无回调。
  - [ ] **settings**：仅 2.4 通用改动（`beep_toggle_cb`、`volume_cb`、`reset_cb`、`layout_cb` 已从 `user_data` 取 `this`；`back_cb` 不读 `user_data`，保持 `nullptr`）。
  - [ ] **home**：
    - 类内私有成员区（`lv_obj_t* panel_` 附近）加入：

      ```cpp
          // 每个格子同时需要实例与下标：user_data 只能带一个指针，打包成 CellCtx。
          struct CellCtx { HomeApp* self; int idx; };
          CellCtx cellCtx_[kMaxCells] = {};
      ```

    - `makeCell()` 原来的 `lv_obj_add_event_cb(cell, click_cb, LV_EVENT_CLICKED, (void*)(intptr_t)idx);` 改为：

      ```cpp
              cellCtx_[idx] = {this, idx};
              lv_obj_add_event_cb(cell, click_cb, LV_EVENT_CLICKED, &cellCtx_[idx]);
      ```

    - `click_cb` 改为（其余逻辑不动）：

      ```cpp
          // 回调拿到打包的实例与下标；目标 AppId 由 catalog 决定，ctx_ 由框架在 onEnter 前注入。
          static void click_cb(lv_event_t* e) {
              auto* cc = static_cast<CellCtx*>(lv_event_get_user_data(e));
              if (!cc || !cc->self) return;
              HomeApp& self = *cc->self;
              const int idx = cc->idx;
              if (idx < 0 || idx >= self.menuCount_ || !self.ctx_ || !self.ctx_->nav.push) return;
              int n = 0;
              const MenuEntry* items = catalog_menu_items(&n);
              if (idx >= n) return;
              self.ctx_->nav.push((uint8_t)items[idx].target, self.ctx_->self);
          }
      ```

    - `focus_cb` 注册处（`nullptr`）与回调体不动；8 个 `inline static lv_style_t` 与 `initStyles()` 不动；`set_context()` 不动。
  - [ ] **power**：
    - `makeControlButtons()` 内 `lv_obj_add_event_cb(btn, d.cb, LV_EVENT_CLICKED, NULL);` 改为传 `this`；
    - `vupCb` / `vdownCb` 改为：

      ```cpp
          static void vupCb(lv_event_t* e) {
              auto* self = static_cast<PowerApp*>(lv_event_get_user_data(e));
              if (self) self->digipotDec();
          }
          static void vdownCb(lv_event_t* e) {
              auto* self = static_cast<PowerApp*>(lv_event_get_user_data(e));
              if (self) self->digipotInc();
          }
      ```

    - `powerCb`、`v11Cb`、`v5Cb`、`v3Cb` 不读 `user_data`，函数体不动。
  - [ ] **pwm**：
    - 4 处注册从 `NULL` 改为 `this`：`freTa_`（`showFreKb_cb`）、`dutyTa_`（`showDutyKb_cb`）、`pwmBtn_`（`toggle_cb`）、`makeKeyboard()` 里的 `kb`（`kbHide_cb`，`makeKeyboard` 是成员函数，`this` 可用）；
    - `showFreKb_cb`、`showDutyKb_cb`、`kbHide_cb`、`toggle_cb` 的签名由 `lv_event_t*` 改为 `lv_event_t* e`，首行取 `PwmApp& self = *static_cast<PwmApp*>(lv_event_get_user_data(e));`，函数体里的 `instance().` 全部换成 `self.`（`kbHide_cb` 原有 `lv_event_t* e` 保留，只加首行并替换 `instance()`）。
  - [ ] **uart**：
    - `onEnter()` 内 4 处注册改传 `this`：`inTa_`（`showKb_cb`）、`sendBtn`（`send_cb`）、`baudList_`（`baudChanged_cb`）、`openBtn_`（`toggle_cb`）；
    - `showKb_cb` 里延迟创建键盘时的注册改为 `lv_obj_add_event_cb(self.kb_, kb_cb, LV_EVENT_ALL, &self);`；
    - `toggle_cb`、`baudChanged_cb`、`showKb_cb`、`kb_cb`、`send_cb`：签名补 `e`（原本无名或已有 `e` 均可），把 `UartApp& self = instance();` 改为 `UartApp& self = *static_cast<UartApp*>(lv_event_get_user_data(e));`；`send_cb` 可写成：

      ```cpp
          static void send_cb(lv_event_t* e) {
              auto* self = static_cast<UartApp*>(lv_event_get_user_data(e));
              if (self) self->sendLine();
          }
      ```

    - 成员 `uint32_t baud_ = 115200;` 保留默认值，不要改成静态或写回服务：每次进入新实例自然回到 115200（`onEnter` 里按 `baud_` 设置 dropdown 选中项的逻辑不动）。
  - [ ] **i2c**：
    - `scanBtn_` 注册改传 `this`；
    - `scan_cb` 改为：

      ```cpp
          static void scan_cb(lv_event_t* e) {
              auto* self = static_cast<I2cApp*>(lv_event_get_user_data(e));
              if (self) self->scan();
          }
      ```
  - [ ] **dso**：
    - `onLoop()` 里的 `static uint8_t frameSkip = 0;` 删除，`if (++frameSkip < kDrawEveryNFrames)` / `frameSkip = 0;` 改用成员 `frameSkip_`；
    - 成员区加 `uint8_t frameSkip_ = 0;`（注释：隔帧绘制计数是会话态，随实例重置）。无事件回调。
  - [ ] **freq**：仅 2.4 通用改动，无回调。
  - [ ] **wireless**：
    - 类内 `private:` 区加 `static WirelessApp* s_active_;  // sink 由常驻 BLE 服务回调、无上下文参数；单线程下指向当前界面`（放在 `sink_cb` 之前声明即可，类内静态数据成员在完整类作用域可见）；类定义结束后（`} // namespace` 之前）加定义 `WirelessApp* WirelessApp::s_active_ = nullptr;`；
    - `onEnter()` 在 `services::ble_uart().set_text_sink(sink_cb);` 之前加 `s_active_ = this;`；
    - `onExit()` 改为：

      ```cpp
          void onExit() override {
              services::ble_uart().set_text_sink(nullptr);
              s_active_ = nullptr;
              services::serial_router_release(services::SerialConsumer::BleBridge);
          }
      ```

    - `sink_cb` 改为：

      ```cpp
          static void sink_cb(const char* text) {
              if (!s_active_ || !s_active_->area_) return;
              lv_textarea_add_text(s_active_->area_, text);
              lv_textarea_add_text(s_active_->area_, "\n");
          }
      ```

    - `baudChanged_cb` 只操作 `services::ble_uart()`，函数体与注册（`NULL`）保持不动。
  - [ ] **game2048**：
    - 文件级 `uint32_t g_best = 0;` 上方加注释：`// 最高分有意跨实例保留：棋盘每次进入都重开，但记录不清零。`（变量本身保留）；
    - 注册改传 `this`：`newBtn`（`new_cb`）、`frame` 的 `PRESSED`（`press_cb`）与 `PRESSING`（`pressing_cb`）、`overPanel_`（`new_cb`）；`backBtn` 的 `back_cb` 不读 `user_data`，保持 `nullptr`；
    - `new_cb` 改为：

      ```cpp
          static void new_cb(lv_event_t* e) {
              auto* self = static_cast<Game2048App*>(lv_event_get_user_data(e));
              if (self) self->new_game();
          }
      ```

    - `press_cb` / `pressing_cb`：签名 `lv_event_t* e`，首行把 `Game2048App& self = instance();` 改为 `Game2048App* self = static_cast<Game2048App*>(lv_event_get_user_data(e)); if (!self) return;`，函数体内 `self.` 全部改为 `self->`。

- [ ] **2.5 改仿真数字键入口** `sim/sdl/sim_main.cpp` 的 `enter_app_by_digit()`：不再为了打日志临时创建实例，也不再解引用 `factory`：

  ```cpp
      const AppEntry& e = kAppCatalog[i + 1];
      if (!e.create) return;
      sim::log_line("[sim] -> %s", e.name);
      AppManager::instance().push(e.id);
  ```

  `sim_main.cpp` 其余使用 `AppManager::instance().start/current/push` 的代码不动（`--app` 的 `goto_app` 仍先 `start(AppId::Home)` 再 `push(e->id)`）。

- [ ] **2.6 静态自检（残留扫描）**：

  ```bash
  grep -rn "instance()" src/apps/ ; echo "rc=$? (期望 1，无输出)"
  grep -rn "static [A-Za-z0-9_]*App app" src/ ; echo "rc=$? (期望 1，无输出)"
  grep -rnE "(\.|->)factory\b|&[a-z0-9_]+_app\b" src/ sim/ | grep -v "App&" ; echo "(期望无输出)"
  grep -rn "lv_obj_add_event_cb" src/apps/ | wc -l
  ```

  最后一条用于逐行对照：每个注册点的 user_data 与对应回调读取方式一致（需要实例的传 `this`/`&self`/`&cellCtx_[idx]`；不读的才是 `NULL`/`nullptr`）。再人工核对 Home、Wireless、UART、Game2048 四个最容易漏的地方。

- [ ] **2.7 构建并跑全部验证**：

  ```bash
  bash sim/sdl/build.sh
  bash sim/sdl/verify.sh 2>&1 | tail -8
  bash tests/host/run.sh 2>&1 | tail -3
  pio run -e esp32s3 2>&1 | tail -15
  python tools/check_layers.py
  ```

  期望：
  - 仿真构建成功、无新增 warning/error；
  - `verify.sh` 汇总“失败 0 项”，总项数比 Task 1 基线多 1，且 `UART 波特率不跨进入保留（重进回默认 115200）` 出现在 PASS 列表（Task 1 的红项转绿），既有项（数字键、返回、cycle、settings-back、layout-list、2048、键盘、栈满、数值、流畅度等）全部仍 PASS；
  - `tests/host/run.sh` 全绿（0 failures）；
  - `pio run -e esp32s3` 成功结束（含 `check_layers.py` 预检查通过）。

  若失败：先看是仿真回归还是真机编译差异（`std::nothrow`/`<new>`/`lv_dropdown_get_text` 等），修到通过为止；不要通过放宽断言、注释掉回归项来“过”。

- [ ] **2.8 手工核对一遍行为语义**（对照 `sed -n`/grep，不改代码）：
  - `src/apps/uart/uart_app.cpp` 的 `baud_` 仍为普通成员、默认 115200；
  - `src/apps/game2048/game2048_app.cpp` 的 `g_best` 仍为文件级静态；
  - `src/apps/home/home_app.cpp` 的 `s_panel_` 等仍是 `inline static lv_style_t`；
  - `src/apps/wireless/wireless_app.cpp` 的 `s_active_` 在 `onEnter` 设置、`onExit` 清 sink 之后清空。

- [ ] **2.9 检查点**：`git status --short` 与 `git diff --stat` 核对改动文件清单与本任务 Files 一致（不含无关文件）；不提交，向用户简报改动与验证结果。

---

### Task 3: README 更新（新增 App 模板与生命周期说明）

**Files:**
- Modify: `README.md`（“新增一个 App”一节，约 201–208 行；必要时 architecture 目录说明约 96–100 行）

**Interfaces:**
- Consumes: Task 2 完成后的 `App* xxx_create()` 工厂约定与 `AppManager` 生命周期。
- Produces: 文档中的生命周期说明与新增 App 步骤。

- [ ] **3.1 更新“新增一个 App”步骤 1、2**：

  步骤 1 改为类似：

  ```markdown
  1. 建 `src/apps/<name>/<name>_app.{h,cpp}`，实现 `app.h` 的接口，只依赖 `AppContext`；头文件声明 `App* <name>_create();`，实现为 `return new (std::nothrow) XxxApp;`（不要写 Meyers 单例）。构造函数只初始化成员、不碰 LVGL/硬件/服务，副作用全部放 `onEnter()`，外部登记在 `onExit()` 撤销。
  ```

  步骤 2 在“在 `src/app/catalog.cpp` 的 `kAppCatalog` 加一条”后补“（工厂列填 `&<name>_create`）”。

- [ ] **3.2 在步骤列表后补一段生命周期说明**：

  ```markdown
  App 实例生命周期：`start` / `push` / `pop` 每次进入都会调用对应工厂新建实例；框架先调用当前实例的 `onExit()`，再销毁实例并清屏，然后激活新实例。栈里只记 `AppId`，任一时刻只有一个承载界面的 App 实例（`AppManager` 自身仍为单例）。成员变量是本次会话状态，每次进入从初始值开始；跨进入要保留的数据放 `services/`（如设置、BLE 波特率）或文件级静态（如 2048 最高分），并在注释里写明有意保留。例：UART 波特率每次进入回默认 115200。
  ```

- [ ] **3.3 核对文档不写未落地内容**：

  ```bash
  grep -n "create\|生命周期\|115200\|单例" README.md | head -20
  ```

  确认只描述 Task 2 实际完成的行为；不改 `docs/refactor/2026-11-27-modular-architecture-final.md` 与 `docs/superpowers/specs/2026-11-22-exlink-app-framework-design.md`（历史记录）。

- [ ] **3.4 检查点**：`README.md` 为唯一改动文件；不提交，交付时说明：改了什么、影响范围（11 个 App + 框架 + 仿真用例）、UART 波特率语义变化、验证结果。

---

## Execution Handoff

计划已写入 `docs/superpowers/plans/2026-12-20-exlink-app-per-entry-instance.md`，配套设计在 `docs/superpowers/specs/2026-12-20-exlink-app-per-entry-instance-design.md`。

两种执行方式：

1. **Subagent-Driven（推荐用于大改动）**：每个 Task 派一个全新 subagent 实现，Task 1 与 Task 2 之间、Task 2 完成后各做一次独立 review，再由主会话整合复跑验证。
2. **Inline Execution**：由本会话内联按 Task 1 → 2 → 3 执行，到检查点暂停向你汇报；Task 2 完成后建议再派独立 subagent 做一轮代码审查。

请先审阅计划；确认后告诉我选哪种执行方式（或直接说“按计划开工，内联执行”）。
