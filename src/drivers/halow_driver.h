// src/drivers/halow_driver.h
// HaLow (802.11ah) driver for WM1302 module

#ifndef HALOW_DRIVER_H
#define HALOW_DRIVER_H

#include <Arduino.h>
#include <SPI.h>

// WM1302 SPI commands (from datasheet)
#define HALOW_CMD_INIT      0x01
#define HALOW_CMD_SEND      0x02
#define HALOW_CMD_RECV      0x03
#define HALOW_CMD_STATUS    0x04
#define HALOW_CMD_RESET     0x05

// network configuration
#define HALOW_SSID          "EV5_TELEMETRY"
#define HALOW_PASSWORD      "fsae2026"
#define HALOW_CHANNEL       1   // 902-928 MHz band

class HaLowDriver {
public:
    HaLowDriver(uint8_t cs_pin, uint8_t rst_pin, SPIClass* spi = &SPI);
    
    // initialization
    bool begin();
    bool connect(const char* ssid, const char* password);
    bool disconnect();
    
    // station mode (car connects to pit AP)
    bool connect_to_ap(const char* ssid, const char* pass);
    
    // ap mode (car acts as access point)
    bool start_ap(const char* ssid, const char* pass);
    
    // transmission (raw packets)
    bool send(const uint8_t* data, uint16_t len);
    bool send_to(const uint8_t* data, uint16_t len, const uint8_t* mac_addr);
    
    // reception
    bool available();
    uint16_t receive(uint8_t* buf, uint16_t max_len);
    
    // tcp/ip mode (if using ip stack)
    bool tcp_connect(const char* host, uint16_t port);
    bool tcp_send(const uint8_t* data, uint16_t len);
    uint16_t tcp_receive(uint8_t* buf, uint16_t max_len);
    
    // status
    bool is_connected();
    int8_t get_rssi();
    uint32_t get_tx_count();
    uint32_t get_rx_count();
    uint32_t get_errors();
    
    void print_stats();
    
private:
    SPIClass* spi_bus;
    uint8_t cs, rst;
    
    // state
    bool connected;
    bool ap_mode;
    
    // statistics
    uint32_t tx_count;
    uint32_t rx_count;
    uint32_t error_count;
    int8_t last_rssi;
    
    // spi helpers
    void spi_write(uint8_t cmd, const uint8_t* data, uint16_t len);
    void spi_read(uint8_t cmd, uint8_t* data, uint16_t len);
    uint8_t spi_command(uint8_t cmd);
    
    // internal
    bool wait_ready(uint32_t timeout_ms = 1000);
    void hardware_reset();
};

#endif
