// src/tasks/radio_tx.cpp

#include "main.h"

enum RadioState {
    LORA_PRIMARY,
    XBEE_FAILOVER,
    DUAL_TX
};

static RadioState radio_state = LORA_PRIMARY;
static uint32_t lora_failure_count = 0;
static uint32_t lora_last_success = 0;

bool lora_send_packet(const TelemetryPacket *pkt) {
    // send packet
    if (!lora.send((uint8_t*)pkt, sizeof(*pkt))) {
        return false;
    }
    
    // wait for tx complete (blocking, but short)
    if (!lora.waitPacketSent(500)) {  // 500ms timeout
        return false;
    }
    
    return true;
}

void xbee_send_packet(const TelemetryPacket *pkt) {
    // xbee expects framed packets
    Serial2.write(0xAA);  // start delimiter
    Serial2.write((uint8_t*)pkt, sizeof(*pkt));
    Serial2.write(0x55);  // end delimiter
}

void task_radio_tx(void *param) {
    TelemetryPacket pkt;
    uint32_t last_state_report = 0;
    
    Serial.println("[RADIO] task started");
    
    while(1) {
        // pop packet from buffer
        if (telemetry_buffer.pop(pkt)) {
            
            bool tx_success = false;
            
            switch(radio_state) {
                case LORA_PRIMARY:
                    if (lora_send_packet(&pkt)) {
                        stats.lora_packets_sent++;
                        lora_last_success = millis();
                        lora_failure_count = 0;
                        tx_success = true;
                        digitalWrite(LED_RADIO, HIGH);
                    } else {
                        stats.lora_failures++;
                        lora_failure_count++;
                        digitalWrite(LED_RADIO, LOW);
                        
                        // failover after 5 consecutive failures
                        if (lora_failure_count >= 5) {
                            Serial.println("[RADIO] LORA FAILED -> XBEE FAILOVER");
                            radio_state = XBEE_FAILOVER;
                            xbee_send_packet(&pkt);  // send current packet via xbee
                        }
                    }
                    break;
                    
                case XBEE_FAILOVER:
                    xbee_send_packet(&pkt);
                    tx_success = true;  // assume xbee works (no ack)
                    digitalWrite(LED_RADIO, digitalRead(LED_RADIO) ? LOW : HIGH);  // blink slower
                    
                    // attempt lora recovery every 10 sec
                    if (millis() - lora_last_success > 10000) {
                        // send test packet
                        uint8_t test[8] = {0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55};
                        if (lora.send(test, 8) && lora.waitPacketSent(200)) {
                            Serial.println("[RADIO] LORA RECOVERED -> PRIMARY");
                            radio_state = LORA_PRIMARY;
                            lora_failure_count = 0;
                        }
                    }
                    break;
                    
                case DUAL_TX:
                    // send on both radios (redundant mode for critical phases)
                    lora_send_packet(&pkt);
                    xbee_send_packet(&pkt);
                    tx_success = true;
                    digitalWrite(LED_RADIO, HIGH);
                    break;
            }
            
            // state reporting
            if (millis() - last_state_report > 10000) {
                Serial.printf("[RADIO] state=%s, sent=%u, failed=%u, rssi=%d\n",
                             radio_state == LORA_PRIMARY ? "LORA" : 
                             radio_state == XBEE_FAILOVER ? "XBEE" : "DUAL",
                             stats.lora_packets_sent,
                             stats.lora_failures,
                             lora.lastRssi());
                last_state_report = millis();
            }
        }
        
        // tx rate limiting (lora airtime regulations)
        // at 50hz packet rate, we need 20ms spacing
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
