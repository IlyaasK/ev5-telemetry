// src/tasks/decoder_complete.cpp

#include "main.h"

// decoder state machine
struct DecoderState {
    // bms data (multiple messages)
    float pack_voltage;
    float pack_current;
    float pack_soc;
    float cell_voltages[96];  // assume 96 cells max
    uint8_t cell_count;
    float cell_temps[32];
    uint8_t temp_count;
    
    // motor controller data
    float motor_rpm;
    float motor_torque;
    float motor_temp;
    float inverter_temp;
    float dc_bus_voltage;
    
    // pedal sensors
    float apps1;  // accel pedal position sensor 1
    float apps2;
    float bse1;   // brake sensor encoder 1
    float bse2;
    float brake_pressure_front;
    float brake_pressure_rear;
    
    // wheel speeds
    float wheel_speed_fl;
    float wheel_speed_fr;
    float wheel_speed_rl;
    float wheel_speed_rr;
    
    // state flags
    bool imd_fault;
    bool bms_fault;
    bool inverter_fault;
    bool ready_to_drive;
    uint8_t drive_mode;
    
    // accumulators
    uint32_t energy_consumed_wh;
    uint16_t regen_this_lap_wh;
    
    // gps (if available)
    double latitude;
    double longitude;
    float gps_speed;
    uint8_t gps_satellites;
    
} decoder_state;

// helper: extract bits from can data (intel/motorola byte order)
uint32_t extract_signal_intel(const uint8_t* data, uint8_t start_bit, uint8_t length) {
    uint32_t result = 0;
    uint8_t start_byte = start_bit / 8;
    uint8_t start_bit_in_byte = start_bit % 8;
    
    for (uint8_t i = 0; i < length; i++) {
        uint8_t bit_pos = start_bit + i;
        uint8_t byte_pos = bit_pos / 8;
        uint8_t bit_in_byte = bit_pos % 8;
        
        if (data[byte_pos] & (1 << bit_in_byte)) {
            result |= (1 << i);
        }
    }
    
    return result;
}

// helper: apply scale/offset
float scale_signal(uint32_t raw, float scale, float offset, bool is_signed, uint8_t length) {
    if (is_signed) {
        // two's complement conversion
        if (raw & (1 << (length - 1))) {
            raw |= (0xFFFFFFFF << length);
        }
        int32_t signed_raw = (int32_t)raw;
        return (float)signed_raw * scale + offset;
    } else {
        return (float)raw * scale + offset;
    }
}

// decode specific messages (based on typical fsae dbc)
void decode_bms_voltage_current(const uint8_t* data) {
    // example: BMS_PackData (0x123)
    // pack_voltage: start_bit=0, length=16, scale=0.1, offset=0
    // pack_current: start_bit=16, length=16, scale=0.1, offset=-1000 (signed)
    
    uint32_t raw_voltage = extract_signal_intel(data, 0, 16);
    decoder_state.pack_voltage = scale_signal(raw_voltage, 0.1f, 0.0f, false, 16);
    
    uint32_t raw_current = extract_signal_intel(data, 16, 16);
    decoder_state.pack_current = scale_signal(raw_current, 0.1f, -1000.0f, true, 16);
    
    uint32_t raw_soc = extract_signal_intel(data, 32, 8);
    decoder_state.pack_soc = scale_signal(raw_soc, 0.5f, 0.0f, false, 8);  // 0-100%
}

void decode_bms_cell_voltages(const uint8_t* data, uint8_t group) {
    // example: BMS_CellVoltages_0 (0x124) - carries 4 cells
    // each cell: 12 bits, scale=0.001, offset=0 (millivolts)
    
    for (uint8_t i = 0; i < 4; i++) {
        uint8_t cell_idx = group * 4 + i;
        if (cell_idx < 96) {
            uint32_t raw = extract_signal_intel(data, i * 12, 12);
            decoder_state.cell_voltages[cell_idx] = scale_signal(raw, 0.001f, 0.0f, false, 12);
        }
    }
}

void decode_motor_controller(const uint8_t* data) {
    // example: MC_Temperatures (0x0A0)
    uint32_t raw_motor_temp = extract_signal_intel(data, 0, 16);
    decoder_state.motor_temp = scale_signal(raw_motor_temp, 0.1f, -40.0f, true, 16);
    
    uint32_t raw_inv_temp = extract_signal_intel(data, 16, 16);
    decoder_state.inverter_temp = scale_signal(raw_inv_temp, 0.1f, -40.0f, true, 16);
}

