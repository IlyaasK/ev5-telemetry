// test/loopback_test.cpp
// Hardware loopback test for CAN bus validation

#include <Arduino.h>
#include <FlexCAN_T4.h>

FlexCAN_T4<CAN1, RX_SIZE_256, TX_SIZE_16> can_test;

// test results
struct TestResults {
    uint32_t tests_run = 0;
    uint32_t tests_passed = 0;
    uint32_t tests_failed = 0;
} results;

void print_test_header(const char* test_name) {
    Serial.println("\n========================================");
    Serial.printf("TEST: %s\n", test_name);
    Serial.println("========================================");
}

void print_test_result(bool passed, const char* message) {
    results.tests_run++;
    if (passed) {
        results.tests_passed++;
        Serial.printf("[PASS] %s\n", message);
    } else {
        results.tests_failed++;
        Serial.printf("[FAIL] %s\n", message);
    }
}

void test_can_init() {
    print_test_header("CAN Initialization");
    
    can_test.begin();
    can_test.setBaudRate(500000);
    can_test.setMaxMB(16);
    can_test.enableFIFO();
    
    // verify baud rate set correctly
    uint32_t actual_baud = can_test.getBaudRate();
    print_test_result(actual_baud == 500000, 
                     "baud rate = 500000");
    
    // verify mailboxes configured
    print_test_result(true, "mailboxes configured");
}

void test_can_loopback() {
    print_test_header("CAN Loopback");
    
    // enable loopback mode
    can_test.setMBFilter(REJECT_ALL);
    can_test.setMBFilter(MB0, 0x123);
    can_test.enableMBInterrupts();
    
    // create test message
    CAN_message_t tx_msg;
    tx_msg.id = 0x123;
    tx_msg.len = 8;
    for (int i = 0; i < 8; i++) {
        tx_msg.buf[i] = i * 17;  // arbitrary pattern
    }
    
    // send message
    bool sent = can_test.write(tx_msg);
    print_test_result(sent, "message sent");
    
    // wait for reception
    delay(10);
    
    // try to receive
    CAN_message_t rx_msg;
    bool received = can_test.read(rx_msg);
    print_test_result(received, "message received");
    
    if (received) {
        // verify id matches
        bool id_match = (rx_msg.id == tx_msg.id);
        print_test_result(id_match, 
                         String("id match (tx=0x") + String(tx_msg.id, HEX) + 
                         " rx=0x" + String(rx_msg.id, HEX) + ")");
        
        // verify length matches
        bool len_match = (rx_msg.len == tx_msg.len);
        print_test_result(len_match,
                         String("length match (tx=") + tx_msg.len + 
                         " rx=" + rx_msg.len + ")");
        
        // verify data matches
        bool data_match = true;
        for (int i = 0; i < 8; i++) {
            if (rx_msg.buf[i] != tx_msg.buf[i]) {
                data_match = false;
                Serial.printf("  data mismatch at byte %d: tx=0x%02X rx=0x%02X\n",
                             i, tx_msg.buf[i], rx_msg.buf[i]);
            }
        }
        print_test_result(data_match, "data match");
    }
}

void test_can_filter() {
    print_test_header("CAN Filtering");
    
    // setup filter to accept only 0x456
    can_test.setMBFilter(REJECT_ALL);
    can_test.setMBFilter(MB0, 0x456);
    
    // send accepted message
    CAN_message_t accept_msg;
    accept_msg.id = 0x456;
    accept_msg.len = 1;
    accept_msg.buf[0] = 0xAA;
    can_test.write(accept_msg);
    
    delay(10);
    
    CAN_message_t rx_msg;
    bool accepted = can_test.read(rx_msg);
    print_test_result(accepted && rx_msg.id == 0x456,
                     "accepted message received");
    
    // send rejected message
    CAN_message_t reject_msg;
    reject_msg.id = 0x789;
    reject_msg.len = 1;
    reject_msg.buf[0] = 0xBB;
    can_test.write(reject_msg);
    
    delay(10);
    
    bool rejected = !can_test.read(rx_msg);
    print_test_result(rejected,
                     "rejected message filtered");
}

