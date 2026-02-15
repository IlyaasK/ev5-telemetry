// src/drivers/halow_driver.cpp
// HaLow driver implementation

#include "halow_driver.h"

HaLowDriver::HaLowDriver(uint8_t cs_pin, uint8_t rst_pin, SPIClass* spi)
    : spi_bus(spi), cs(cs_pin), rst(rst_pin), connected(false), 
      ap_mode(false), tx_count(0), rx_count(0), error_count(0), last_rssi(-100) {
}

bool HaLowDriver::begin() {
    // configure pins
    pinMode(cs, OUTPUT);
    digitalWrite(cs, HIGH);
    pinMode(rst, OUTPUT);
    
    // hardware reset
    hardware_reset();
    
    // initialize spi
    spi_bus->begin();
    spi_bus->beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
    
    // send init command
    uint8_t status = spi_command(HALOW_CMD_INIT);
    
    if (status != 0x00) {
        Serial.printf("[HALOW] init failed: status=0x%02X\n", status);
        return false;
    }
    
    // wait for ready
    if (!wait_ready(5000)) {
        Serial.println("[HALOW] ready timeout");
        return false;
    }
    
    Serial.println("[HALOW] initialized successfully");
    return true;
}

bool HaLowDriver::connect_to_ap(const char* ssid, const char* pass) {
    Serial.printf("[HALOW] connecting to AP: %s\n", ssid);
    
    // send connect command
    // (actual implementation depends on WM1302 command protocol)
    // this is a skeleton - need to fill in based on datasheet
    
    uint8_t cmd_buf[128];
    uint8_t idx = 0;
    
    cmd_buf[idx++] = strlen(ssid);
    memcpy(&cmd_buf[idx], ssid, strlen(ssid));
    idx += strlen(ssid);
    
    cmd_buf[idx++] = strlen(pass);
    memcpy(&cmd_buf[idx], pass, strlen(pass));
    idx += strlen(pass);
    
    spi_write(HALOW_CMD_SEND, cmd_buf, idx);
    
    // wait for connection (timeout 10 sec)
    uint32_t start = millis();
    while (millis() - start < 10000) {
        uint8_t status = spi_command(HALOW_CMD_STATUS);
        if (status & 0x01) {  // connected bit
            connected = true;
            Serial.println("[HALOW] connected!");
            return true;
        }
        delay(100);
    }
    
    Serial.println("[HALOW] connection timeout");
    return false;
}

bool HaLowDriver::start_ap(const char* ssid, const char* pass) {
    Serial.printf("[HALOW] starting AP: %s\n", ssid);
    
    // configure as access point
    // (implementation specific to WM1302)
    
    ap_mode = true;
    connected = true;
    
    Serial.println("[HALOW] AP started");
    return true;
}

bool HaLowDriver::send(const uint8_t* data, uint16_t len) {
    if (!connected) {
        Serial.println("[HALOW] not connected");
        error_count++;
        return false;
    }
    
    if (len > 1024) {
        Serial.println("[HALOW] packet too large");
        error_count++;
        return false;
    }
    
    // send packet via spi
    digitalWrite(cs, LOW);
    spi_bus->transfer(HALOW_CMD_SEND);
    spi_bus->transfer((len >> 8) & 0xFF);  // length MSB
    spi_bus->transfer(len & 0xFF);         // length LSB
    
    for (uint16_t i = 0; i < len; i++) {
        spi_bus->transfer(data[i]);
    }
    
    digitalWrite(cs, HIGH);
    
    // wait for tx complete
    if (!wait_ready(500)) {
        Serial.println("[HALOW] tx timeout");
        error_count++;
        return false;
    }
    
    tx_count++;
    return true;
}

bool HaLowDriver::available() {
    if (!connected) return false;
    
    uint8_t status = spi_command(HALOW_CMD_STATUS);
    return (status & 0x02) != 0;  // rx available bit
}

