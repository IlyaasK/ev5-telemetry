// src/drivers/lora_driver.cpp
// LoRa radio driver wrapper for RH_RF95

#include "lora_driver.h"
#include <Arduino.h>

LoRaDriver::LoRaDriver(uint8_t cs_pin, uint8_t irq_pin, uint8_t rst_pin)
    : cs(cs_pin), irq(irq_pin), rst(rst_pin), radio(cs_pin, irq_pin) {
}

bool LoRaDriver::begin() {
    // hardware reset
    pinMode(rst, OUTPUT);
    digitalWrite(rst, LOW);
    delay(10);
    digitalWrite(rst, HIGH);
    delay(10);
    
    // initialize radio
    if (!radio.init()) {
        Serial.println("[LORA] init failed");
        return false;
    }
    
    // configure for long range
    if (!radio.setFrequency(LORA_FREQUENCY)) {
        Serial.println("[LORA] setFrequency failed");
        return false;
    }
    
    radio.setTxPower(LORA_TX_POWER, false);
    radio.setSpreadingFactor(LORA_SPREADING_FACTOR);
    radio.setSignalBandwidth(LORA_BANDWIDTH);
    radio.setCodingRate4(LORA_CODING_RATE);
    
    Serial.printf("[LORA] initialized: freq=%.1fMHz sf=%d bw=%dkHz power=%ddBm\n",
                 LORA_FREQUENCY, LORA_SPREADING_FACTOR, 
                 LORA_BANDWIDTH/1000, LORA_TX_POWER);
    
    return true;
}

bool LoRaDriver::send(const uint8_t* data, uint8_t len, uint32_t timeout_ms) {
    if (len > RH_RF95_MAX_MESSAGE_LEN) {
        Serial.printf("[LORA] packet too large: %d bytes\n", len);
        return false;
    }
    
    // send packet
    if (!radio.send(data, len)) {
        tx_failures++;
        return false;
    }
    
    // wait for transmission complete
    uint32_t start = millis();
    while (!radio.waitPacketSent(timeout_ms)) {
        if (millis() - start > timeout_ms) {
            Serial.println("[LORA] tx timeout");
            tx_failures++;
            return false;
        }
    }
    
    tx_count++;
    last_tx_time = millis();
    return true;
}

bool LoRaDriver::available() {
    return radio.available();
}

bool LoRaDriver::receive(uint8_t* buf, uint8_t* len) {
    if (!radio.available()) {
        return false;
    }
    
    uint8_t rx_len = RH_RF95_MAX_MESSAGE_LEN;
    if (radio.recv(buf, &rx_len)) {
        *len = rx_len;
        last_rssi = radio.lastRssi();
        last_snr = radio.lastSNR();
        rx_count++;
        return true;
    }
    
    return false;
}

int16_t LoRaDriver::get_rssi() {
    return last_rssi;
}

int8_t LoRaDriver::get_snr() {
    return last_snr;
}

uint32_t LoRaDriver::get_tx_count() {
    return tx_count;
}

uint32_t LoRaDriver::get_rx_count() {
    return rx_count;
}

uint32_t LoRaDriver::get_tx_failures() {
    return tx_failures;
}

void LoRaDriver::print_stats() {
    Serial.println("[LORA] Statistics:");
    Serial.printf("  TX packets:  %u\n", tx_count);
    Serial.printf("  RX packets:  %u\n", rx_count);
    Serial.printf("  TX failures: %u\n", tx_failures);
    Serial.printf("  Last RSSI:   %d dBm\n", last_rssi);
    Serial.printf("  Last SNR:    %d dB\n", last_snr);
    if (tx_count > 0) {
        float success_rate = ((tx_count - tx_failures) / (float)tx_count) * 100.0f;
        Serial.printf("  Success rate: %.1f%%\n", success_rate);
    }
}
