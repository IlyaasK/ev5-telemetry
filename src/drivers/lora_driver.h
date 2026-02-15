// src/drivers/lora_driver.h
// LoRa radio driver wrapper

#ifndef LORA_DRIVER_H
#define LORA_DRIVER_H

#include <RH_RF95.h>

// lora configuration
#define LORA_FREQUENCY        915.0      // MHz (915 for US, 868 for EU)
#define LORA_TX_POWER         20         // dBm (max 20)
#define LORA_SPREADING_FACTOR 7          // 7=fast/short, 12=slow/long
#define LORA_BANDWIDTH        500000     // Hz (125k, 250k, 500k)
#define LORA_CODING_RATE      5          // 4/5 = 20% overhead

class LoRaDriver {
public:
    LoRaDriver(uint8_t cs_pin, uint8_t irq_pin, uint8_t rst_pin);
    
    // initialization
    bool begin();
    
    // transmission
    bool send(const uint8_t* data, uint8_t len, uint32_t timeout_ms = 500);
    
    // reception
    bool available();
    bool receive(uint8_t* buf, uint8_t* len);
    
    // signal quality
    int16_t get_rssi();  // received signal strength indicator (dBm)
    int8_t get_snr();    // signal-to-noise ratio (dB)
    
    // statistics
    uint32_t get_tx_count();
    uint32_t get_rx_count();
    uint32_t get_tx_failures();
    void print_stats();
    
private:
    RH_RF95 radio;
    uint8_t cs, irq, rst;
    
    // stats
    uint32_t tx_count = 0;
    uint32_t rx_count = 0;
    uint32_t tx_failures = 0;
    int16_t last_rssi = -999;
    int8_t last_snr = 0;
    uint32_t last_tx_time = 0;
};

#endif
