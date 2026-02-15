#!/usr/bin/env python3
# pit/telemetry_receiver.py

import serial
import struct
import threading
import time
from collections import deque
from influxdb_client import InfluxDBClient, Point
from influxdb_client.client.write_api import ASYNCHRONOUS

# telemetry packet format (matches c struct)
PACKET_FORMAT = '<I16H2B2H4HH2I2iHHBBB'  # 71 bytes
PACKET_SIZE = struct.calcsize(PACKET_FORMAT)

class TelemetryPacket:
    def __init__(self, data):
        unpacked = struct.unpack(PACKET_FORMAT, data)
        
        self.timestamp_ms = unpacked[0]
        self.battery_voltage = unpacked[1] / 10.0  # scale back
        self.battery_current = unpacked[2] / 10.0
        self.motor_rpm = unpacked[3]
        self.motor_temp = unpacked[4] / 10.0
        self.inverter_temp = unpacked[5] / 10.0
        self.throttle_position = unpacked[6] / 10.0
        self.brake_pressure = unpacked[7] / 10.0
        self.speed_kmh = unpacked[8] / 10.0
        
        self.cell_voltage_min = unpacked[9] / 1000.0
        self.cell_voltage_max = unpacked[10] / 1000.0
        self.cell_min_id = unpacked[11]
        self.cell_max_id = unpacked[12]
        
        self.temp_motor = unpacked[13] / 10.0
        self.temp_inverter = unpacked[14] / 10.0
        self.temp_battery = unpacked[15] / 10.0
        self.temp_ambient = unpacked[16] / 10.0
        
        self.state_flags = unpacked[17]
        
        self.energy_consumed_wh = unpacked[18]
        self.regen_wh = unpacked[19]
        
        self.latitude = unpacked[20] / 1e7
        self.longitude = unpacked[21] / 1e7
        self.gps_speed = unpacked[22] / 100.0
        
        self.can_rx_count = unpacked[23]
        self.packet_seq = unpacked[24]
        self.radio_rssi = unpacked[25]
        
        self.checksum = unpacked[26]
        
    def validate_checksum(self, raw_data):
        calc = 0
        for byte in raw_data[:-1]:
            calc ^= byte
        return calc == self.checksum
    
    def to_influx_point(self):
        point = Point("telemetry")
        point.time(self.timestamp_ms * 1_000_000)  # ms to ns
        
        # fields
        point.field("battery_voltage", self.battery_voltage)
        point.field("battery_current", self.battery_current)
        point.field("motor_rpm", self.motor_rpm)
        point.field("motor_temp", self.motor_temp)
        point.field("speed_kmh", self.speed_kmh)
        point.field("throttle_position", self.throttle_position)
        point.field("brake_pressure", self.brake_pressure)
        point.field("cell_voltage_min", self.cell_voltage_min)
        point.field("cell_voltage_max", self.cell_voltage_max)
        point.field("energy_consumed_wh", self.energy_consumed_wh)
        
        # tags
        point.tag("source", "lora")
        point.tag("rtd", "yes" if (self.state_flags & 0x01) else "no")
        
        return point

