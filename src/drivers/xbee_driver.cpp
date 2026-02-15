// src/drivers/xbee_driver.cpp
// XBee radio driver for backup communication

#include "xbee_driver.h"
#include <Arduino.h>

XBeeDriver::XBeeDriver(HardwareSerial* serial, uint32_t baud)
    : serial_port(serial), baud_rate(baud) {
}

bool XBeeDriver::begin() {
    serial_port->begin(baud_rate);
    delay(100);  // wait for xbee to stabilize
    
    // enter AT command mode
    delay(1100);  // guard time
    serial_port->print("+++");
    delay(1100);
    
    // wait for "OK"
    uint32_t start = millis();
    while (millis() - start < 1000) {
        if (serial_port->available() >= 2) {
            char c1 = serial_port->read();
            char c2 = serial_port->read();
            if (c1 == 'O' && c2 == 'K') {
                Serial.println("[XBEE] entered AT mode");
                
                // configure for API mode
                serial_port->println("ATAP1");  // API mode without escapes
                delay(100);
                
                // exit AT mode
                serial_port->println("ATCN");
                delay(100);
                
                Serial.printf("[XBEE] initialized at %u baud\n", baud_rate);
                return true;
            }
        }
    }
    
    Serial.println("[XBEE] WARNING: no response (may already be in API mode)");
    // continue anyway, xbee might work
    return true;
}

bool XBeeDriver::send(const uint8_t* data, uint8_t len) {
    if (len > XBEE_MAX_PAYLOAD) {
        Serial.printf("[XBEE] packet too large: %d bytes\n", len);
        return false;
    }
    
    // build API frame (broadcast)
    uint8_t frame[XBEE_MAX_PAYLOAD + 20];
    uint8_t frame_len = 0;
    
    // start delimiter
    frame[frame_len++] = 0x7E;
    
    // length (MSB, LSB)
    uint16_t payload_len = 14 + len;  // header + data
    frame[frame_len++] = (payload_len >> 8) & 0xFF;
    frame[frame_len++] = payload_len & 0xFF;
    
    // frame type (0x10 = transmit request)
    frame[frame_len++] = 0x10;
    
    // frame id (0 = no ack)
    frame[frame_len++] = 0x00;
    
    // 64-bit destination (broadcast)
    for (int i = 0; i < 8; i++) {
        frame[frame_len++] = 0x00;
    }
    frame[frame_len - 2] = 0xFF;
    frame[frame_len - 1] = 0xFF;
    
    // 16-bit destination (unknown)
    frame[frame_len++] = 0xFF;
    frame[frame_len++] = 0xFE;
    
    // broadcast radius (0 = max)
    frame[frame_len++] = 0x00;
    
    // options (0x00 = default)
    frame[frame_len++] = 0x00;
    
    // payload data
    for (uint8_t i = 0; i < len; i++) {
        frame[frame_len++] = data[i];
    }
    
    // calculate checksum
    uint8_t checksum = 0;
    for (uint8_t i = 3; i < frame_len; i++) {  // skip delimiter and length
        checksum += frame[i];
    }
    checksum = 0xFF - checksum;
    frame[frame_len++] = checksum;
    
    // transmit frame
    serial_port->write(frame, frame_len);
    
    tx_count++;
    return true;
}

bool XBeeDriver::available() {
    // check for start delimiter
    if (serial_port->available() > 0 && serial_port->peek() == 0x7E) {
        return true;
    }
    return false;
}

bool XBeeDriver::receive(uint8_t* buf, uint8_t* len) {
    // wait for start delimiter
    if (!available()) {
        return false;
    }
    
    serial_port->read();  // consume 0x7E
    
    // read length
    if (serial_port->available() < 2) {
        return false;
    }
    uint16_t frame_len = (serial_port->read() << 8) | serial_port->read();
    
    // sanity check
    if (frame_len > 256) {
        Serial.printf("[XBEE] invalid frame length: %d\n", frame_len);
        return false;
    }
    
    // read frame type
    if (serial_port->available() < 1) {
        return false;
    }
    uint8_t frame_type = serial_port->read();
    
    // only handle receive packets (0x90)
    if (frame_type != 0x90) {
        // discard frame
        while (frame_len-- > 1 && serial_port->available()) {
            serial_port->read();
        }
        return false;
    }
    
    // skip source address (10 bytes) and rssi/options (2 bytes)
    for (int i = 0; i < 12 && serial_port->available(); i++) {
        serial_port->read();
    }
    
    // read payload
    uint8_t payload_len = frame_len - 13;  // subtract header
    *len = payload_len;
    
    for (uint8_t i = 0; i < payload_len && serial_port->available(); i++) {
        buf[i] = serial_port->read();
    }
    
    // read checksum (ignore for now)
    if (serial_port->available()) {
        serial_port->read();
    }
    
    rx_count++;
    return true;
}

uint32_t XBeeDriver::get_tx_count() {
    return tx_count;
}

uint32_t XBeeDriver::get_rx_count() {
    return rx_count;
}

void XBeeDriver::print_stats() {
    Serial.println("[XBEE] Statistics:");
    Serial.printf("  TX packets: %u\n", tx_count);
    Serial.printf("  RX packets: %u\n", rx_count);
}
