#include "domain/ota_protocol.h"

#include "check.h"
using namespace domain::ota;

void test_ota_protocol_control_parse() {
    const uint8_t getInfo[] = {0x4F, 0x01};
    ControlView v{};
    CHECK(parse_control(getInfo, sizeof(getInfo), &v));
    CHECK(v.cmd == Command::kGetInfo && v.payloadLen == 0);

    // PROBE：0 字节与 508 字节 payload 都合法，509 字节非法。
    const uint8_t probeMin[] = {0x4F, 0x06};
    CHECK(parse_control(probeMin, sizeof(probeMin), &v));
    CHECK(v.cmd == Command::kProbe && v.payloadLen == 0);
    uint8_t probeMax[kMaxFrameBytes] = {0x4F, 0x06};
    CHECK(parse_control(probeMax, sizeof(probeMax), &v));
    CHECK(v.payloadLen == kMaxControlPayload && v.payload == probeMax + 2);
    uint8_t tooBig[kMaxFrameBytes + 1] = {0x4F, 0x06};
    CHECK(!parse_control(tooBig, sizeof(tooBig), &v));

    const uint8_t badMagic[] = {0x00, 0x01};
    CHECK(!parse_control(badMagic, sizeof(badMagic), &v));
    const uint8_t badCmd[] = {0x4F, 0x07};
    CHECK(!parse_control(badCmd, sizeof(badCmd), &v));
    CHECK(!parse_control(getInfo, 1, &v));
    CHECK(!parse_control(nullptr, 2, &v));
}

void test_ota_protocol_data_parse() {
    uint8_t buf[6 + kMaxChunk] = {};
    write_u32(buf, 0x12345678u);
    write_u16(buf + 4, kMaxChunk);
    DataView v{};
    CHECK(parse_data(buf, (uint16_t)sizeof(buf), &v));
    CHECK(v.offset == 0x12345678u && v.len == kMaxChunk && v.data == buf + 6);

    // len 字段与真实长度不符。
    uint8_t shortBuf[7] = {};
    write_u16(shortBuf + 4, 2);
    CHECK(!parse_data(shortBuf, sizeof(shortBuf), &v));
    write_u16(shortBuf + 4, 1);
    CHECK(parse_data(shortBuf, sizeof(shortBuf), &v));

    uint8_t zero[7] = {};
    write_u16(zero + 4, 0);
    CHECK(!parse_data(zero, sizeof(zero), &v));
    uint8_t over[6 + kMaxChunk + 1] = {};
    write_u16(over + 4, kMaxChunk + 1);
    CHECK(!parse_data(over, (uint16_t)sizeof(over), &v));
    CHECK(!parse_data(buf, 6, &v));
    CHECK(!parse_data(buf, 5, &v));
}

void test_ota_protocol_encode() {
    uint8_t out[16] = {};
    ImageInfo info{};
    info.runningSlot = 1;
    info.maxImageSize = 0x700000u;
    uint16_t n = encode_info(out, sizeof(out), info);
    CHECK(n == 10);
    CHECK(out[0] == kProtoVersion && out[1] == 1);
    CHECK(read_u16(out + 2) == 504 && read_u16(out + 4) == 8192);
    CHECK(read_u32(out + 6) == 0x700000u);

    n = encode_status(out, sizeof(out), State::kReceiving, Error::kOk, 1234, 4096);
    CHECK(n == 10);
    CHECK(out[0] == 2 && out[1] == 0);
    CHECK(read_u32(out + 2) == 1234 && read_u32(out + 6) == 4096);

    // PROBE 响应回显固件实际收到的整帧长度，网页用来识别按 MTU 静默截断的写入。
    n = encode_probe_status(out, sizeof(out), State::kReceiving, Error::kOk, 1234, 4096, 510);
    CHECK(n == 12);
    CHECK(out[0] == 2 && out[1] == 0 && read_u32(out + 2) == 1234 && read_u32(out + 6) == 4096);
    CHECK(read_u16(out + 10) == 510);
    CHECK(encode_probe_status(out, 11, State::kIdle, Error::kOk, 0, 0, 20) == 0);

    n = encode_ack(out, sizeof(out), 0xDEADBEEFu);
    CHECK(n == 4 && read_u32(out) == 0xDEADBEEFu);
    CHECK(encode_info(out, 9, info) == 0);
    CHECK(encode_status(out, 9, State::kIdle, Error::kOk, 0, 0) == 0);
    CHECK(encode_ack(out, 3, 0) == 0);
}

void test_ota_protocol_header() {
    const uint8_t good[] = {0xE9, 0x12};
    const uint8_t bad[] = {0x00};
    CHECK(is_image_header_valid(good, sizeof(good)));
    CHECK(!is_image_header_valid(bad, sizeof(bad)));
    CHECK(!is_image_header_valid(good, 0));
    CHECK(!is_image_header_valid(nullptr, 1));
    CHECK(is_valid_command(0x01) && is_valid_command(0x06));
    CHECK(!is_valid_command(0x00) && !is_valid_command(0x07));
}

void test_ota_protocol() {
    test_ota_protocol_control_parse();
    test_ota_protocol_data_parse();
    test_ota_protocol_encode();
    test_ota_protocol_header();
}
