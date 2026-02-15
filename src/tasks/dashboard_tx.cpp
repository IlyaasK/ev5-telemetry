// src/tasks/dashboard_tx.cpp

#include "main.h"

// dashboard messages (custom protocol for your display)
void send_dashboard_vitals(const TelemetryPacket* pkt) {
    CAN_message_t msg;
    msg.id = 0x500;  // dashboard vitals message
    msg.len = 8;
    msg.flags.extended = 0;
    
    // pack critical info into 8 bytes
    // byte 0-1: battery voltage (uint16, *10)
    msg.buf[0] = pkt->battery_voltage & 0xFF;
    msg.buf[1] = (pkt->battery_voltage >> 8) & 0xFF;
    
    // byte 2-3: speed (uint16, *10)
    msg.buf[2] = pkt->speed_kmh & 0xFF;
    msg.buf[3] = (pkt->speed_kmh >> 8) & 0xFF;
    
    // byte 4: state of charge (uint8, 0-100%)
    msg.buf[4] = (uint8_t)(decoder_state.pack_soc);
    
    // byte 5: state flags
    msg.buf[5] = pkt->state_flags & 0xFF;
    
    // byte 6-7: motor rpm (uint16)
    msg.buf[6] = pkt->motor_rpm & 0xFF;
    msg.buf[7] = (pkt->motor_rpm >> 8) & 0xFF;
    
    can_dash.write(msg);
}

void send_dashboard_temps(const TelemetryPacket* pkt) {
    CAN_message_t msg;
    msg.id = 0x501;  // dashboard temps message
    msg.len = 8;
    msg.flags.extended = 0;
    
    // pack temps
    msg.buf[0] = pkt->temp_motor & 0xFF;
    msg.buf[1] = (pkt->temp_motor >> 8) & 0xFF;
    
    msg.buf[2] = pkt->temp_inverter & 0xFF;
    msg.buf[3] = (pkt->temp_inverter >> 8) & 0xFF;
    
    msg.buf[4] = pkt->temp_battery & 0xFF;
    msg.buf[5] = (pkt->temp_battery >> 8) & 0xFF;
    
    msg.buf[6] = pkt->cell_voltage_min & 0xFF;
    msg.buf[7] = pkt->cell_voltage_max & 0xFF;
    
    can_dash.write(msg);
}

void task_dashboard_tx(void *param) {
    TelemetryPacket pkt;
    uint32_t last_vitals = 0;
    uint32_t last_temps = 0;
    
    Serial.println("[DASH_TX] task started");
    
    while(1) {
        // peek latest telemetry
        if (telemetry_buffer.peek(pkt)) {
            
            // send vitals at 20hz
            if (millis() - last_vitals >= 50) {
                send_dashboard_vitals(&pkt);
                last_vitals = millis();
            }
            
            // send temps at 5hz (less critical)
            if (millis() - last_temps >= 200) {
                send_dashboard_temps(&pkt);
                last_temps = millis();
            }
        }
        
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

// add to main.cpp setup():
xTaskCreate(task_dashboard_tx, "DASH_TX", 2048, NULL, 3, NULL);
