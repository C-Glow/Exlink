# Exlink BLE OTA 实现方案（设计稿）

> 状态：方向已确认（接受无签名 OTA、接受一次性 USB 迁移分区表、上传端改为 PC 网页 Web Bluetooth）；本方案只做设计，尚未改代码。
> 日期：2026-12-20

## 1. 目标与边界

为 ESP32-S3 固件增加通过 BLE 升级应用镜像的能力：

- 上传端首版为 PC 浏览器网页（Chromium 的 Web Bluetooth，直接使用 PC 的 BLE 适配器），不新增手机 App、不安装原生工具。浏览器需支持 Web Bluetooth（桌面版 Chrome / Edge），页面必须通过 `https://` 或 `http://localhost` 打开；Firefox / Safari 不支持。
- 设备端只接受 `firmware.bin`（应用镜像），不更新 bootloader、分区表、NVS 和资源文件。
- 升级失败（校验失败、断连、超时、断电）后，设备仍能启动旧固件。
- 现有 BLE UART 透传、其他应用和 NVS 设置不受影响。
- 设备只在用户于界面主动点击后，在一个限时窗口内接受上传。

首版不做：签名校验、断点续传、Wi-Fi 上传、后台静默升级、手机 App。

### 前提与限制

- ESP32-S3 只有 BLE 5.0，不支持经典蓝牙，也没有 5 GHz Wi-Fi；BLE 是唯一无线 OTA 通道。
- 同一时刻只支持一个 BLE central：手机连着现有 BLE UART 工具时，PC 无法同时连接。上传前需断开其他 BLE 客户端（设备页会提示）。
- 速率首版保守按 write-with-response 实测，1.34MB 镜像预计 1～4 分钟；实测后可评估启用 write-without-response / 2M PHY。

## 2. 分区与一次性迁移

当前 `my.csv` 只有一个 15MB `factory` 应用分区，没有 `otadata`，无法 OTA。改为双 OTA 槽（16MB Flash）：

| 分区 | 类型/子类型 | 偏移 | 大小 | 说明 |
|---|---|---|---|---|
| nvs | data/nvs | 0x9000 | 0x5000 | 保持原位，设置不丢 |
| otadata | data/ota | 0xE000 | 0x2000 | 启动槽与回滚状态；对齐 PlatformIO 写入的 boot_app0.bin |
| phy_init | data/phy | 0x10000 | 0x1000 | 不变 |
| ota_0 | app/ota_0 | 0x20000 | 0x700000（7MB） | 应用槽 A |
| ota_1 | app/ota_1 | 0x720000 | 0x700000（7MB） | 应用槽 B |

要点：

- 应用分区按 64KB 对齐；单槽 7MB 足够当前 1.34MB 镜像及后续增长。
- 首次必须通过 USB 烧录新的分区表与初始应用（一次即可）；之后 OTA 不再改分区表。
- PlatformIO/Arduino 默认把 `boot_app0.bin` 写到 `0xE000`、把 `firmware.bin` 写到 `0x10000`；本项目在 `platformio.ini` 设置 `board_upload.offset_address = 0x20000` 匹配 `ota_0`，并让 `otadata` 位于默认的 `0xE000`，否则首次 USB 烧录后无法启动。
- 迁移时不要执行全片擦除，否则 NVS 设置丢失；如烧录工具必须擦除，先备份 `0x9000` 起 `0x5000` 字节的 NVS 并恢复。
- 16MB Flash 的剩余空间（约 0xF00000 之后）本方案不使用。
- 应用大小门限：上传端本地检查 + 设备 `START` 检查 `totalSize <= slot_capacity()`；`esp_ota_begin` 只擦除实际需要的扇区。

## 3. 总体结构

```
PC 网页 (Web Bluetooth) ──BLE GATT──▶ ble_link（新增 OTA 服务）
                               │ 回调(C3)只入队
                               ▼
                     OtaService 静态 SPSC ring（16KB）
                               │ 主循环 tick 消费：协议解析 / 状态机 / 流控
                    ┌──────────┴───────────┐
                    ▼                      ▼
           ota_protocol（纯逻辑）   ota_flash（分区/NVS 驱动）
                    │                      │
               ota_boot_guard（纯逻辑）  esp_ota_* API
                               │
                               ▼
                     OTA 页面（LVGL，仅展示状态与点击 Start/Cancel）
```

- BLE 回调（C3 任务）只做：校验 `accepting` 标志 → 将原始写帧封成 `[kind][len][payload]` 推入 ring；不做 Flash、日志、LVGL。
- 主循环 `OtaService::tick(now_ms)` 统一处理 ring、状态迁移、Flash 写、通知发送、超时与重启。
- `ota_protocol`、`ota_boot_guard` 为纯 C++ 放进 `src/domain/`，可直接 host 单测。

