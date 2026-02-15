// test/unit_tests.cpp
// Unit tests for EV5 telemetry system components

#include <Arduino.h>
#include <unity.h>
#include "ring_buffer.h"
#include "telemetry_protocol.h"

// test ring buffer
void test_ring_buffer_push_pop() {
    RingBuffer<uint32_t, 8> buffer;
    
    // test push
    TEST_ASSERT_TRUE(buffer.push(100));
    TEST_ASSERT_TRUE(buffer.push(200));
    TEST_ASSERT_TRUE(buffer.push(300));
    
    // test size
    TEST_ASSERT_EQUAL(3, buffer.size());
    
    // test pop
    uint32_t value;
    TEST_ASSERT_TRUE(buffer.pop(value));
    TEST_ASSERT_EQUAL(100, value);
    
    TEST_ASSERT_TRUE(buffer.pop(value));
    TEST_ASSERT_EQUAL(200, value);
    
    TEST_ASSERT_EQUAL(1, buffer.size());
}

void test_ring_buffer_overflow() {
    RingBuffer<uint8_t, 4> buffer;
    
    // fill buffer
    TEST_ASSERT_TRUE(buffer.push(1));
    TEST_ASSERT_TRUE(buffer.push(2));
    TEST_ASSERT_TRUE(buffer.push(3));
    
    // buffer should be full (size-1 = 3 items max)
    TEST_ASSERT_FALSE(buffer.push(4));
    TEST_ASSERT_TRUE(buffer.is_full());
}

void test_ring_buffer_underflow() {
    RingBuffer<uint8_t, 4> buffer;
    
    uint8_t value;
    TEST_ASSERT_FALSE(buffer.pop(value));
    TEST_ASSERT_TRUE(buffer.is_empty());
}

void test_ring_buffer_wrap() {
    RingBuffer<uint8_t, 4> buffer;
    
    // fill and drain multiple times (tests wraparound)
    for (int cycle = 0; cycle < 3; cycle++) {
        buffer.push(1);
        buffer.push(2);
        buffer.push(3);
        
        uint8_t value;
        buffer.pop(value);
        TEST_ASSERT_EQUAL(1, value);
        buffer.pop(value);
        TEST_ASSERT_EQUAL(2, value);
        buffer.pop(value);
        TEST_ASSERT_EQUAL(3, value);
    }
    
    TEST_ASSERT_TRUE(buffer.is_empty());
}

// test telemetry packet
void test_telemetry_packet_checksum() {
    TelemetryPacket pkt;
    memset(&pkt, 0, sizeof(pkt));
    
    pkt.timestamp_ms = 12345;
    pkt.battery_voltage = 3850;  // 385.0V
    pkt.motor_rpm = 5000;
    
    pkt.checksum = calc_checksum(&pkt);
    
    // verify checksum is non-zero
    TEST_ASSERT_NOT_EQUAL(0, pkt.checksum);
    
    // corrupt packet
    pkt.motor_rpm = 6000;
    
    // checksum should no longer match
    uint8_t recalc = calc_checksum(&pkt);
    TEST_ASSERT_NOT_EQUAL(pkt.checksum, recalc);
}

void test_telemetry_packet_size() {
    // ensure packet is exactly 71 bytes
    TEST_ASSERT_EQUAL(71, sizeof(TelemetryPacket));
}

void test_telemetry_packet_pack_unpack() {
    TelemetryPacket pkt;
    pkt.battery_voltage = 3852;  // 385.2V in fixed-point
    
    // convert to float
    float voltage = pkt.battery_voltage / 10.0f;
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 385.2f, voltage);
    
    // convert back
    pkt.battery_voltage = (uint16_t)(voltage * 10.0f);
    TEST_ASSERT_EQUAL(3852, pkt.battery_voltage);
}

void test_state_flags() {
    TelemetryPacket pkt;
    pkt.state_flags = 0;
    
    // set rtd flag
    pkt.state_flags |= FLAG_RTD;
    TEST_ASSERT_TRUE(is_rtd(&pkt));
    
    // set drive mode to sport (2)
    pkt.state_flags |= (2 << 5);
    TEST_ASSERT_EQUAL(2, get_drive_mode(&pkt));
    
    // clear rtd
    pkt.state_flags &= ~FLAG_RTD;
    TEST_ASSERT_FALSE(is_rtd(&pkt));
}

