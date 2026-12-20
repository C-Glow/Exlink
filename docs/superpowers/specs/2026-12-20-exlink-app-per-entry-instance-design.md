# Exlink App 每次进入新建实例 重构设计

日期：2026-12-20
状态：待评审（先定方案，评审通过后再实施）
基线：当前工作树（main，含未提交改动）；固件目标 ESP32-S3（Arduino 核心 3.x / IDF v5.5），界面 LVGL 8.x，主机 clang 仿真

## 背景

现在 `AppManager` 用 Meyers 单例持有每个 App：`App& xxx_app() { static XxxApp app; return app; }`。首次进入时构造，之后永不析构、永不再构造；`pop()` 回父页只是重新调一次父页的 `onEnter()`。带来三个问题：

1. **实例永久驻留**：成员里的 LVGL 指针、状态标志在退出后仍指向已 `lv_obj_clean` 的控件或旧数据，正确性全靠每个 App 自觉在 `onEnter`/`onExit` 里手工复位。
2. **成员变量悄悄变成跨进入状态**：UART 的 `baud_` 会保留上次选择；DSO 的 `frameSkip` 是函数级 `static`；这类“会话残留”没有统一语义，读代码时需要逐个确认是“保留”还是“漏重置”。
3. **回调身份靠全局单例**：静态 LVGL 回调通过 `instance()` 反向找对象，实例和回调不是一对一绑定；实例化后如果还这么写，回调会操作错对象。

## 目标

- **每次进入（`start` / `push` / `pop` 回到某页）都创建全新实例，退出即销毁。** 同一 App 重复进出互不共享实例状态。
- 任一时刻最多只有一个承载界面的 App 实例；`AppManager` 独占所有权。
- 成员变量的默认语义变为“本次会话状态”：每次进入从初始值开始，跨进入要保留的数据显式放到服务或文件级静态里，并在代码/文档中注明。
- `AppManager` 自身仍为单例（`Navigator` 的唯一实现、服务调度者），不在本次改动范围。

## 非目标

- 不改 UI 布局、文案、交互手感、导航栈深度上限 `kMaxDepth = 4`、返回手势逻辑。
- 不改 `domain/`、`services/`、`drivers/`、`hal/` 的任何行为；不改后台服务常驻模型。
- 不引入智能指针容器或通用对象池；栈里存 `AppId`，不存 `App*`。
- 卖点不是“省内存”：App 对象很小，主要价值是生命周期清晰、状态可推演、测试可验证。

## 关键决策

### D1 所有权与创建接口

`catalog.h` 把工厂签名从“返回单例引用”改为“每次返回全新实例”：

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

每个 App 头文件声明 `App* xxx_create();`，实现为：

```cpp
App* xxx_create() { return new (std::nothrow) XxxApp; }
```

- 用 `std::nothrow`：ESP32 上异常通常关闭，`new` 失败必须能返回 `nullptr` 交给 `AppManager` 处理，而不是在工厂里解引用空指针。
- 删除 `static XxxApp& instance()` 与旧的 `App& xxx_app()`，让编译器帮我们找全所有调用点。
- 表的行顺序不动（sim 数字键映射依赖下标）；菜单顺序仍由 `menu_slot` 决定。

### D2 切换顺序与失败处理

`AppManager` 只保留一个实例指针 + 身份栈：

```cpp
App*  current_ = nullptr;              ///< 唯一存活的 App 实例，AppManager 独占所有权
AppId stack_[kMaxDepth] = {};          ///< 导航栈只存身份；界面在进入时新建
int   depth_ = 0;
```

`push` / `pop` / `start` 统一走三步：**创建新实例 → 销毁当前实例并清屏 → 激活新实例**。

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