## 4. BLE GATT 定义

复用现有 `ble_link.cpp` 中同一个 `BLEServer`，新增一个独立的 OTA 服务（不复用 NUS RX/TX，避免与串口透传混杂）。

所有 UUID 基于 `7e11a000-6b3c-4f5e-9a7d-2c4b6d8e0f00`，末字节区分：

| 角色 | UUID | 属性 | 用途 |
|---|---|---|---|
| OTA Service | `7e11a000-6b3c-4f5e-9a7d-2c4b6d8e0f00` | — | 上传端按服务 UUID 过滤设备 |
| Control | `7e11a000-6b3c-4f5e-9a7d-2c4b6d8e0f01` | Write + Write Without Response | 小命令：查询/开始/结束/中止；普通命令用带响应，仅 `PROBE` 按当前写模式发送 |
| Data | `7e11a000-6b3c-4f5e-9a7d-2c4b6d8e0f02` | Write + Write Without Response | 固件分片 |
| Status | `7e11a000-6b3c-4f5e-9a7d-2c4b6d8e0f03` | Notify | 设备→PC 的响应、ACK、错误 |

- Status 加 `BLE2902`（CCCD），PC 连接后先订阅通知再发命令。
- 广播包加入 OTA Service UUID；设备名仍为 `Exlink`。上传端优先按服务 UUID 扫描，兼容按名称过滤。
- 初始化时调用 `BLEDevice::setMTU(517)`（按 Arduino 3.x 实际接口在创建 server 前设置并核对协商结果）。上传端按自身协商到的 MTU 计算分片，设备侧只限制最大分片。
- 首版 Data 用 write-with-response；Data 特征同时声明 Write Without Response，网页端提供 “Fast mode (write without response)” 开关用于实测对比，不默认开启。

### ble_link 扩展接口

```cpp
// 回调在 BLE 任务上下文执行，只允许入队类操作
using OtaRxSink = void (*)(uint8_t kind, const uint8_t* data, size_t len);
void ble_link::set_ota_rx_sink(OtaRxSink sink);
bool ble_link::ota_notify(const uint8_t* data, size_t len); // 主循环调用
uint32_t ble_link::connection_generation();                // onConnect/onDisconnect 自增
```

`connection_generation()` 让服务无需消费 BleUart 的连接事件，就能判断接收期间是否断过线。

## 5. 协议

多字节整数一律小端序；所有帧都远小于最小 MTU 的 ATT 负载（20 字节），只有 Data 帧随 MTU 增大。

### 5.1 Control（PC→设备）

`[0x4F][cmd:u8][payload...]`，`0x4F` 为魔数 `'O'`。

| cmd | 名称 | payload | 说明 |
|---|---|---|---|
| 0x01 | GET_INFO | 无 | 查询能力；未武装返回 `ERR_NOT_ARMED` |
| 0x02 | START | `totalSize:u32` | 开始会话；总长 6 字节 |
| 0x03 | END | 无 | 数据已全部发送，触发校验与切槽 |
| 0x04 | ABORT | 无 | 中止本次上传并解除武装 |
| 0x05 | GET_STATUS | 无 | 查询状态（始终可用） |
| 0x06 | PROBE | 任意 `N` 字节（0–508），设备忽略内容 | 兼容量探测：用于 Web Bluetooth 探测单次可写负载（见 10 节）；不改状态，回 STATUS |

未知命令、长度不符 → `ERR_BAD_FRAME`，不影响当前状态（Receiving 中只回报错误，不中止）。

### 5.2 Data（PC→设备）

`[offset:u32][len:u16][data:len]`，`1 <= len <= 504`。

- `offset` 为相对镜像起始的字节偏移，必须严格等于设备已写入字节数 `received`；否则报 `ERR_OFFSET` 并中止（不做乱序缓存、不做续传）。
- `len` 必须等于实际 ATT 负载长度减 6；`received + len > total` 报 `ERR_SIZE_MISMATCH`。
- 分片大小由上传端决定，上限 504。Web 上传端拿不到浏览器协商的 MTU，用 `PROBE` 探测出的最大单次可写负载 `P` 计算：`chunk = min(INFO.maxChunk, P - 6)`（探测与计算见 10 节）。chunk < 100 时页面提示速率会很慢。

### 5.3 Status（设备→PC Notify）

`[0x4F][type:u8][code:u8][len:u8][payload...]`；`code=0` 表示成功，否则为错误码。

