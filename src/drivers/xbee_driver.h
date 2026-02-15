// src/drivers/xbee_driver.h
// XBee radio driver for mesh backup

#ifndef XBEE_DRIVER_H
#define XBEE_DRIVER_H

#include <Arduino.h>

#define XBEE_MAX_PAYLOAD 100

class XBeeDriver {
public:
    XBeeDriver(HardwareSerial* serial, uint32_t baud = 115200);
    
    // initialization
    bool begin();
    
    // transmission (broadcast mode)
    bool send(const uint8_t* data, uint8_t len);
    
    // reception
    bool available();
    bool receive(uint8_t* buf, uint8_t* len);
    
    // statistics
    uint32_t get_tx_count();
    uint32_t get_rx_count();
    void print_stats();
    
private:
    HardwareSerial* serial_port;
    uint32_t baud_rate;
    
    uint32_t tx_count = 0;
    uint32_t rx_count = 0;
};

#endif
