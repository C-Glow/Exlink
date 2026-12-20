#include "domain/ota_protocol.h"

namespace domain {
namespace ota {

uint16_t read_u16(const uint8_t* p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

uint32_t read_u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

void write_u16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}

void write_u32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

bool is_valid_command(uint8_t cmd) {
    return cmd >= (uint8_t)Command::kGetInfo && cmd <= (uint8_t)Command::kProbe;
}

bool parse_control(const uint8_t* data, uint16_t len, ControlView* out) {
    if (!data || !out || len < 2 || len > kMaxFrameBytes) return false;
    if (data[0] != kFrameMagic) return false;
    if (!is_valid_command(data[1])) return false;
    out->cmd = (Command)data[1];
    out->payload = data + 2;
    out->payloadLen = (uint16_t)(len - 2);
    return true;
}

bool parse_data(const uint8_t* data, uint16_t len, DataView* out) {
    if (!data || !out || len < 7 || len > kMaxFrameBytes) return false;
    uint16_t n = read_u16(data + 4);
    if (n == 0 || n > kMaxChunk) return false;
    if ((uint16_t)(6 + n) != len) return false;
    out->offset = read_u32(data);
    out->len = n;
    out->data = data + 6;
    return true;
}

bool is_image_header_valid(const uint8_t* data, uint16_t len) {
    return data && len > 0 && data[0] == kImageMagic;
}

uint16_t encode_info(uint8_t* out, uint16_t cap, const ImageInfo& info) {
    if (!out || cap < 10) return 0;
    out[0] = kProtoVersion;
    out[1] = info.runningSlot;
    write_u16(out + 2, info.maxChunk);
    write_u16(out + 4, info.windowBytes);
    write_u32(out + 6, info.maxImageSize);
    return 10;
}

uint16_t encode_status(uint8_t* out, uint16_t cap, State state, Error lastError,
                       uint32_t received, uint32_t total) {
    if (!out || cap < 10) return 0;
    out[0] = (uint8_t)state;
    out[1] = (uint8_t)lastError;
    write_u32(out + 2, received);
    write_u32(out + 6, total);
    return 10;
}

uint16_t encode_ack(uint8_t* out, uint16_t cap, uint32_t received) {
    if (!out || cap < 4) return 0;
    write_u32(out, received);
    return 4;
}

uint16_t encode_probe_status(uint8_t* out, uint16_t cap, State state, Error lastError,
                             uint32_t received, uint32_t total, uint16_t echoedLen) {
    if (cap < 12) return 0;
    if (encode_status(out, cap, state, lastError, received, total) != 10) return 0;
    write_u16(out + 10, echoedLen);
    return 12;
}

uint16_t encode_done(uint8_t* out, uint16_t cap, uint32_t received) {
    return encode_ack(out, cap, received);
}

uint16_t encode_error(uint8_t* out, uint16_t cap, uint32_t received) {
    return encode_ack(out, cap, received);
}

} // namespace ota
} // namespace domain