| type | 名称 | payload（len） | 说明 |
|---|---|---|---|
| 0x81 | INFO | `proto:u8(=1), runningSlot:u8, maxChunk:u16, windowBytes:u16, maxImageSize:u32`（10B） | 设备能力，共 14 字节 |
| 0x82 | ACK | `received:u32`（4B） | 已写入 Flash 的绝对字节数；START 成功也回 ACK(0) |
| 0x83 | DONE | `received:u32`（4B） | 校验通过且启动槽已切换；随后设备重启 |
| 0x84 | ERROR | `received:u32`（4B） | `code` 为错误码，共 8 字节；状态视情况保持或进入 Error |
| 0x85 | STATUS | `state:u8, lastError:u8, received:u32, total:u32`（10B）；PROBE 应答在尾部追加 `echoLen:u16`（共 12B） | GET_STATUS / ABORT / PROBE 应答 |

`state` 数值：`0=Idle, 1=Ready(已武装), 2=Receiving, 3=Done, 4=Error`。

错误码：

| code | 名称 | 含义 |
|---|---|---|
| 0x00 | OK | 成功 |
| 0x01 | NOT_ARMED | 设备未点击 Start（未武装） |
| 0x02 | BAD_STATE | 当前状态不允许该命令 |
| 0x03 | BAD_FRAME | 魔数/长度/命令格式错误 |
| 0x04 | TOO_LARGE | totalSize 为 0 或超过槽容量 |
| 0x05 | FLASH_BEGIN | `esp_ota_begin` 失败 |
| 0x06 | FLASH_WRITE | `esp_ota_write` 失败 |
| 0x07 | FLASH_FINISH | `esp_ota_end` 失败/镜像无效 |
| 0x08 | OFFSET | data offset 与已接收字节不一致 |
| 0x09 | SIZE_MISMATCH | END 时长度不符，或数据超出 totalSize |
| 0x0A | VERIFY | 镜像描述符/项目名校验失败 |
| 0x0B | SET_BOOT | 设置启动分区失败 |
| 0x0C | NVS | 启动回滚记录写入/清除失败 |
| 0x0D | OVERFLOW | ring 溢出（正常窗口下不应出现） |
| 0x0E | INTERNAL | 其他内部错误 |
| 0x0F | TIMEOUT | 会话无进展超时 |

### 5.4 流控（窗口 + 累积 ACK）

- 设备环形缓冲 16KB；协商常量 `windowBytes = 8192`、`ackThreshold = 4096`、`maxChunk = 504`。
- 上传端维护 `acked`（最近 ACK 的 received）和 `nextOffset`。仅当 `nextOffset < acked + windowBytes` 才发送下一片；单片可能使在途量比窗口多出最多 504 字节。
- 设备在把数据从 ring 取出并成功写入 Flash 后才增加 `received`；每当 `received - 上次已发 ACK >= 4096`（或 `received == totalSize`）时发送 ACK(received)。
- ACK 是绝对偏移，丢一个 ACK 不影响正确性（下一个 ACK 覆盖）；上传端窗口等待超时（默认 20s）则报错退出，由用户重试。不断点续传。
- ring 容量 16KB ≥ 8KB 窗口 + 504 字节富余 + 帧头；未武装/非 Receiving 状态回调直接丢弃 Data，不占 ring。ring 满时回调只置溢出标志，主循环发现后中止并报 `ERR_OVERFLOW`。
- 主循环每 tick 最多处理 32 个 ring 记录，避免长时间占用 LVGL 刷新。

### 5.5 通知发送

- 主循环发通知，不在 BLE 回调里发。实现一个“最新待发帧”缓冲：ACK 可被更新值覆盖合并；ERROR/DONE 覆盖旧 ACK；`ota_notify()` 返回 false 时每 50ms 重试，最多 500ms。Done 状态的重启延迟 600ms，给 DONE 重试留时间。
- 通知始终 best-effort；最终一致性由上传端超时、GET_STATUS 和断连/重启感知兜底。

## 6. 设备状态机

```
Idle ──arm()──▶ Ready ──START 成功──▶ Receiving ──END 且全量到达/校验/切槽成功──▶ Done ──600ms──▶ reboot
 ▲                │                     │   │
 │◀──ABORT/120s───┘                     │   └──任意数据/Flash/超时/断连错误──▶ Error
 └──────────────────ABORT / cancel()────┴──────────────────────────────────────────┘
Error ──arm()(重试)──▶ Ready ； Error ──cancel()/ABORT──▶ Idle
```

