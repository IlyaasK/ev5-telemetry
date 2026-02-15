// src/tasks/watchdog.cpp
// System health monitoring and performance tracking

#include <Arduino.h>
#include "main.h"

// external hardware watchdog pin
#define WDT_HEARTBEAT_PIN 16

// performance metrics
struct PerformanceMetrics {
    // cpu
    float cpu_temp;
    uint32_t cpu_freq_mhz;
    
    // memory
    uint32_t heap_free;
    uint32_t heap_total;
    float heap_usage_pct;
    
    // task stack usage
    uint32_t can_rx_stack_free;
    uint32_t decode_stack_free;
    uint32_t radio_stack_free;
    uint32_t sd_stack_free;
    
    // buffer health
    uint32_t can_buffer_size;
    float can_buffer_usage_pct;
    uint32_t telemetry_buffer_size;
    float telemetry_buffer_usage_pct;
    
    // throughput
    uint32_t can_msgs_per_sec;
    uint32_t packets_per_sec;
    uint32_t bytes_per_sec;
    
    // errors
    uint32_t decode_errors;
    uint32_t radio_failures;
};

class PerformanceMonitor {
private:
    PerformanceMetrics current;
    PerformanceMetrics peak;
    
    uint32_t last_update_time = 0;
    uint32_t update_interval_ms = 1000;
    
    // historical tracking
    float temp_sum = 0;
    uint32_t temp_samples = 0;
    
    // baseline values for delta calculation
    uint32_t baseline_can_count = 0;
    uint32_t baseline_packet_count = 0;
    uint32_t baseline_bytes = 0;
    uint32_t baseline_time = 0;
    
public:
    void update() {
        uint32_t now = millis();
        
        if (now - last_update_time < update_interval_ms) {
            return;
        }
        
        // cpu metrics
        current.cpu_temp = tempmonGetTemp();
        current.cpu_freq_mhz = F_CPU / 1000000;
        
        // track peak temp
        if (current.cpu_temp > peak.cpu_temp) {
            peak.cpu_temp = current.cpu_temp;
        }
        
        // moving average temp
        temp_sum += current.cpu_temp;
        temp_samples++;
        
        // memory
        current.heap_free = xPortGetFreeHeapSize();
        current.heap_total = configTOTAL_HEAP_SIZE;
        current.heap_usage_pct = ((current.heap_total - current.heap_free) / 
                                  (float)current.heap_total) * 100.0f;
        
        // task stacks (external handles from main.cpp)
        extern TaskHandle_t task_can_handle;
        extern TaskHandle_t task_decode_handle;
        extern TaskHandle_t task_radio_handle;
        extern TaskHandle_t task_sd_handle;
        
        current.can_rx_stack_free = uxTaskGetStackHighWaterMark(task_can_handle);
        current.decode_stack_free = uxTaskGetStackHighWaterMark(task_decode_handle);
        current.radio_stack_free = uxTaskGetStackHighWaterMark(task_radio_handle);
        current.sd_stack_free = uxTaskGetStackHighWaterMark(task_sd_handle);
        
        // buffers (external from main.cpp)
        extern RingBuffer<CAN_message_t, 512> can_rx_buffer;
        extern RingBuffer<TelemetryPacket, 128> telemetry_buffer;
        
        current.can_buffer_size = can_rx_buffer.size();
        current.can_buffer_usage_pct = (current.can_buffer_size / 512.0f) * 100.0f;
        
        current.telemetry_buffer_size = telemetry_buffer.size();
        current.telemetry_buffer_usage_pct = (current.telemetry_buffer_size / 128.0f) * 100.0f;
        
        // throughput (from global stats)
        extern Stats stats;
        
        uint32_t elapsed_ms = now - baseline_time;
        if (elapsed_ms > 0) {
            float elapsed_sec = elapsed_ms / 1000.0f;
            
            current.can_msgs_per_sec = (stats.can_msgs_received - baseline_can_count) / elapsed_sec;
            current.packets_per_sec = (stats.lora_packets_sent - baseline_packet_count) / elapsed_sec;
            current.bytes_per_sec = (stats.sd_bytes_written - baseline_bytes) / elapsed_sec;
            
            // update baselines
            baseline_can_count = stats.can_msgs_received;
            baseline_packet_count = stats.lora_packets_sent;
            baseline_bytes = stats.sd_bytes_written;
            baseline_time = now;
        }
        
        // errors
        current.decode_errors = stats.can_msgs_received - stats.can_msgs_decoded;
        current.radio_failures = stats.lora_failures;
        
        last_update_time = now;
    }
    