// test fixed-point arithmetic
void test_fixed_point_scaling() {
    // voltage: scale by 10
    float voltage = 385.2f;
    uint16_t packed = (uint16_t)(voltage * 10.0f);
    TEST_ASSERT_EQUAL(3852, packed);
    
    float unpacked = packed / 10.0f;
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 385.2f, unpacked);
}

void test_fixed_point_range() {
    // ensure uint16 can hold our ranges
    
    // voltage: 0-600V, scale 10 → 0-6000
    TEST_ASSERT_TRUE(6000 < 65535);
    
    // current: -1000 to +1000A, scale 10, offset 10000 → 0-20000
    TEST_ASSERT_TRUE(20000 < 65535);
    
    // rpm: 0-20000
    TEST_ASSERT_TRUE(20000 < 65535);
}

void test_fixed_point_precision() {
    // voltage: 0.1V precision
    float v1 = 385.1f;
    float v2 = 385.2f;
    
    uint16_t p1 = (uint16_t)(v1 * 10.0f);
    uint16_t p2 = (uint16_t)(v2 * 10.0f);
    
    TEST_ASSERT_EQUAL(3851, p1);
    TEST_ASSERT_EQUAL(3852, p2);
    TEST_ASSERT_NOT_EQUAL(p1, p2);  // distinguishable
}

// test can message parsing (mock)
struct MockCANMessage {
    uint16_t id;
    uint8_t len;
    uint8_t data[8];
};

void test_can_message_parse_voltage() {
    MockCANMessage msg;
    msg.id = 0x123;
    msg.len = 8;
    
    // encode voltage = 385.2V (scale 0.1)
    uint16_t raw = (uint16_t)(385.2f * 10.0f);  // 3852
    msg.data[0] = raw & 0xFF;         // LSB
    msg.data[1] = (raw >> 8) & 0xFF;  // MSB
    
    // decode (little-endian)
    uint16_t decoded = msg.data[0] | (msg.data[1] << 8);
    TEST_ASSERT_EQUAL(3852, decoded);
    
    float voltage = decoded / 10.0f;
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 385.2f, voltage);
}

void test_can_message_parse_signed() {
    MockCANMessage msg;
    
    // encode current = -50.0A (scale 0.1, offset -1000)
    int16_t raw = (int16_t)((-50.0f - (-1000.0f)) * 10.0f);  // 9500
    msg.data[0] = raw & 0xFF;
    msg.data[1] = (raw >> 8) & 0xFF;
    
    // decode
    uint16_t unsigned_val = msg.data[0] | (msg.data[1] << 8);
    int16_t signed_val = (int16_t)unsigned_val;
    
    float current = (signed_val / 10.0f) + (-1000.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.1f, -50.0f, current);
}

// test bit extraction
uint32_t extract_bits_test(const uint8_t* data, uint8_t start_bit, uint8_t length) {
    uint32_t result = 0;
    
    for (uint8_t i = 0; i < length; i++) {
        uint8_t bit_pos = start_bit + i;
        uint8_t byte_pos = bit_pos / 8;
        uint8_t bit_in_byte = bit_pos % 8;
        
        if (data[byte_pos] & (1 << bit_in_byte)) {
            result |= (1 << i);
        }
    }
    
    return result;
}

void test_bit_extraction() {
    uint8_t data[8] = {0xFF, 0x00, 0xAA, 0x55, 0x00, 0x00, 0x00, 0x00};
    
    // extract bits 0-7 (byte 0)
    uint32_t val = extract_bits_test(data, 0, 8);
    TEST_ASSERT_EQUAL(0xFF, val);
    
    // extract bits 8-15 (byte 1)
    val = extract_bits_test(data, 8, 8);
    TEST_ASSERT_EQUAL(0x00, val);
    
    // extract bits 16-23 (byte 2)
    val = extract_bits_test(data, 16, 8);
    TEST_ASSERT_EQUAL(0xAA, val);
}

void test_bit_extraction_unaligned() {
    uint8_t data[8] = {0b11010110, 0b10101001, 0, 0, 0, 0, 0, 0};
    
    // extract bits 4-7 (spans within byte 0)
    uint32_t val = extract_bits_test(data, 4, 4);
    TEST_ASSERT_EQUAL(0b1101, val);
    
    // extract bits 6-11 (spans bytes 0-1)
    val = extract_bits_test(data, 6, 6);
    // bits: 10 (from byte 0, bits 6-7) + 1010 (from byte 1, bits 0-3)
    TEST_ASSERT_EQUAL(0b101010, val);
}