| 状态 | 进入/退出 | 说明 |
|---|---|---|
| Idle | 初始或取消/超时后 | 未武装；不接收 Data；GET_INFO→ERROR(NOT_ARMED)，GET_STATUS→STATUS，ABORT 返回 STATUS(Idle) |
| Ready | `arm()` 且无待确认启动记录，或无进行中会话 | 武装窗口 120s；`accepting=true`；GET_INFO→INFO；START 参数/Flash 失败时留在 Ready 并回 ERROR；ABORT→Idle |
| Receiving | START 成功，`esp_ota_begin` 成功 | 顺序处理 Data；无进展 30s→Error(TIMEOUT)；START→BAD_STATE；收到 END 时若长度不符→Error(SIZE_MISMATCH)，否则同步执行 finish/校验/切槽 |
| Done | 校验、NVS 记录、切槽全部成功 | 不再接收任何命令；`accepting=false`；发 DONE(total)；600ms 后 `esp_restart()`；取消/离开页面被忽略 |
| Error | 任意中止性错误 | 已 abort Flash、清空 ring、`accepting=false`；保留 `lastError` 和 `received` 供页面显示；GET_STATUS 可用；ABORT 或 `cancel()`→Idle；`arm()` 可重试 |

细则：

- `arm()` 在 Ready/Receiving/Done 或启动确认尚未完成时拒绝；在 Idle/Error 中可用，进入 Ready 时重置计数、错误码、ring、deadline。
- `cancel()`（页面离开/返回）在 Ready/Receiving 时会中止 Flash 并回 Idle；Done 中忽略。页面离开即取消上传，界面需明确提示。
- 断连检测：START 时记录 `connection_generation`；tick 中发现代际变化，Ready 保持武装直到超时，Receiving 立即 abort→Error（不尝试通知），Done 不处理。
- Receiving 的 30s 超时按“最近一次有效进展”（成功写入数据或收到合法控制命令）刷新；上传端窗口机制保证正常传输不会误触发。
- END 处理（同步，主循环内）：检查 `received == total` → `ota_flash::finish()` 校验镜像与 `esp_app_desc_t` → 写 NVS `PendingTrial` 记录（失败→Error(NVS)，不切槽）→ `set_boot_partition(候选槽)`（失败→清除记录→Error(SET_BOOT)）→ 进入 Done。任何失败都不影响当前正在运行的槽。
- 数据路径错误（OFFSET/SIZE/FLASH_WRITE/OVERFLOW/超时）先 abort Flash，再进 Error 并尽量发 ERROR(当前 received)。
- `PROBE` 在任意可连接状态都允许，只消耗 ring、回 STATUS，不触发状态迁移、不写 Flash；Control 帧最大 510 字节（2 字节头 + 508 字节负载），ring 记录上限 3+510=513 字节。

## 7. 启动回滚与确认

不依赖 bootloader 的 Kconfig 回滚：设备自己用 NVS 独立命名空间 `exlink_ota` 记录启动尝试。

```cpp
// 12 字节，OtaBootRecord（domain/ota_boot_guard.h）
uint32_t magic;       // 0x4F544152 "OTAR"
uint8_t  version;     // 1
uint8_t  phase;       // 1 = PendingTrial
uint8_t  candidateSlot; // 0/1
uint8_t  attempts;    // 从候选槽启动的次数
uint8_t  fallbackSlot;  // 0/1
uint8_t  reserved[3];
```

规则（纯函数 `ota_boot_guard_evaluate(rec, runningSlot, kMaxTrialBoots=3)`）：

1. `OtaService::begin()` 最早阶段加载记录并判断：
   - 记录无效/未完成 → 清除（若有）→ 正常启动。
   - `runningSlot != candidateSlot`（已回退或人工切槽）→ 清除记录 → 正常启动，不再尝试候选槽。
   - `runningSlot == candidateSlot`：`attempts++`；若 `attempts > 3` → 将启动槽切回 `fallbackSlot`、清除记录、重启；否则持久化 `attempts` 并启动 10s 确认计时。
2. 确认：候选槽稳定运行 10s 后，先清除 NVS 记录，再调用 `esp_ota_mark_app_valid_cancel_rollback()`（若 API 可用），完成正常启动。确认前 OTA 页不可重新武装（`arm()` 拒绝）。
3. 初始烧录/普通启动没有 PendingTrial 记录，不调用确认计时。
4. 写入记录失败时不得切槽；启动阶段 NVS 异常只记日志并按现有记录或正常启动继续，不阻塞开机。
5. 升级成功后候选槽最多有 4 次启动（attempts 1、2、3 为试验，第 4 次超限）来稳定到确认点；期间崩溃/断电/看门狗重启累计次数，超限自动回退。

