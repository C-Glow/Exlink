#pragma once

/**
 * 后台常驻服务装配。
 * 抽出来是为了让固件入口与 PC 仿真器共用一份装配逻辑：两处各写一遍
 * "注册谁、按什么顺序 begin"，迟早会漂移成两份真相源。
 */
namespace shell {
namespace wiring {

/** 注册常驻服务并启动（begin 均为非阻塞）。 */
void init_services();

} // namespace wiring
} // namespace shell