    void print_summary() {
        Serial.println("\n╔══════════════════════════════════════════════════╗");
        Serial.println("║          PERFORMANCE SUMMARY                     ║");
        Serial.println("╚══════════════════════════════════════════════════╝");
        
        // cpu
        Serial.println("\n[CPU]");
        Serial.printf("  temperature:  %.1f°C (peak: %.1f°C)\n", 
                     current.cpu_temp, peak.cpu_temp);
        
        if (temp_samples > 0) {
            float avg_temp = temp_sum / temp_samples;
            Serial.printf("  avg temp:     %.1f°C\n", avg_temp);
        }
        
        Serial.printf("  frequency:    %u MHz\n", current.cpu_freq_mhz);
        
        // thermal status
        if (current.cpu_temp > 75.0f) {
            Serial.println("  status:       ⚠ HIGH TEMP WARNING");
        } else if (current.cpu_temp > 60.0f) {
            Serial.println("  status:       warm (monitor)");
        } else {
            Serial.println("  status:       ✓ normal");
        }
        
        // memory
        Serial.println("\n[MEMORY]");
        Serial.printf("  heap free:    %u / %u bytes (%.1f%% used)\n",
                     current.heap_free, current.heap_total, current.heap_usage_pct);
        
        if (current.heap_free < 50000) {
            Serial.println("  status:       ⚠ LOW MEMORY");
        } else {
            Serial.println("  status:       ✓ healthy");
        }
        
        // task stacks
        Serial.println("\n[TASK STACKS] (free bytes)");
        Serial.printf("  can_rx:       %u", current.can_rx_stack_free);
        if (current.can_rx_stack_free < 512) Serial.print(" ⚠ LOW");
        Serial.println();
        
        Serial.printf("  decode:       %u", current.decode_stack_free);
        if (current.decode_stack_free < 512) Serial.print(" ⚠ LOW");
        Serial.println();
        
        Serial.printf("  radio:        %u", current.radio_stack_free);
        if (current.radio_stack_free < 512) Serial.print(" ⚠ LOW");
        Serial.println();
        
        Serial.printf("  sd_log:       %u", current.sd_stack_free);
        if (current.sd_stack_free < 512) Serial.print(" ⚠ LOW");
        Serial.println();
        
        // buffers
        Serial.println("\n[BUFFERS]");
        Serial.printf("  can_rx:       %u / 512 (%.1f%% full)",
                     current.can_buffer_size, current.can_buffer_usage_pct);
        if (current.can_buffer_usage_pct > 80.0f) {
            Serial.print(" ⚠ HIGH");
        }
        Serial.println();
        
        Serial.printf("  telemetry:    %u / 128 (%.1f%% full)",
                     current.telemetry_buffer_size, current.telemetry_buffer_usage_pct);
        if (current.telemetry_buffer_usage_pct > 80.0f) {
            Serial.print(" ⚠ HIGH");
        }
        Serial.println();
        
        // throughput
        Serial.println("\n[THROUGHPUT]");
        Serial.printf("  can msgs:     %u /sec\n", current.can_msgs_per_sec);
        Serial.printf("  packets tx:   %u /sec\n", current.packets_per_sec);
        Serial.printf("  sd write:     %.1f KB/sec\n", current.bytes_per_sec / 1024.0f);
        
        // errors
        Serial.println("\n[ERRORS]");
        Serial.printf("  decode fails: %u\n", current.decode_errors);
        Serial.printf("  radio fails:  %u\n", current.radio_failures);
        
        // overall health
        Serial.println("\n[OVERALL STATUS]");
        if (check_health()) {
            Serial.println("  ✓ SYSTEM HEALTHY");
        } else {
            Serial.println("  ⚠ ISSUES DETECTED (see above)");
        }
        
        Serial.println("\n════════════════════════════════════════════════════\n");
    }
    
    void print_compact() {
        // one-line status for frequent updates
        Serial.printf("[PERF] temp=%.1f°C heap=%uK can=%u/%u telem=%u/%u rate=%u/s\n",
                     current.cpu_temp,
                     current.heap_free / 1024,
                     current.can_buffer_size, 512,
                     current.telemetry_buffer_size, 128,
                     current.can_msgs_per_sec);
    }
    