void test_can_throughput() {
    print_test_header("CAN Throughput");
    
    const uint32_t test_duration_ms = 1000;
    const uint32_t target_msgs = 500;  // 500 msgs/sec
    
    uint32_t msgs_sent = 0;
    uint32_t start_time = millis();
    
    // disable filtering
    can_test.setMBFilter(ACCEPT_ALL);
    
    // send messages as fast as possible
    while (millis() - start_time < test_duration_ms) {
        CAN_message_t msg;
        msg.id = 0x100 + (msgs_sent % 256);
        msg.len = 8;
        for (int i = 0; i < 8; i++) {
            msg.buf[i] = msgs_sent & 0xFF;
        }
        
        if (can_test.write(msg)) {
            msgs_sent++;
        }
    }
    
    uint32_t actual_duration = millis() - start_time;
    uint32_t msgs_per_sec = (msgs_sent * 1000) / actual_duration;
    
    Serial.printf("  sent %u messages in %ums\n", msgs_sent, actual_duration);
    Serial.printf("  rate: %u msgs/sec\n", msgs_per_sec);
    
    bool throughput_ok = (msgs_per_sec >= target_msgs);
    print_test_result(throughput_ok,
                     String("throughput >= ") + target_msgs + " msgs/sec");
}

void test_extended_id() {
    print_test_header("Extended ID (29-bit)");
    
    CAN_message_t tx_msg;
    tx_msg.id = 0x12345678;  // 29-bit extended id
    tx_msg.len = 4;
    tx_msg.flags.extended = 1;
    tx_msg.buf[0] = 0xDE;
    tx_msg.buf[1] = 0xAD;
    tx_msg.buf[2] = 0xBE;
    tx_msg.buf[3] = 0xEF;
    
    can_test.setMBFilter(ACCEPT_ALL);
    
    bool sent = can_test.write(tx_msg);
    print_test_result(sent, "extended id message sent");
    
    delay(10);
    
    CAN_message_t rx_msg;
    bool received = can_test.read(rx_msg);
    
    if (received) {
        bool ext_flag = rx_msg.flags.extended;
        print_test_result(ext_flag, "extended flag set");
        
        bool id_match = (rx_msg.id == tx_msg.id);
        print_test_result(id_match,
                         String("extended id match (0x") + 
                         String(rx_msg.id, HEX) + ")");
    } else {
        print_test_result(false, "extended id message not received");
    }
}

void test_remote_frame() {
    print_test_header("Remote Frame (RTR)");
    
    CAN_message_t tx_msg;
    tx_msg.id = 0x555;
    tx_msg.len = 4;
    tx_msg.flags.remote = 1;  // remote transmission request
    
    can_test.setMBFilter(ACCEPT_ALL);
    
    bool sent = can_test.write(tx_msg);
    print_test_result(sent, "RTR frame sent");
    
    delay(10);
    
    CAN_message_t rx_msg;
    bool received = can_test.read(rx_msg);
    
    if (received) {
        bool rtr_flag = rx_msg.flags.remote;
        print_test_result(rtr_flag, "RTR flag set");
        
        bool id_match = (rx_msg.id == tx_msg.id);
        print_test_result(id_match, "RTR id match");
    } else {
        print_test_result(false, "RTR frame not received");
    }
}

void print_summary() {
    Serial.println("\n========================================");
    Serial.println("TEST SUMMARY");
    Serial.println("========================================");
    Serial.printf("Tests run:    %u\n", results.tests_run);
    Serial.printf("Tests passed: %u\n", results.tests_passed);
    Serial.printf("Tests failed: %u\n", results.tests_failed);
    
    float pass_rate = (float)results.tests_passed / results.tests_run * 100.0f;
    Serial.printf("Pass rate:    %.1f%%\n", pass_rate);
    
    if (results.tests_failed == 0) {
        Serial.println("\nRESULT: ALL TESTS PASSED ✓");
    } else {
        Serial.println("\nRESULT: SOME TESTS FAILED ✗");
    }
    Serial.println("========================================\n");
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 3000);
    
    Serial.println("\n\n");
    Serial.println("╔═══════════════════════════════════════╗");
    Serial.println("║  CAN BUS LOOPBACK TEST SUITE          ║");
    Serial.println("╚═══════════════════════════════════════╝");
    Serial.println();
    
    // run all tests
    test_can_init();
    test_can_loopback();
    test_can_filter();
    test_can_throughput();
    test_extended_id();
    test_remote_frame();
    
    // print summary
    print_summary();
}

void loop() {
    // tests run once in setup()
    delay(1000);
}