注意：`esp_ota_begin` 的镜像校验由 `esp_ota_end` 完成（芯片/镜像完整性）；项目名与版本取自 `esp_app_desc_t`，需与构建注入的 `EXLINK_FW_NAME`/`EXLINK_FW_VERSION` 对齐（实现第一步先核对该 Arduino 工具链实际生成的描述符字段）。

## 8. 代码分层与改动清单

### 新增

| 文件 | 职责 |
|---|---|
| `src/domain/ota_protocol.h/.cpp` | 帧常量、错误码、状态枚举、编解码与长度校验（纯 C++，host 单测） |
| `src/domain/ota_boot_guard.h/.cpp` | `OtaBootRecord`、`evaluate` 决策逻辑（纯 C++，host 单测） |
| `src/drivers/ota_flash.h/.cpp` | 双槽定位、`esp_ota_*` 封装、镜像描述符校验、NVS 启动记录读写、重启；对外只暴露纯类型与 `last_error()` |
| `src/services/ota.h/.cpp` | `OtaService` 单例 `ota()`：ring、状态机、协议处理、流控、超时、启动确认 |
| `src/apps/ota/ota_app.h/.cpp` | OTA 页面（LVGL） |
| `tools/ble_ota_web/index.html`、`app.js`、`style.css` | PC 网页上传端（Web Bluetooth，静态本地页面，纯前端、无外部依赖） |
| `sim/sdl/shim/esp_ota_ops.h` 等 | 仿真用 `esp_ota_*`/描述符/分区 shim（按实际编译需要补齐，sim 编译队列登记与现有机制一致） |
| host 测试 | 在 `tests/host/` 追加协议与启动决策用例并登记进 `run.sh` |

### 修改

| 文件 | 改动 |
|---|---|
| `my.csv` | 换成第 2 节分区表 |
| `src/app/catalog.h` | 增加隐藏应用 `AppId::Ota`（`menu_label=nullptr, menu_slot=-1, icon=nullptr`，不占主菜单 12 格） |
| `src/apps/settings/settings_app.cpp` | 底部提示行改为 “Firmware Update (BLE)” 入口按钮，跳转 OTA 页面；其余卡片不动 |
| `src/drivers/ble_link.h/.cpp` | 同一 server 上创建 OTA 服务/三个特征与 CCCD；MTU 设置；`set_ota_rx_sink`/`ota_notify`/`connection_generation`；Control 始终回调 sink，Data 由服务侧 `accepting` 决定是否入队 |
| `src/shell/app_manager.cpp` / `wiring.cpp` | 注册并 `begin()` OTA 服务（启动确认计时随 `tick` 运行） |
| `sim/sdl/shim/BLEDevice.h`、仿真自检 | 支持 MTU、Notify 捕获、OTA GATT 注入与全流程自检；按需补充 `setMTU` 等桩 |
| `tools/check_layers.py` | 平台头拦截补 `esp_ota_ops.h`、`Update.h` 等，确保仅 drivers 层引用 |
| `src/ui/ui.h/.cpp` | 如页面需要，补一个薄进度条/返回栏 helper；优先直接使用现有 `make_button` 与 LVGL `lv_bar` |

不新增固件或 PC 端第三方依赖：网页端只用浏览器原生 Web Bluetooth / Web Crypto API；本地静态目录用任意静态 HTTP 服务打开即可（如 `python -m http.server`）。

### 关键接口

```cpp
// drivers/ota_flash.h
namespace drivers::ota_flash {
enum class Slot : uint8_t { A = 0, B = 1 };
enum class Error : uint8_t { None, BadArg, NoPartition, TooLarge, BeginFailed, WriteFailed,
                             FinishFailed, InvalidImage, WrongProject, SetBootFailed };
struct ImageInfo { char project[32]; char version[32]; };
bool available();
Slot running_slot();
Slot inactive_slot();
uint32_t slot_capacity();
bool begin(uint32_t total_size);
bool write(const uint8_t* data, size_t len);
bool finish(ImageInfo* info);
Error last_error();
void abort();
bool set_boot_partition(Slot slot);
void restart();
// NVS 启动记录（namespace "exlink_ota"）
bool boot_record_load(domain::OtaBootRecord* out, bool* present, bool* valid);
bool boot_record_save(const domain::OtaBootRecord& rec);
bool boot_record_clear();
} // namespace

// services/ota.h
class Ota {
public:
    void begin();
    void tick(uint32_t now_ms);
    bool arm();      // Idle/Error → Ready
    void cancel();   // 非 Done → Idle
    State state() const;
    uint8_t last_error() const;
    uint32_t received() const;
    uint32_t total() const;
    uint32_t arm_remaining_ms() const; // Ready 倒计时，供 UI
};
Ota& ota();
```

