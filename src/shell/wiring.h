#pragma once

/**
 * @file wiring.h
 * @brief 后台常驻服务装配。
 *
 * 固件入口与 PC 仿真器共用同一份注册与启动顺序，避免两处实现发生漂移。
 */
namespace shell {
namespace wiring {

/** @brief 注册常驻服务并启动；begin 均为非阻塞。 */
void init_services();

} // namespace wiring
} // namespace shell
