#pragma once
/**
 * @file sim_ota_test.h
 * @brief 仿真器 OTA 端到端自检脚本（--ota-selftest）。
 *
 * 通过 BLE shim 按真实协议注入 GET_INFO / START / Data / END，
 * 验证 ring、流控、Flash 写入、启动槽切换与重启请求。
 */
namespace sim_ota_test {

/** @brief 每帧调用，推进脚本状态机。 */
void tick(int frame);
/** @brief 脚本是否已完成且全部断言通过。 */
bool passed();
/** @brief 脚本是否已结束（无论成功失败）。 */
bool finished();

} // namespace sim_ota_test