常量集中在 `ota_protocol.h`：`kArmTimeoutMs=120000, kSessionTimeoutMs=30000, kConfirmDelayMs=10000, kMaxTrialBoots=3, kRebootDelayMs=600, kWindowBytes=8192, kRingBytes=16384, kMaxChunk=504, kAckThresholdBytes=4096`。

## 9. UI

- Settings 页底部入口按钮 “Firmware Update (BLE)”；点击 `Navigator::push(AppId::Ota)`。
- OTA 页（全英文，沿用现有字体与配色）：
  - 顶栏标题 `BLE OTA` + 返回。
  - 当前版本行 `Current: vX.Y.Z`。
  - 状态文案与进度条 `lv_bar`（0–1000 千分比，无动画）；字节计数 `received / total`。
  - Idle：提示 `Press Start, then open the PC updater page within 120 s.`；按钮 `Start Update`、`Back`。
  - Ready：`Waiting for uploader... 87s`（每秒刷新剩余时间）；按钮 `Cancel`。
  - Receiving：显示百分比、速率不必在 MCU 计算；提示 `Keep the page open. Leaving cancels the upload.`；按钮 `Cancel`。
  - Done：`Update verified. Restarting...`；禁用返回与按钮。
  - Error：按错误码映射短文案（如 `Image verify failed` / `Upload interrupted` / `Flash write failed` / `Device not armed` 等）+ `code 0x..`；按钮 `Retry`、`Back`。
- `onEnter` 只刷新；`onLoop` 约 100ms 刷新一次文本与进度，不重复创建控件；`onExit` 调 `ota().cancel()`（Done 中忽略）。
- 页面不提供文件选择、参数配置或新设置项；武装窗口只在进入本页并点击 Start 后开启，离开即取消。

## 10. PC 网页上传端 `tools/ble_ota_web/`

### 10.1 可行性边界

- 浏览器侧走 **Web Bluetooth API**，直接使用 PC 的 BLE 适配器（Windows 10/11、macOS、Linux 的 Chrome / Edge 桌面版）；不经过串口或额外 App。
- Web Bluetooth 只在安全上下文可用：本地启动 `python -m http.server 8000 --directory tools/ble_ota_web`，浏览器打开 `http://localhost:8000`；直接双击 `file://` 不行。也可以用任意 HTTPS 静态托管，页面不向服务器上传固件。
- `navigator.bluetooth.requestDevice()` 必须由用户点击触发，浏览器会弹设备选择框，页面不能自动连接；设备需在广播中带 OTA Service UUID。
- 网页可用的 GATT 操作：连接、服务/特征发现、订阅通知（`startNotifications` + `characteristicvaluechanged`）、`writeValueWithResponse`、`writeValueWithoutResponse`；断开事件 `gattserverdisconnected`。
- **Web Bluetooth 不暴露协商后的 ATT MTU**，各平台/浏览器对长写和 without-response 分片处理不一致；因此协议增加 `PROBE`，由网页实测当前写模式下的最大单次可写负载，再定 Data 分片。首版默认 write-with-response，页面提供 “Fast mode (write without response)” 开关，仅在上板实测更快且稳定后使用。
- 浏览器不支持时（Firefox / Safari / 浏览器禁用蓝牙 / PC 无 BLE 适配器）页面直接给出不支持提示，不提供降级通道。

### 10.2 页面与操作流程

1. 启动本地静态服务并打开页面（建议 Chrome / Edge）。
2. 点击 **Connect device** → 浏览器选择框按 OTA Service UUID 过滤设备；连接后订阅 Status 通知，`GET_STATUS` 显示当前状态。设备尚未武装时页面提示 “Click 'Start Update' on the device now”。
3. 点击 **选择固件** 读取本地 `.bin` 文件（`<input type=file>` + `arrayBuffer()`）：校验非空、首字节 0xE9，显示大小与 SHA-256（`crypto.subtle.digest`，仅本地展示，不发送）。文件大小是否超限待收到 INFO 后校验。
4. 页面每秒 `GET_INFO` 直到设备回 INFO（说明设备已点击 Start 并处于 Ready 武装窗口；设备回 `ERROR(NOT_ARMED)` 则继续提示）。拿到 `maxChunk / windowBytes / maxImageSize` 后校验镜像大小。
5. 选择写模式后运行 `PROBE`（见 10.3）确定 `P` 与 `chunk`，页面显示 “probed write payload P bytes, chunk C bytes”。若 P 过小（chunk < 100）给出醒目的慢速警告；若连最小探测帧都失败则报错，不允许开始。
6. 点击 **Start upload** → 发 `START(totalSize)`，等 `ACK(0)`；收到 ERROR 则按错误码提示。
7. 数据循环发送 Data 帧，窗口与 ACK 规则同 5.4：通知回调更新 `acked`，仅当 `nextOffset < acked + windowBytes` 才发下一片；数据发送用等待 `writeValueWithResponse` 的 Promise（或 `writeValueWithoutResponse`）串行驱动，窗口等待超时 20s 报错。收到 `ERROR`、GATT 写异常或断开事件立即中止上传并显示原因；重新上传需按设备页面提示点 Retry/Start 再点页面 Start upload（不续传、不自动盲目重发）。
8. 全部数据发送完成 → 发 `END` → 等待 `DONE(total)`（超时 60s，覆盖校验、切槽和通知重试）→ 页面显示成功和 “Device is restarting. Wait for boot and check the version.”；设备重启导致断开属正常。
9. 进度显示百分比、已发/总字节、速率、预计剩余时间；页面支持取消/重置回未连接状态。错误信息包括设备错误码、已写入字节与当前阶段。

