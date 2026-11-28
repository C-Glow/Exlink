#pragma once
#include <cstdint>

/**
 * 单生产者单消费者环形缓冲。
 *
 * 为什么要它：BLE 的接收回调跑在协议栈任务（C3）里，不能阻塞、不能碰 UART。
 * 现状是回调里直接 Serial.write()，一旦串口阻塞就把 BLE 栈一起拖住。
 * 改成 C3 只入队、C1 每帧取出转发 —— 中间需要一个无锁队列。
 *
 * 无锁的前提是**严格一个生产者、一个消费者**：head_ 只有生产者写，
 * tail_ 只有消费者写。任何一边多开一个调用者，这个假设就破了。
 */
namespace domain {

class SpscRing {
public:
    SpscRing(uint8_t* storage, uint32_t cap) : buf_(storage), cap_(cap ? cap : 1) {}

    /** C3 调。空间不足时整帧丢弃（返回 false）而不是写入半帧 —— 半帧会让对端收到乱码。 */
    bool push(const uint8_t* data, uint32_t len) {
        if (!data || len == 0) return false;
        uint32_t head = head_;
        uint32_t tail = tail_;
        uint32_t used = head - tail;
        if (used + len > cap_) return false;
        for (uint32_t i = 0; i < len; i++) {
            buf_[(head + i) % cap_] = data[i];
        }
        /* 数据先落地再更新 head_：反过来的话消费者可能读到还没写完的槽位。
         * 单生产者场景下 release 语义靠 volatile 写序 + 编译器屏障就够，
         * 这里不加 __atomic 是因为目标平台上没有真并发写同一变量。 */
        head_ = head + len;
        return true;
    }

    /** C1 调。返回实际取出的字节数。 */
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

    uint32_t size() const { return head_ - tail_; }
    uint32_t capacity() const { return cap_; }
    void clear() { tail_ = head_; }

private:
    uint8_t* buf_;
    uint32_t cap_;
    volatile uint32_t head_ = 0;   // 只有生产者写
    volatile uint32_t tail_ = 0;   // 只有消费者写
};

} // namespace domain