// test performance metrics
void test_performance_buffer_usage() {
    RingBuffer<uint8_t, 512> buffer;
    
    // fill 50%
    for (int i = 0; i < 256; i++) {
        buffer.push(i);
    }
    
    float usage = (buffer.size() / 512.0f) * 100.0f;
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 50.0f, usage);
}

void test_performance_throughput_calc() {
    // simulate 1 second of data
    uint32_t msgs_received = 500;
    uint32_t elapsed_ms = 1000;
    
    float msgs_per_sec = (msgs_received * 1000.0f) / elapsed_ms;
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 500.0f, msgs_per_sec);
}

// test error detection
void test_error_detection_overflow() {
    RingBuffer<uint8_t, 4> buffer;
    
    uint32_t overflow_count = 0;
    
    // try to push 10 items into 4-item buffer
    for (int i = 0; i < 10; i++) {
        if (!buffer.push(i)) {
            overflow_count++;
        }
    }
    
    TEST_ASSERT_EQUAL(7, overflow_count);  // 10 - 3 (capacity-1)
}

void test_error_detection_checksum_failure() {
    TelemetryPacket pkt;
    pkt.timestamp_ms = 12345;
    pkt.checksum = calc_checksum(&pkt);
    
    // simulate bit flip
    pkt.timestamp_ms = 12346;
    
    // checksum should fail
    uint8_t expected = calc_checksum(&pkt);
    TEST_ASSERT_NOT_EQUAL(pkt.checksum, expected);
}

// integration test
void test_integration_full_pipeline() {
    // simulate full data flow
    
    // 1. mock can message
    MockCANMessage can_msg;
    can_msg.id = 0x123;
    can_msg.data[0] = 0x0C;  // 3852 & 0xFF
    can_msg.data[1] = 0x0F;  // 3852 >> 8
    
    // 2. decode
    uint16_t raw = can_msg.data[0] | (can_msg.data[1] << 8);
    float voltage = raw / 10.0f;
    
    // 3. pack into telemetry
    TelemetryPacket pkt;
    pkt.battery_voltage = raw;
    pkt.checksum = calc_checksum(&pkt);
    
    // 4. buffer
    RingBuffer<TelemetryPacket, 128> buffer;
    TEST_ASSERT_TRUE(buffer.push(pkt));
    
    // 5. retrieve
    TelemetryPacket rx_pkt;
    TEST_ASSERT_TRUE(buffer.pop(rx_pkt));
    
    // 6. verify
    TEST_ASSERT_EQUAL(pkt.battery_voltage, rx_pkt.battery_voltage);
    TEST_ASSERT_EQUAL(pkt.checksum, rx_pkt.checksum);
    
    // 7. unpack
    float rx_voltage = rx_pkt.battery_voltage / 10.0f;
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 385.2f, rx_voltage);
}

// main test runner
void setup() {
    delay(2000);  // wait for serial
    
    Serial.begin(115200);
    Serial.println("\n\n=== EV5 TELEMETRY UNIT TESTS ===\n");
    
    UNITY_BEGIN();
    
    // ring buffer tests
    RUN_TEST(test_ring_buffer_push_pop);
    RUN_TEST(test_ring_buffer_overflow);
    RUN_TEST(test_ring_buffer_underflow);
    RUN_TEST(test_ring_buffer_wrap);
    
    // telemetry packet tests
    RUN_TEST(test_telemetry_packet_checksum);
    RUN_TEST(test_telemetry_packet_size);
    RUN_TEST(test_telemetry_packet_pack_unpack);
    RUN_TEST(test_state_flags);
    
    // fixed-point tests
    RUN_TEST(test_fixed_point_scaling);
    RUN_TEST(test_fixed_point_range);
    RUN_TEST(test_fixed_point_precision);
    
    // can parsing tests
    RUN_TEST(test_can_message_parse_voltage);
    RUN_TEST(test_can_message_parse_signed);
    
    // bit extraction tests
    RUN_TEST(test_bit_extraction);
    RUN_TEST(test_bit_extraction_unaligned);
    
    // performance tests
    RUN_TEST(test_performance_buffer_usage);
    RUN_TEST(test_performance_throughput_calc);
    
    // error detection tests
    RUN_TEST(test_error_detection_overflow);
    RUN_TEST(test_error_detection_checksum_failure);
    
    // integration test
    RUN_TEST(test_integration_full_pipeline);
    
    UNITY_END();
    
    Serial.println("\n=== TEST COMPLETE ===");
}

void loop() {
    // tests run once in setup
    delay(1000);
}