### 10.3 分片探测（PROBE）

Web Bluetooth 拿不到 MTU，用无害的 `PROBE` 命令实测：

- 探测帧为 `[0x4F][0x06][N 字节填充]`，总长 `2+N`，最大 510 字节；设备不改状态，回复 STATUS（`OK`）并在负载末尾回显实际收到的整帧长度 `echoLen:u16`。网页要求 `echoLen == 本次发送长度` 才认可该探测结果，避免写入被按 MTU 静默截断后仍误判通过。为让无响应模式也能实测，Control 特征同时声明 Write Without Response；`PROBE` 按当前写模式发送（带响应用 `writeValueWithResponse`，无响应用 `writeValueWithoutResponse`），其余控制命令始终带响应。
- 用当前写模式依次尝试总帧长 `[510, 244, 128, 64, 32, 20]`（`N = 总帧长 - 2`）；用 `writeValueWithResponse` 或 `writeValueWithoutResponse` 发送并等待本次请求返回、且收到对应 STATUS 通知，才算该长度可用；首个成功的长度记为 `P`，`chunk = min(maxChunk, P - 6)`。若都失败则报错。
- 切换写模式（with-response ↔ without-response）后重新探测；写带响应模式若浏览器自动执行 GATT 长写，`PROBE` 510 也应成功，此时 chunk 可达 504；若平台拒绝长写，则自动落到平台允许的较小分片。
- 探测只使用 Control 特征，不发送 Data，不触发 Flash 擦写。实现时可给探测加短超时（如 1.5s）并逐个长度尝试，避免过长的失败等待。
- 探测结果仅反映当前 PC + 浏览器 + 适配器 + 连接的实际能力，不缓存跨会话结果。

### 10.4 实现约束

- 纯静态前端：`index.html`、`app.js`、`style.css`，无构建工具、无 CDN、无外部网络请求；界面文案英文即可，风格简洁。
- 所有 GATT 写/通知等待、超时、取消必须用 Promise/状态机清晰管理，防止断开后悬挂；页面刷新或关闭标签页时尽力断开（`device.gatt.disconnect()`）。
- 不依赖设备端 `ble_link` 暴露浏览器相关细节；协议仍按第 5 节二进制帧实现，网页端与仿真自检注入的帧完全一致。
- Web Bluetooth 的 `writeValueWithoutResponse` 在部分平台可能受 MTU 限制或在拥塞时丢包由窗口/超时兜底；首版不默认开启。

## 11. 实施顺序

1. **构建与分区基线**：改 `my.csv`；核对 Arduino 3.x 生成的 `esp_app_desc_t.project_name/version` 与构建宏对齐方式，确定 `EXLINK_FW_NAME`/`EXLINK_FW_VERSION` 注入；`pio run -e esp32s3` 通过；USB 一次迁移后确认运行分区为 `ota_0`、`inactive_slot()` 指向 `ota_1`、NVS 设置保留。
2. **纯逻辑**：`ota_protocol`、`ota_boot_guard` 与 host 单测（编解码、边界长度、offset、状态错误码、回滚决策矩阵）。
3. **Flash 驱动与仿真桩**：`ota_flash` + `sim/sdl/shim` OTA 桩；仿真器/自检可跑通驱动层读写与槽位切换。
4. **BLE GATT + OtaService**：扩展 `ble_link`、注册服务、状态机与流控；仿真自检经 `BLEDevice` shim 注入 GATT 写覆盖成功/错误/断连路径。
5. **UI**：Settings 入口与 OTA 页面；仿真截图验证各状态文案与按钮行为。
6. **PC 网页与上板**：`tools/ble_ota_web/`（Web Bluetooth 页面）；在 Chrome / Edge 上真机完整上传、重启、版本核对；核对 PROBE 探测结果、量测 write-with-response 与 write-without-response 的耗时，决定默认模式。仿真自检可额外用脚本按网页端相同帧序列注入 shim，验证探测/上传流程。
7. **回滚与异常实测**：错误镜像/截断/断连/传输中断电/切槽后断电重启累计回退/确认后清除记录；回归 BLE UART 与设置保存。
8. **收尾**：更新 `变更.md`，运行构建、host 测试、`verify.sh`、分层检查与独立代码审查；真机结果如实记录。

