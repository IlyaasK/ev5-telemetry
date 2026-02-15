// lib/GPS/gps_driver.h

#ifndef GPS_DRIVER_H
#define GPS_DRIVER_H

#include <Arduino.h>
#include <TinyGPS++.h>

class GPSDriver {
private:
    TinyGPSPlus gps;
    HardwareSerial* serial;
    
public:
    GPSDriver(HardwareSerial* ser) : serial(ser) {}
    
    void begin(uint32_t baud = 9600) {
        serial->begin(baud);
    }
    
    void update() {
        while (serial->available()) {
            char c = serial->read();
            gps.encode(c);
        }
    }
    
    bool is_valid() {
        return gps.location.isValid();
    }
    
    double latitude() {
        return gps.location.lat();
    }
    
    double longitude() {
        return gps.location.lng();
    }
    
    float speed_kmh() {
        return gps.speed.kmph();
    }
    
    uint8_t satellites() {
        return gps.satellites.value();
    }
    
    uint32_t age_ms() {
        return gps.location.age();
    }
};

#endif
