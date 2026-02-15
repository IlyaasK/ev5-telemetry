// src/tasks/can_rx.cpp

#include "main.h"

void task_can_rx(void *param) {
    TickType_t last_wake = xTaskGetTickCount();
    uint32_t last_report = millis();
    uint32_t msg_count = 0;
    
    Serial.println("[CAN_RX] task started");
    
    while(1) {
        // process can events (non-blocking)
        can_ecu.events();
        can_dash.events();
        
        msg_count = can_rx_buffer.size();
        
        // report stats every 5 sec
        if (millis() - last_report > 5000) {
            Serial.printf("[CAN_RX] buffer: %u msgs, rate: %u msgs/sec\n", 
                         msg_count, stats.can_msgs_received / 5);
            stats.can_msgs_received = 0;
            last_report = millis();
        }
        
        // yield to scheduler (1ms period = 1khz effective)
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(1));
    }
}