void decode_motor_speed_torque(const uint8_t* data) {
    // example: MC_Velocity (0x0A1)
    uint32_t raw_rpm = extract_signal_intel(data, 0, 16);
    decoder_state.motor_rpm = scale_signal(raw_rpm, 1.0f, 0.0f, true, 16);
    
    uint32_t raw_torque = extract_signal_intel(data, 16, 16);
    decoder_state.motor_torque = scale_signal(raw_torque, 0.1f, 0.0f, true, 16);
}

void decode_pedals(const uint8_t* data) {
    // example: Pedals_Data (0x200)
    uint32_t raw_apps1 = extract_signal_intel(data, 0, 10);
    decoder_state.apps1 = scale_signal(raw_apps1, 0.1f, 0.0f, false, 10);  // 0-100%
    
    uint32_t raw_apps2 = extract_signal_intel(data, 10, 10);
    decoder_state.apps2 = scale_signal(raw_apps2, 0.1f, 0.0f, false, 10);
    
    uint32_t raw_brake_front = extract_signal_intel(data, 20, 12);
    decoder_state.brake_pressure_front = scale_signal(raw_brake_front, 1.0f, 0.0f, false, 12);  // psi
    
    uint32_t raw_brake_rear = extract_signal_intel(data, 32, 12);
    decoder_state.brake_pressure_rear = scale_signal(raw_brake_rear, 1.0f, 0.0f, false, 12);
}

void decode_wheel_speeds(const uint8_t* data) {
    // example: WheelSpeeds (0x201)
    uint32_t raw_fl = extract_signal_intel(data, 0, 16);
    decoder_state.wheel_speed_fl = scale_signal(raw_fl, 0.01f, 0.0f, false, 16);  // km/h
    
    uint32_t raw_fr = extract_signal_intel(data, 16, 16);
    decoder_state.wheel_speed_fr = scale_signal(raw_fr, 0.01f, 0.0f, false, 16);
    
    uint32_t raw_rl = extract_signal_intel(data, 32, 16);
    decoder_state.wheel_speed_rl = scale_signal(raw_rl, 0.01f, 0.0f, false, 16);
    
    uint32_t raw_rr = extract_signal_intel(data, 48, 16);
    decoder_state.wheel_speed_rr = scale_signal(raw_rr, 0.01f, 0.0f, false, 16);
}

void decode_state_flags(const uint8_t* data) {
    // example: VCU_State (0x300)
    uint32_t flags = extract_signal_intel(data, 0, 8);
    
    decoder_state.ready_to_drive = flags & 0x01;
    decoder_state.imd_fault = flags & 0x02;
    decoder_state.bms_fault = flags & 0x04;
    decoder_state.inverter_fault = flags & 0x08;
    decoder_state.drive_mode = (flags >> 4) & 0x03;  // bits 4-5
}