uint16_t HaLowDriver::receive(uint8_t* buf, uint16_t max_len) {
    if (!available()) return 0;
    
    digitalWrite(cs, LOW);
    spi_bus->transfer(HALOW_CMD_RECV);
    
    // read length
    uint16_t len = (spi_bus->transfer(0) << 8) | spi_bus->transfer(0);
    
    if (len > max_len) {
        Serial.printf("[HALOW] rx overflow: %u > %u\n", len, max_len);
        digitalWrite(cs, HIGH);
        error_count++;
        return 0;
    }
    
    // read data
    for (uint16_t i = 0; i < len; i++) {
        buf[i] = spi_bus->transfer(0);
    }
    
    digitalWrite(cs, HIGH);
    
    rx_count++;
    return len;
}

bool HaLowDriver::tcp_connect(const char* host, uint16_t port) {
    // tcp implementation (if using ip stack)
    // requires more complex state machine
    Serial.printf("[HALOW] tcp connect to %s:%u\n", host, port);
    
    // TODO: implement tcp handshake
    // for now, assume raw packet mode
    
    return true;
}

bool HaLowDriver::tcp_send(const uint8_t* data, uint16_t len) {
    // wrap in tcp packet
    return send(data, len);
}

uint16_t HaLowDriver::tcp_receive(uint8_t* buf, uint16_t max_len) {
    // unwrap tcp packet
    return receive(buf, max_len);
}

bool HaLowDriver::is_connected() {
    return connected;
}

int8_t HaLowDriver::get_rssi() {
    // read rssi from module
    uint8_t rssi_raw = spi_command(0x06);  // RSSI command
    last_rssi = -rssi_raw;  // convert to dBm
    return last_rssi;
}

uint32_t HaLowDriver::get_tx_count() {
    return tx_count;
}

uint32_t HaLowDriver::get_rx_count() {
    return rx_count;
}

uint32_t HaLowDriver::get_errors() {
    return error_count;
}

void HaLowDriver::print_stats() {
    Serial.println("[HALOW] Statistics:");
    Serial.printf("  Connected: %s\n", connected ? "yes" : "no");
    Serial.printf("  Mode: %s\n", ap_mode ? "AP" : "Station");
    Serial.printf("  TX packets: %u\n", tx_count);
    Serial.printf("  RX packets: %u\n", rx_count);
    Serial.printf("  Errors: %u\n", error_count);
    Serial.printf("  RSSI: %d dBm\n", last_rssi);
}

// private methods

void HaLowDriver::spi_write(uint8_t cmd, const uint8_t* data, uint16_t len) {
    digitalWrite(cs, LOW);
    spi_bus->transfer(cmd);
    for (uint16_t i = 0; i < len; i++) {
        spi_bus->transfer(data[i]);
    }
    digitalWrite(cs, HIGH);
}

void HaLowDriver::spi_read(uint8_t cmd, uint8_t* data, uint16_t len) {
    digitalWrite(cs, LOW);
    spi_bus->transfer(cmd);
    for (uint16_t i = 0; i < len; i++) {
        data[i] = spi_bus->transfer(0);
    }
    digitalWrite(cs, HIGH);
}

uint8_t HaLowDriver::spi_command(uint8_t cmd) {
    digitalWrite(cs, LOW);
    spi_bus->transfer(cmd);
    uint8_t result = spi_bus->transfer(0);
    digitalWrite(cs, HIGH);
    return result;
}

bool HaLowDriver::wait_ready(uint32_t timeout_ms) {
    uint32_t start = millis();
    while (millis() - start < timeout_ms) {
        uint8_t status = spi_command(HALOW_CMD_STATUS);
        if (status & 0x80) {  // ready bit
            return true;
        }
        delay(10);
    }
    return false;
}

void HaLowDriver::hardware_reset() {
    digitalWrite(rst, LOW);
    delay(100);
    digitalWrite(rst, HIGH);
    delay(100);
}