## 12. 验证与验收

| 层级 | 用例 | 期望 |
|---|---|---|
| Host 单测 | 帧编解码/长度/魔数；状态命令矩阵；错误码映射；PROBE 任意状态不改状态 | 全部通过 |
| Host 单测 | 回滚决策：无记录、无效记录、候选槽第 1/2/3/4 次启动、已回退启动 | 决策与清除/切换动作正确 |
| 仿真 | 正常上传（chunk 244 与 504，跨 4096 阈值、尾片） | 进度、ACK、DONE、写入槽正确 |
| 仿真 | offset 错/超长/截断 END/中途 ABORT/断连/ring 满/未武装写入 | 进入正确 Error 或保持，不切启动槽 |
| 仿真 | PROBE 帧（含最大 510 字节、0 字节负载、超长拒绝） | 回 STATUS 且不改状态/不擦写 Flash |
| 仿真 | 仿真器自检原有 47 项与截图回归 | 无回归 |
| 真机 | 正常升级 | 上传成功→自动重启→新版本运行；启动 10s 后确认记录清除 |
| 真机 | 错误/截断/项目名不符镜像；上传中断连；传输中断电 | 旧固件仍可启动，NVS 设置保留 |
| 真机 | 切槽后新固件在确认前反复崩溃/断电 | 第 4 次启动自动回退旧槽并稳定启动 |
| 真机 | 未点击 Start 时 PC 尝试 GET_INFO/START | 返回 NOT_ARMED，不擦写 Flash |
| 网页 | Chrome / Edge 在 `http://localhost` 连接、订阅通知、PROBE 探测、完整上传 | 全流程成功，重启后版本正确 |
| 网页 | 探测长度阶梯、写模式切换、断开/出错提示、非 Chromium 浏览器不支持提示 | 行为符合 10.2 / 10.3，不误导用户 |
| 真机 | Start 后 120s 不开始；Receiving 无进展 30s | 回 Idle / Error(TIMEOUT)，Flash 已中止 |
| 真机 | OTA 后 BLE UART 收发与 NVS 设置 | 行为与升级前一致 |
| 真机 | 速率与稳定性 | 记录 MTU、chunk、模式、总耗时；无看门狗复位/丢包 |

验收标准：上述真机项通过，PC 网页通过本地静态服务打开后用浏览器完成升级，失败路径始终保留可启动的旧固件，固件构建/仿真/单测/分层检查/独立审查全部通过。

## 13. 风险与待确认

- **安全等级**：首版无签名/配对加密，仅靠“物理可达 + 设备点击 + 120s 窗口 + 单连接”限制；武装成功后的连接方可在窗口内刷入任何合法 ESP32-S3 同项目镜像。若发布前要求防篡改，需二期加入 ECDSA 签名清单（设备内置公钥、镜像+版本号签名、拒绝旧版本回滚），会延长工期。
- **Web Bluetooth 限制**：仅桌面 Chromium（Chrome / Edge）支持；必须 localhost 或 HTTPS 且由用户手势触发设备选择；不暴露 MTU，靠 PROBE 实测分片，跨平台/浏览器可能需要更小分片，慢到不可接受时再评估备用通道（Wi-Fi AP 网页上传或启用 WRITE_NR/2M PHY）。部分企业策略或系统蓝牙设置可能禁用 Web Bluetooth。
- **速率**：BLE 实测耗时需上板确认；若用户无法接受分钟级升级，可回到 Wi-Fi AP 网页上传方案或启用 WRITE_NR/2M PHY。
- **工具链描述符对齐**：`esp_app_desc_t` 的 project/version 来源以实际 Arduino 3.x 构建为准（实施第 1 步验证）。
- **单连接占用**：手机 BLE UART 连接期间无法 PC 上传，需用户先断开手机侧连接。
- **一次性迁移**：改分区表必须 USB 重烧并保留 NVS，不能纯 OTA 从旧版跨过来。
