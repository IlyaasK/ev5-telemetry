// src/tasks/sd_logger.cpp

#include "main.h"

#define SD_BUFFER_SIZE 4096
static uint8_t sd_write_buffer[SD_BUFFER_SIZE];
static uint16_t sd_buffer_idx = 0;
static uint32_t total_packets_logged = 0;

void flush_sd_buffer() {
    if (sd_buffer_idx > 0 && logfile) {
        size_t written = logfile.write(sd_write_buffer, sd_buffer_idx);
        stats.sd_bytes_written += written;
        
        if (written != sd_buffer_idx) {
            Serial.printf("[SD] WARNING: write incomplete (%u/%u bytes)\n", 
                         written, sd_buffer_idx);
        }
        
        logfile.flush();  // ensure committed to sd
        sd_buffer_idx = 0;
    }
}

void task_sd_logger(void *param) {
    TelemetryPacket pkt;
    uint32_t last_flush = millis();
    uint32_t last_report = millis();
    
    Serial.println("[SD_LOG] task started");
    
    if (!logfile) {
        Serial.println("[SD_LOG] no logfile, task suspended");
        vTaskSuspend(NULL);  // suspend self if no sd card
    }
    
    while(1) {
        // peek at packet (non-destructive read, radio task still owns it)
        if (telemetry_buffer.peek(pkt)) {
            
            // check if we've already logged this packet
            static uint8_t last_logged_seq = 0xFF;
            if (pkt.packet_seq != last_logged_seq) {
                
                // add to buffer
                if (sd_buffer_idx + sizeof(pkt) < SD_BUFFER_SIZE) {
                    memcpy(&sd_write_buffer[sd_buffer_idx], &pkt, sizeof(pkt));
                    sd_buffer_idx += sizeof(pkt);
                    last_logged_seq = pkt.packet_seq;
                    total_packets_logged++;
                } else {
                    // buffer full, flush now
                    flush_sd_buffer();
                }
            }
        }
        
        // periodic flush (every 500ms to ensure data safety)
        if (millis() - last_flush >= 500) {
            flush_sd_buffer();
            last_flush = millis();
        }
        
        // stats reporting
        if (millis() - last_report > 10000) {
            Serial.printf("[SD_LOG] packets=%u, bytes=%u, rate=%.1f KB/s\n",
                         total_packets_logged,
                         stats.sd_bytes_written,
                         (stats.sd_bytes_written / 10.0f) / 1024.0f);
            stats.sd_bytes_written = 0;
            last_report = millis();
        }
        
        // low priority task, yield often
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
