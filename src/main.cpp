// src/main.cpp

#include <Arduino.h>
#include <FlexCAN_T4.h>
#include <RH_RF95.h>
#include <SdFat.h>

#include "telemetry_protocol.h"
#include "ring_buffer.h"
#include "can_decoder.h"
#include "gps_driver.h"

// freertos includes
#include <FreeRTOS_TEENSY4.h>

// hardware pins
#define CAN1_TX 22
#define CAN1_RX 23
#define CAN2_TX 0
#define CAN2_RX 1

#define LORA_CS   10
#define LORA_IRQ  9
#define LORA_RST  8

#define XBEE_TX   7
#define XBEE_RX   6

#define LED_STATUS 13
#define LED_CAN    14
#define LED_RADIO  15

// can interfaces
FlexCAN_T4<CAN1, RX_SIZE_256, TX_SIZE_16> can_ecu;
FlexCAN_T4<CAN2, RX_SIZE_256, TX_SIZE_16> can_dash;

// lora radio
RH_RF95 lora(LORA_CS, LORA_IRQ);

// sd card
SdFat sd;
File logfile;

// ring buffers (lockfree inter-task communication)
RingBuffer<CAN_message_t, 512> can_rx_buffer;
RingBuffer<TelemetryPacket, 128> telemetry_buffer;

// statistics
struct Stats {
    uint32_t can_msgs_received = 0;
    uint32_t can_msgs_decoded = 0;
    uint32_t lora_packets_sent = 0;
    uint32_t lora_failures = 0;
    uint32_t sd_bytes_written = 0;
    uint32_t loop_time_us = 0;
} stats;

// task handles
TaskHandle_t task_can_handle;
TaskHandle_t task_decode_handle;
TaskHandle_t task_radio_handle;
TaskHandle_t task_sd_handle;
TaskHandle_t task_watchdog_handle;

// forward declarations
void task_can_rx(void *param);
void task_decoder(void *param);
void task_radio_tx(void *param);
void task_sd_logger(void *param);
void task_watchdog(void *param);

void can_rx_callback(const CAN_message_t &msg);

GPSDriver gps(&Serial3);  // use serial3 for gps

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 3000);  // wait 3sec for serial
    
    Serial.println("\n=== EV5 TELEMETRY SYSTEM ===");
    Serial.println("build: " __DATE__ " " __TIME__);
    
    // gpio init
    pinMode(LED_STATUS, OUTPUT);
    pinMode(LED_CAN, OUTPUT);
    pinMode(LED_RADIO, OUTPUT);
    
    // can init
    Serial.print("init can...");
    can_ecu.begin();
    can_ecu.setBaudRate(1000000);  // 1mbps
    can_ecu.setMaxMB(16);
    can_ecu.enableFIFO();
    can_ecu.enableFIFOInterrupt();
    can_ecu.onReceive(can_rx_callback);
    
    can_dash.begin();
    can_dash.setBaudRate(250000);  // 250kbps
    can_dash.setMaxMB(8);
    Serial.println("ok");
    
    // lora init
    Serial.print("init lora...");
    pinMode(LORA_RST, OUTPUT);
    digitalWrite(LORA_RST, LOW);
    delay(10);
    digitalWrite(LORA_RST, HIGH);
    delay(10);
    
    if (!lora.init()) {
        Serial.println("FAILED");
        while(1) {
            digitalWrite(LED_STATUS, !digitalRead(LED_STATUS));
            delay(100);
        }
    }
    
    lora.setFrequency(915.0);
    lora.setTxPower(20, false);  // 100mw
    lora.setSpreadingFactor(7);  // fastest mode
    lora.setSignalBandwidth(500000);  // 500khz
    lora.setCodingRate4(5);  // 4/5 fec
    Serial.println("ok");
    
    // sd init
    Serial.print("init sd...");
    if (!sd.begin(BUILTIN_SDCARD, SD_SCK_MHZ(50))) {
        Serial.println("FAILED (continuing without sd)");
    } else {
        // create log file with timestamp
        char filename[32];
        snprintf(filename, sizeof(filename), "log_%lu.bin", millis());
        logfile = sd.open(filename, FILE_WRITE);
        Serial.printf("ok (%s)\n", filename);
    }
    
    // xbee init
    Serial2.begin(115200);  // xbee uart
    Serial.println("init xbee...ok");
    
    Serial.println("\ncreating tasks...");

    // gps init
    Serial.print("init gps...");
    gps.begin(9600);
    Serial.println("ok");

    xTaskCreate(task_gps, "GPS", 2048, NULL, 2, NULL);
    
    // create freertos tasks (priority: higher number = higher priority)
    xTaskCreate(task_can_rx,    "CAN_RX",    2048, NULL, 5, &task_can_handle);
    xTaskCreate(task_decoder,   "DECODE",    4096, NULL, 4, &task_decode_handle);
    xTaskCreate(task_radio_tx,  "RADIO",     2048, NULL, 3, &task_radio_handle);
    xTaskCreate(task_sd_logger, "SD_LOG",    4096, NULL, 2, &task_sd_handle);
    xTaskCreate(task_watchdog,  "WATCHDOG",  1024, NULL, 1, &task_watchdog_handle);
    
    Serial.println("starting scheduler...");
    vTaskStartScheduler();  // never returns
}

void loop() {
    // never reached (freertos takes over)
}

// can rx interrupt callback (isr context)
void can_rx_callback(const CAN_message_t &msg) {
    CAN_message_t copy = msg;
    copy.timestamp = micros();  // hw timestamp
    
    // push to buffer (lockfree, safe from isr)
    if (!can_rx_buffer.push(copy)) {
        stats.can_msgs_received++;  // count overflow
    }
    
    digitalWrite(LED_CAN, !digitalRead(LED_CAN));  // blink on activity
}

void task_gps(void *param) {
    while(1) {
        gps.update();
        
        if (gps.is_valid()) {
            decoder_state.latitude = gps.latitude();
            decoder_state.longitude = gps.longitude();
            decoder_state.gps_speed = gps.speed_kmh();
            decoder_state.gps_satellites = gps.satellites();
        }
        
        vTaskDelay(pdMS_TO_TICKS(100));  // 10hz update
    }
}