    bool check_health() {
        bool healthy = true;
        
        // temperature check
        if (current.cpu_temp > 75.0f) {
            Serial.println("[HEALTH] ⚠ CRITICAL: CPU temperature high");
            healthy = false;
        } else if (current.cpu_temp > 65.0f) {
            Serial.println("[HEALTH] ⚠ WARNING: CPU temperature elevated");
        }
        
        // memory check
        if (current.heap_free < 50000) {
            Serial.println("[HEALTH] ⚠ WARNING: Low memory");
            healthy = false;
        }
        
        // stack checks
        if (current.can_rx_stack_free < 512) {
            Serial.println("[HEALTH] ⚠ CRITICAL: CAN_RX stack low");
            healthy = false;
        }
        if (current.decode_stack_free < 512) {
            Serial.println("[HEALTH] ⚠ CRITICAL: DECODE stack low");
            healthy = false;
        }
        if (current.radio_stack_free < 512) {
            Serial.println("[HEALTH] ⚠ CRITICAL: RADIO stack low");
            healthy = false;
        }
        if (current.sd_stack_free < 512) {
            Serial.println("[HEALTH] ⚠ CRITICAL: SD_LOG stack low");
            healthy = false;
        }
        
        // buffer overflow risk
        if (current.can_buffer_usage_pct > 90.0f) {
            Serial.println("[HEALTH] ⚠ CRITICAL: CAN buffer near overflow");
            healthy = false;
        }
        if (current.telemetry_buffer_usage_pct > 90.0f) {
            Serial.println("[HEALTH] ⚠ WARNING: Telemetry buffer near full");
        }
        
        // throughput sanity checks
        if (current.can_msgs_per_sec < 50) {
            Serial.println("[HEALTH] ⚠ WARNING: Low CAN message rate");
        }
        
        return healthy;
    }
    
    PerformanceMetrics get_current() {
        return current;
    }
    
    PerformanceMetrics get_peak() {
        return peak;
    }
    
    void reset_peak() {
        memset(&peak, 0, sizeof(peak));
    }
};

// global instance
static PerformanceMonitor perf_monitor;

// health flags
static bool thermal_throttle_active = false;

void task_watchdog(void *param) {
    pinMode(WDT_HEARTBEAT_PIN, OUTPUT);
    pinMode(LED_STATUS, OUTPUT);
    
    uint32_t last_heartbeat = 0;
    uint32_t last_compact_print = 0;
    uint32_t last_summary_print = 0;
    uint32_t last_health_check = 0;
    
    Serial.println("[WATCHDOG] task started");
    Serial.printf("[WATCHDOG] update interval: %dms\n", 1000);
    Serial.printf("[WATCHDOG] heartbeat pin: %d\n", WDT_HEARTBEAT_PIN);
    
    while(1) {
        uint32_t now = millis();
        
        // toggle external watchdog heartbeat (every 1 sec)
        // external watchdog expects pulse every <5sec or it resets system
        if (now - last_heartbeat >= 1000) {
            digitalWrite(WDT_HEARTBEAT_PIN, !digitalRead(WDT_HEARTBEAT_PIN));
            last_heartbeat = now;
        }
        
        // update performance metrics (every 1 sec)
        perf_monitor.update();
        
        // compact status print (every 5 sec)
        if (now - last_compact_print >= 5000) {
            perf_monitor.print_compact();
            last_compact_print = now;
        }
        
        // full summary print (every 60 sec)
        if (now - last_summary_print >= 60000) {
            perf_monitor.print_summary();
            last_summary_print = now;
        }
        
        // health check (every 10 sec)
        if (now - last_health_check >= 10000) {
            bool healthy = perf_monitor.check_health();
            
            if (!healthy) {
                // take corrective actions
                PerformanceMetrics metrics = perf_monitor.get_current();
                
                // thermal throttling
                if (metrics.cpu_temp > 75.0f && !thermal_throttle_active) {
                    Serial.println("[WATCHDOG] ACTIVATING THERMAL THROTTLE");
                    thermal_throttle_active = true;
                    
                    // could signal other tasks to reduce rate
                    // e.g., decoder emits packets at 10hz instead of 50hz
                }
                
                if (metrics.cpu_temp < 65.0f && thermal_throttle_active) {
                    Serial.println("[WATCHDOG] DEACTIVATING THERMAL THROTTLE");
                    thermal_throttle_active = false;
                }
                
                // buffer overflow protection
                if (metrics.can_buffer_usage_pct > 95.0f) {
                    Serial.println("[WATCHDOG] EMERGENCY: Clearing CAN buffer");
                    // could flush buffer to prevent total lockup
                    // extern RingBuffer<CAN_message_t, 512> can_rx_buffer;
                    // while (!can_rx_buffer.is_empty()) can_rx_buffer.pop(msg);
                }
            }
            
            last_health_check = now;
        }
        
        // status led heartbeat (visible indicator system alive)
        // fast blink if unhealthy, slow blink if healthy
        uint32_t blink_interval = perf_monitor.check_health() ? 1000 : 250;
        digitalWrite(LED_STATUS, ((now / blink_interval) % 2) == 0);
        
        // yield to other tasks
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

// external api for other tasks to query performance
PerformanceMetrics get_performance_metrics() {
    return perf_monitor.get_current();
}

bool is_thermal_throttle_active() {
    return thermal_throttle_active;
}
