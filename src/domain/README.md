# `src/domain/` —— 纯计算层

规则：**不 include 任何平台头**（没有 `<Arduino.h>`、`<Wire.h>`、`<lvgl.h>`、`esp_*.h`、`driver/*.h`）。
`tools/check_layers.py` 的 R2 会把这条钉死。

好处是这些文件可以用本机 clang 直接编译成 host 单测，不需要板子、不需要仿真器：

```bash
clang++ -std=c++17 -I src -o /tmp/t tests/host/test_ina.cpp src/domain/ina_convert.cpp
```

现有内容：

| 文件 | 职责 |
|---|---|
| `units.h` | 单位换算（mV→V、µA→A、W） |
| `ina_sample.h` | INA226 一次测量的数值结果（含真实 `dt`） |
| `ina_convert.h/.cpp` | 原始寄存器值 → `InaSample`；过流归零规则 |
| `freq_measure.h` | 脉冲计数 → 频率（窗口是参数，不是魔法数 8） |
| `fmt.h/.cpp` | 数值 → 展示文本（几位小数属 UI 决策，从服务层搬来） |
| `every.h` | 节流闸，时钟由调用方传入，可单测 |
| `menu_model.h` | 主菜单几何，App 与布局测试同源 |
| `spsc_ring.h` | 单生产者单消费者环形缓冲（BLE C3 → C1） |