// 接管新实例：注入上下文、设为当前实例、建界面、恢复手势。
// 不压栈、不打导航日志：压栈由 start / push 负责，出栈由 pop 负责，避免 pop 先 --depth_ 再被压回。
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
    // 日志格式沿用旧实现，"back to HOME" 被既有自检断言匹配。
    hal::log::info("NAV", "back to %s, depth=%d", current_name(), depth_);
}
```

要点：

- **为什么先建后毁**：构造要求零副作用（见 D5），先建新实例不会影响当前界面；失败时直接返回，当前页和栈都完好。若反过来先毁后建，一旦创建失败就只剩空屏。
- **切换瞬间**：旧实例仍在屏上，新实例只是一个尚未 `onEnter` 的空壳；`destroyCurrent` 之后旧实例已不存在，再激活新壳。不出现两个带界面的实例。
- **`pop()` 同样重建父页**：父页每次返回都是新实例，布局/开关状态从 `services::settings()` 回读，和首次进入走同一条路。旧的“恢复栈顶指针再调 `onEnter`”路径删除。
- **`start()`**：丢弃整条旧栈前先 `destroyCurrent()`，旧实例也会收到 `onExit`（旧实现直接 `depth_ = 0`，旧栈顶指针残留且无 `onExit`）。
- `depth_` 只在 `start` / `push` 成功创建并销毁旧实例后 `++`，只在 `pop` 成功 `createApp` 并销毁旧页之后 `--`；`activate` 不碰深度，任何失败路径都不改深度。
- `start` / `push` / `pop` 三个调用方各自打印导航日志，`activate` 内不打日志。
- `current_name()`、`current()`、`loop()` 全部改读 `current_`。

### D3 回调身份与特例

- 所有需要实例的 LVGL 回调改为 `lv_event_get_user_data(e)` 取 `static_cast<XxxApp*>`，注册处传 `this`（或 `&self`）。回调本身仍是静态成员函数（LVGL 回调签名固定）。不需要实例的纯静态回调（Settings 的 `back_cb`、2048 的 `back_cb`、Power 的 `powerCb` / `v11Cb` / `v5Cb` / `v3Cb`）可继续传 `nullptr`，或统一传 `this` 但函数体不读取。
- **Home 需要“实例 + 下标”两个信息**：`user_data` 只能带一个指针，不能把 `int` 强转成 `void*`。用成员数组打包：

  ```cpp
  // 每个格子同时需要实例与下标：user_data 只能带一个指针，打包成 CellCtx。
  struct CellCtx { HomeApp* self; int idx; };
  CellCtx cellCtx_[kMaxCells] = {};
  ```
  注册时 `cellCtx_[idx] = {this, idx}; lv_obj_add_event_cb(cell, click_cb, LV_EVENT_CLICKED, &cellCtx_[idx]);`，回调里 `auto* cc = static_cast<CellCtx*>(lv_event_get_user_data(e));`。`focus_cb` 不需要实例，保持原样。
- **Wireless 的 BLE sink 没有上下文参数**：`services::BleUart::TextSink` 是 `void (*)(const char*)`，由常驻服务在 `tick` 中直接调用。用类静态成员记录当前活动实例：

  ```cpp
  // sink 由常驻 BLE 服务回调，没有上下文参数；单线程下用活动实例指针找回当前界面。
  static WirelessApp* s_active_;
  ```
  类外定义 `WirelessApp* WirelessApp::s_active_ = nullptr;`（匿名命名空间内）。`onEnter` 先 `s_active_ = this;` 再 `set_text_sink(sink_cb)`；`onExit` 先 `set_text_sink(nullptr);` 再 `s_active_ = nullptr;`；`sink_cb` 里 `if (!s_active_ || !s_active_->area_) return;`。`baudChanged_cb` 只操作服务，无需实例，保持原样。
- **Home / Power 静态 LVGL 样式保留为文件级或函数级静态**：`lv_style_t` 本身带全局样式链表，放静态存储期不在实例析构时释放，故仍随实例销毁失效的只有控件。说明：现有代码每次 `onEnter()` 都会对已初始化的静态样式再调一次 `lv_style_init()`（Home `initStyles()` 的 8 个 `inline static` 样式、Power `makeControlButtons()` 内的 `static focusStyle`），LVGL 8.2 的 `lv_style_init()` 只做 memset 不释放旧属性数组，属**本次改造前即存在的堆泄漏**，旧单例每次重进同样触发；本次不顺手修复，按存量问题单独记录。
- **2048 的 `g_best` 保留为文件级静态**：最高分有意跨进入保留，加一行注释说明“有意跨实例保留”；棋盘本身 `onEnter` 里已经 `new_game()`。
- **DSO 的 `frameSkip` 从函数级 `static` 改为成员 `uint8_t frameSkip_ = 0;`**：它只是隔帧绘制的计数器，本就不该跨进入残留。

### D4 状态归属（哪些跨进入保留，放哪）

| App | 跨进入保留的东西 | 归属 | 说明 |
|---|---|---|---|
| Home | 主菜单布局（网格/列表） | `services::settings().home_layout()` | `onEnter` 每次回读；`cellCtx_`、控件指针为会话态 |
| Pin Map | 无 | — | 纯静态展示 |
| DC POWER | 无 | INA 服务常驻 | 输出/采样由服务与驱动负责；`onExit` 行为不变 |
| PWM OUT | 无 | — | `onExit` 照旧停输出 |
| UART | 无（**行为变化**，见下） | — | 波特率每次进入回默认 `115200` |
| I2C SCAN | 无 | — | `scanning_` 等全为会话态 |
| Simple DSO | 无 | — | `frameSkip_` 改成员，清零无行为影响 |
| FRE Count | 无 | — | 计数由硬件/外设与 `onEnter` 重启 |
| BLE UART | BLE 服务当前波特率 | `services::ble_uart()` 单例 | 界面每次进入回显服务实际值；sink 每次重新登记 |
| 2048 | 最高分 `g_best` | 文件级静态 | 有意保留；棋盘分数、`score_` 为会话态 |
| Settings | 所有设置项 | `services::settings()` 持久化 | 成员只有 LVGL 指针，已是 `this` 回调模式 |

**唯一用户可见的行为变化**：UART 助手以前在同一会话里退出再进入会保留上次选的波特率；改造后每次进入都回到默认 `115200`，串口实际打开的仍是当前选中的波特率。这是“成员=会话态”的直接结果，需要写进 README 和交付说明。

### D5 生命周期约束（新增 App 必须遵守）

- 构造函数：只初始化成员，零副作用；不得访问 LVGL、不得调用任何 `hal::` / `services::` / `drivers::`。现有类没有自定义构造函数，只有类内初始化器，天然满足。
- `onEnter()`：所有建界面、启采样、占串口、登记 sink、设上下文等副作用都在这里；`ctx_` 由框架在 `onEnter` 前注入。
- `onExit()`：撤销 `onEnter` 在外部登记的一切（sink、串口/BLE 消费权、采样、输出、`lv_group_del`），此时控件树仍完整，可安全访问控件；不要在这里 `delete` 自己，`AppManager` 负责。
- `onLoop()`：只做当前会话的推进，不再假定跨进入连续。

### D6 测试策略

- 现有 `sim/sdl/verify.sh` 是无人值守回归（当前约 37 项）：`--app` 各页、数字键、滑动返回、长按、串口注入、BLE 互斥、设置持久化、布局切换、键盘位置、栈满、布局无重叠、频率/示波器/INA 数值、流畅度等，全部必须保持通过。
- **先写一条会红的用例再改代码**：`uart-baud-reset` —— 进 UART（115200）→ 下拉改 230400（实测弹出列表可见区里可点中的选项；9600 被列表自动滚动挡住）→ 右滑回 HOME → 再点 UART 格重进。旧单例实现下重进仍显示 `230400`（红）；每次新建实例后显示 `115200`（绿）。
- 观测手段：`sim_main.cpp` 的 `dump_tree()` 目前只输出 label 文本与 textarea 文本，而 LVGL dropdown 的选中项是自绘文本、不是子 label，dump 里看不到；需要让 `obj_text()` 对 `lv_dropdown_class` 返回 `lv_dropdown_get_text(obj)`。dropdown 弹出列表挂在 `lv_layer_top()` 上，不在 `lv_scr_act()` 子树里，需要时让 `dump_layout()` 在 top layer 有可见子对象时也 dump 一份（仅仿真诊断增强，不涉固件）。
- `pio run -e esp32s3` 由 `tools/check_layers.py` 预检查分层规则（R1–R6），改动不新增跨层依赖；`bash tests/host/run.sh` 跑 domain 单测（与 App 无关，应保持全绿）。
- 仿真里无法直接观测“实例被析构”；以行为断言（重进回默认值）和 ASan/正常退出不崩为准，不为此新增日志。

### D7 考虑过但未采纳的方案

- **栈里存 `App*`，`pop` 时复用旧实例**：只会延迟销毁、仍保留跨进入状态，解决不了根因。
- **给每个 App 加手工 `reset()`**：仍靠人逐字段复位，漏一个就回归；新实例天然从零开始。
- **`unique_ptr<App>` 管理**：当前只有单一所有权者和三处切换点，裸指针 + 集中 `delete` 足够，符合现有代码风格；`createApp` 失败返回 `nullptr` 也更直接。
- **Lazy 延迟销毁 / 对象池**：目标不是省内存也不是压测分配；App 对象只有几十字节，LVGL 每次进页面本来就大量 `malloc/free` 控件，增量可忽略。

## 影响范围

- 框架：`src/app/catalog.h`、`src/app/catalog.cpp`、`src/app/app_manager.h`、`src/app/app_manager.cpp`。
- 11 个 App：`home`、`pinmap`、`power`、`pwm`、`uart`、`i2c`、`dso`、`freq`、`wireless`、`game2048`、`settings` 的 `*_app.h` / `*_app.cpp`。
- 仿真：`sim/sdl/sim_main.cpp`（`enter_app_by_digit` 不再临时创建实例；`obj_text`/`dump_layout` 诊断增强）、`sim/sdl/shim/sim_autopilot.cpp`（新脚本 `uart-baud-reset`）、`sim/sdl/verify.sh`（新断言）。
- 文档：`README.md` 的“新增一个 App”与生命周期说明；历史文档 `docs/refactor/2026-11-27-modular-architecture-final.md` 与 `docs/superpowers/specs/2026-11-22-exlink-app-framework-design.md` 是历史记录，不改。

## 风险与缓解

| 风险 | 缓解 |
|---|---|
| 某个回调漏传 `this`，回调里读到空 `user_data` | 编译器先逼出所有 `instance()` 调用点；逐文件核对 `lv_obj_add_event_cb` 的 `user_data` 与回调读取方式一致；verify 全量回归 |
| `onExit` / `lv_obj_clean` / `delete` 顺序错，回调悬空 | `destroyCurrent` 集中一处实现：`onExit → delete → lv_obj_clean`；Wireless `s_active_` 先撤 sink 再置空 |
| `pop` 重建父页破坏导航或布局 | 复用 `activate(App*)`（注入 ctx、设当前实例、`onEnter`、`enableSwipeBack`），栈与日志由 `pop` 自己维护；Home `onEnter` 每次回读 settings；现有返回/布局用例覆盖 |
| UART 波特率语义变化被当成回归 | 明确记录于设计、计划、README 与交付说明；新用例反向锁定该行为 |
| 创建失败导致丢页 | `createApp` 先于 `destroyCurrent`，失败即返回，当前页和栈不变 |
| ESP32 编译差异（无异常、`std::nothrow`） | 工厂显式 `#include <new>` 并返回 `nullptr`；真机目标必须 `pio run -e esp32s3` 通过 |

## 验收标准

1. `grep -rn "instance()" src/apps/` 无输出；`src/` 与 `sim/` 中不再出现 `.factory` / `->factory`。
2. `bash sim/sdl/build.sh` 通过；`bash sim/sdl/verify.sh` 全部通过（含新增 `uart-baud-reset`）。
3. `pio run -e esp32s3` 通过（含分层检查）；`bash tests/host/run.sh` 全绿。
4. 同一 App 连续进出多次（`cycle`、`uart-baud-reset`、`settings-back`、`layout-list` 等）行为正确，无回调数累积、无崩溃。
