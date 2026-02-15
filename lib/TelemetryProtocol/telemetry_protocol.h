// lib/TelemetryProtocol/telemetry_protocol.h

#ifndef TELEMETRY_PROTOCOL_H
#define TELEMETRY_PROTOCOL_H

#include <stdint.h>

// packet format (71 bytes, optimized for lora airtime)
struct __attribute__((packed)) TelemetryPacket {
    uint32_t timestamp_ms;        // 4 bytes
    
    // critical signals (high frequency)
    uint16_t battery_voltage;     // scaled *10 (0-5000 = 0.0-500.0v)
    uint16_t battery_current;     // scaled *10 (-500 to +500a)
    uint16_t motor_rpm;           // 0-20000
    uint16_t motor_temp;          // scaled *10 (0-2000 = 0-200°C)
    uint16_t inverter_temp;       
    uint16_t throttle_position;   // 0-1000 (0-100%)
    uint16_t brake_pressure;      // psi *10
    uint16_t speed_kmh;           // *10
    
    // battery cell voltages (8 modules, min/max)
    uint16_t cell_voltage_min;    // *1000 (2500-4200 = 2.5-4.2v)
    uint16_t cell_voltage_max;
    uint8_t cell_min_id;          // which cell
    uint8_t cell_max_id;
    
    // temps (4 critical sensors)
    uint16_t temp_motor;
    uint16_t temp_inverter;
    uint16_t temp_battery;
    uint16_t temp_ambient;
    
    // state flags (bit-packed)
    uint16_t state_flags;         
    // bit 0: ready_to_drive
    // bit 1: brake_light
    // bit 2: imd_fault
    // bit 3: bms_fault
    // bit 4: inverter_fault
    // bit 5-7: drive_mode (0=eco, 1=normal, 2=sport)
    // bit 8-15: reserved
    
    // accumulators (for lap statistics)
    uint32_t energy_consumed_wh;  // total energy
    uint16_t regen_wh;            // regen this lap
    
    // gps (if available)
    int32_t latitude;             // *1e7
    int32_t longitude;            // *1e7
    uint16_t gps_speed;           // cm/s
    
    // diagnostics
    uint16_t can_rx_count;        // msgs received this second
    uint8_t packet_seq;           // sequence number (detect drops)
    uint8_t radio_rssi;           // signal strength
    
    uint8_t checksum;             // xor of all bytes
};

// packet id for deduplication
inline uint32_t get_packet_id(const TelemetryPacket *pkt) {
    return pkt->timestamp_ms;
}

// checksum calculation
inline uint8_t calc_checksum(const TelemetryPacket *pkt) {
    uint8_t sum = 0;
    const uint8_t *bytes = (const uint8_t*)pkt;
    for (size_t i = 0; i < sizeof(TelemetryPacket) - 1; i++) {
        sum ^= bytes[i];
    }
    return sum;
}

// state flag helpers
#define FLAG_RTD            (1 << 0)
#define FLAG_BRAKE_LIGHT    (1 << 1)
#define FLAG_IMD_FAULT      (1 << 2)
#define FLAG_BMS_FAULT      (1 << 3)
#define FLAG_INVERTER_FAULT (1 << 4)

inline bool is_rtd(const TelemetryPacket *pkt) {
    return pkt->state_flags & FLAG_RTD;
}

inline uint8_t get_drive_mode(const TelemetryPacket *pkt) {
    return (pkt->state_flags >> 5) & 0x07;
}

#endif