// pack decoder state into telemetry packet
void pack_telemetry_packet(TelemetryPacket* pkt) {
    pkt->battery_voltage = pack_float(decoder_state.pack_voltage, 10.0f);
    pkt->battery_current = pack_float(decoder_state.pack_current, 10.0f);
    
    pkt->motor_rpm = (uint16_t)decoder_state.motor_rpm;
    pkt->motor_temp = pack_float(decoder_state.motor_temp, 10.0f);
    pkt->inverter_temp = pack_float(decoder_state.inverter_temp, 10.0f);
    
    // average apps1/apps2 for throttle position
    float avg_throttle = (decoder_state.apps1 + decoder_state.apps2) / 2.0f;
    pkt->throttle_position = pack_float(avg_throttle, 10.0f);
    
    pkt->brake_pressure = pack_float(decoder_state.brake_pressure_front, 10.0f);
    
    // calculate speed from wheel speeds (average of all 4)
    float avg_speed = (decoder_state.wheel_speed_fl + decoder_state.wheel_speed_fr +
                       decoder_state.wheel_speed_rl + decoder_state.wheel_speed_rr) / 4.0f;
    pkt->speed_kmh = pack_float(avg_speed, 10.0f);
    
    // find min/max cell voltages
    float min_cell = 5.0f, max_cell = 0.0f;
    uint8_t min_idx = 0, max_idx = 0;
    
    for (uint8_t i = 0; i < decoder_state.cell_count; i++) {
        if (decoder_state.cell_voltages[i] < min_cell) {
            min_cell = decoder_state.cell_voltages[i];
            min_idx = i;
        }
        if (decoder_state.cell_voltages[i] > max_cell) {
            max_cell = decoder_state.cell_voltages[i];
            max_idx = i;
        }
    }
    
    pkt->cell_voltage_min = pack_float(min_cell, 1000.0f);
    pkt->cell_voltage_max = pack_float(max_cell, 1000.0f);
    pkt->cell_min_id = min_idx;
    pkt->cell_max_id = max_idx;
    
    // temps (use decoder state values)
    pkt->temp_motor = pack_float(decoder_state.motor_temp, 10.0f);
    pkt->temp_inverter = pack_float(decoder_state.inverter_temp, 10.0f);
    pkt->temp_battery = pack_float(decoder_state.cell_temps[0], 10.0f);  // use first temp sensor
    pkt->temp_ambient = pack_float(20.0f, 10.0f);  // placeholder
    
    // state flags (pack into bitfield)
    pkt->state_flags = 0;
    if (decoder_state.ready_to_drive) pkt->state_flags |= FLAG_RTD;
    if (decoder_state.imd_fault) pkt->state_flags |= FLAG_IMD_FAULT;
    if (decoder_state.bms_fault) pkt->state_flags |= FLAG_BMS_FAULT;
    if (decoder_state.inverter_fault) pkt->state_flags |= FLAG_INVERTER_FAULT;
    pkt->state_flags |= (decoder_state.drive_mode << 5);
    
    // energy tracking
    pkt->energy_consumed_wh = decoder_state.energy_consumed_wh;
    pkt->regen_wh = decoder_state.regen_this_lap_wh;
    
    // gps (if available)
    pkt->latitude = (int32_t)(decoder_state.latitude * 1e7);
    pkt->longitude = (int32_t)(decoder_state.longitude * 1e7);
    pkt->gps_speed = pack_float(decoder_state.gps_speed, 100.0f);
}

void task_decoder(void *param) {
    CAN_message_t msg;
    uint32_t decode_errors = 0;
    uint32_t last_packet_time = 0;
    uint8_t packet_seq = 0;
    
    Serial.println("[DECODE] task started");
    
    // init decoder state
    memset(&decoder_state, 0, sizeof(decoder_state));
    decoder_state.cell_count = 96;  // configure based on your pack
    decoder_state.temp_count = 32;
    
    while(1) {
        if (can_rx_buffer.pop(msg)) {
            stats.can_msgs_received++;
            
            // dispatch to appropriate decoder based on CAN ID
            switch(msg.id) {
                // BMS messages
                case 0x123:
                    decode_bms_voltage_current(msg.buf);
                    break;
                
                case 0x124:  // cell voltages group 0
                    decode_bms_cell_voltages(msg.buf, 0);
                    break;
                case 0x125:  // cell voltages group 1
                    decode_bms_cell_voltages(msg.buf, 1);
                    break;
                // ... continue for all cell voltage groups
                
                // motor controller messages
                case 0x0A0:
                    decode_motor_controller(msg.buf);
                    break;
                case 0x0A1:
                    decode_motor_speed_torque(msg.buf);
                    break;
                
                // pedal sensors
                case 0x200:
                    decode_pedals(msg.buf);
                    break;
                
                // wheel speeds
                case 0x201:
                    decode_wheel_speeds(msg.buf);
                    break;
                
                // state flags
                case 0x300:
                    decode_state_flags(msg.buf);
                    break;
                
                default:
                    decode_errors++;
                    if (decode_errors % 100 == 0) {
                        Serial.printf("[DECODE] unknown CAN ID: 0x%03X\n", msg.id);
                    }
                    break;
            }
            
            stats.can_msgs_decoded++;
        }
        
        // emit telemetry packet at 50hz
        if (millis() - last_packet_time >= 20) {
            TelemetryPacket pkt;
            memset(&pkt, 0, sizeof(pkt));
            
            // pack current state into packet
            pack_telemetry_packet(&pkt);
            
            // finalize packet metadata
            pkt.timestamp_ms = millis();
            pkt.packet_seq = packet_seq++;
            pkt.can_rx_count = stats.can_msgs_received;
            pkt.radio_rssi = lora.lastRssi();
            pkt.checksum = calc_checksum(&pkt);
            
            // push to tx buffer
            if (!telemetry_buffer.push(pkt)) {
                Serial.println("[DECODE] WARNING: tx buffer full!");
            }
            
            last_packet_time = millis();
        }
        
        taskYIELD();
    }
}