class DualReceiver:
    def __init__(self, lora_port='/dev/ttyUSB0', xbee_port='/dev/ttyUSB1',
                 influx_url='http://localhost:8086', influx_token='', 
                 influx_org='fsae', influx_bucket='telemetry'):
        
        # serial ports
        self.lora = serial.Serial(lora_port, 115200, timeout=1)
        self.xbee = serial.Serial(xbee_port, 115200, timeout=1)
        
        # influxdb client
        self.influx = InfluxDBClient(url=influx_url, token=influx_token, org=influx_org)
        self.write_api = self.influx.write_api(write_options=ASYNCHRONOUS)
        self.bucket = influx_bucket
        self.org = influx_org
        
        # dedup cache
        self.packet_cache = deque(maxlen=200)
        
        # stats
        self.packets_received = {'lora': 0, 'xbee': 0}
        self.packets_dropped = {'checksum': 0, 'duplicate': 0}
        
        self.running = True
        
    def process_packet(self, raw_data, source):
        if len(raw_data) != PACKET_SIZE:
            print(f"[{source}] invalid packet size: {len(raw_data)}")
            return
        
        try:
            pkt = TelemetryPacket(raw_data)
            
            # validate checksum
            if not pkt.validate_checksum(raw_data):
                self.packets_dropped['checksum'] += 1
                print(f"[{source}] checksum fail (seq={pkt.packet_seq})")
                return
            
            # dedup check
            pkt_id = (pkt.timestamp_ms, pkt.packet_seq)
            if pkt_id in self.packet_cache:
                self.packets_dropped['duplicate'] += 1
                return
            
            self.packet_cache.append(pkt_id)
            self.packets_received[source] += 1
            
            # write to influx
            point = pkt.to_influx_point()
            point.tag("source", source)
            self.write_api.write(bucket=self.bucket, org=self.org, record=point)
            
            # console output (sampled)
            if pkt.packet_seq % 50 == 0:
                print(f"[{source}] seq={pkt.packet_seq:3d} "
                      f"batt={pkt.battery_voltage:5.1f}V "
                      f"current={pkt.battery_current:5.1f}A "
                      f"speed={pkt.speed_kmh:4.1f}km/h "
                      f"rssi={pkt.radio_rssi}dBm")
            
        except Exception as e:
            print(f"[{source}] error: {e}")
    
    def lora_thread(self):
        print("[lora] thread started")
        while self.running:
            try:
                data = self.lora.read(PACKET_SIZE)
                if len(data) == PACKET_SIZE:
                    self.process_packet(data, 'lora')
            except Exception as e:
                print(f"[lora] error: {e}")
                time.sleep(1)
    
    def xbee_thread(self):
        print("[xbee] thread started")
        buffer = bytearray()
        
        while self.running:
            try:
                # xbee uses framing: 0xAA <packet> 0x55
                byte = self.xbee.read(1)
                if byte == b'\xAA':
                    # start of packet
                    data = self.xbee.read(PACKET_SIZE)
                    end = self.xbee.read(1)
                    if end == b'\x55' and len(data) == PACKET_SIZE:
                        self.process_packet(data, 'xbee')
            except Exception as e:
                print(f"[xbee] error: {e}")
                time.sleep(1)
    
    def stats_thread(self):
        while self.running:
            time.sleep(10)
            print(f"\n=== STATS ===")
            print(f"lora rx: {self.packets_received['lora']}")
            print(f"xbee rx: {self.packets_received['xbee']}")
            print(f"checksum drops: {self.packets_dropped['checksum']}")
            print(f"duplicates: {self.packets_dropped['duplicate']}")
            print(f"=============\n")
    
    def run(self):
        # start threads
        threads = [
            threading.Thread(target=self.lora_thread, daemon=True),
            threading.Thread(target=self.xbee_thread, daemon=True),
            threading.Thread(target=self.stats_thread, daemon=True)
        ]
        
        for t in threads:
            t.start()
        
        print("receiver running (ctrl-c to stop)")
        
        try:
            while True:
                time.sleep(1)
        except KeyboardInterrupt:
            print("\nstopping...")
            self.running = False
            self.influx.close()

if __name__ == "__main__":
    import argparse
    
    parser = argparse.ArgumentParser()
    parser.add_argument('--lora-port', default='/dev/ttyUSB0')
    parser.add_argument('--xbee-port', default='/dev/ttyUSB1')
    parser.add_argument('--influx-url', default='http://localhost:8086')
    parser.add_argument('--influx-token', required=True)
    parser.add_argument('--influx-org', default='fsae')
    parser.add_argument('--influx-bucket', default='telemetry')
    args = parser.parse_args()
    
    receiver = DualReceiver(
        lora_port=args.lora_port,
        xbee_port=args.xbee_port,
        influx_url=args.influx_url,
        influx_token=args.influx_token,
        influx_org=args.influx_org,
        influx_bucket=args.influx_bucket
    )
    
    receiver.run()
