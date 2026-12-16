#pragma once
#include <cstdint>

/**
 * @file spsc_ring.h
 * @brief 单生产者单消费者的定长环形缓冲。
 *
 * 用于 BLE 协议栈任务入队、主循环任务出队转发：协议栈回调不能阻塞在 UART 上。
 * 无锁前提是严格只有一个生产者、一个消费者：head_ 仅由生产者写，
 * tail_ 仅由消费者写。
 */
namespace domain {

/** @brief 单生产者单消费者环形缓冲。 */
class SpscRing {
public:
    /**
     * @brief 绑定外部存储。
     * @param storage 缓冲区存储，生命周期由调用方保证。
     * @param cap 存储容量（字节）；0 按 1 处理。
     */
    SpscRing(uint8_t* storage, uint32_t cap) : buf_(storage), cap_(cap ? cap : 1) {}

    /**
     * @brief 生产者入队一帧数据。
     * @param data 待写入数据。
     * @param len 数据长度（字节）。
     * @return 空间不足时整帧丢弃并返回 false。
     *
     * 只写入完整帧，避免半帧导致对端收到乱码。
     */
    bool push(const uint8_t* data, uint32_t len) {
        if (!data || len == 0) return false;
        uint32_t head = head_;
        uint32_t tail = tail_;
        uint32_t used = head - tail;
        if (used + len > cap_) return false;
        for (uint32_t i = 0; i < len; i++) {
            buf_[(head + i) % cap_] = data[i];
        }
        // 先写数据再更新 head_，避免消费者读到未写完的槽位。
        head_ = head + len;
        return true;
    }

    /**
     * @brief 消费者取出数据。
     * @param out 输出缓冲区。
     * @param cap 输出缓冲区容量（字节）。
     * @return 实际取出的字节数，少于 cap 表示队列已空。
     */
    uint32_t pop(uint8_t* out, uint32_t cap) {
        if (!out || cap == 0) return 0;
        uint32_t head = head_;
        uint32_t tail = tail_;
        uint32_t used = head - tail;
        if (used == 0) return 0;
        uint32_t n = used < cap ? used : cap;
        for (uint32_t i = 0; i < n; i++) {
            out[i] = buf_[(tail + i) % cap_];
        }
        tail_ = tail + n;
        return n;
    }

    /** @brief 当前已用字节数。 */
    uint32_t size() const { return head_ - tail_; }
    /** @brief 缓冲容量（字节）。 */
    uint32_t capacity() const { return cap_; }
    /** @brief 丢弃全部未读数据。 */
    void clear() { tail_ = head_; }

private:
    uint8_t* buf_;
    uint32_t cap_;
    volatile uint32_t head_ = 0;   ///< 仅生产者写
    volatile uint32_t tail_ = 0;   ///< 仅消费者写
};

} // namespace domain
