#!/usr/bin/env python3
"""
LoRa/XBee Range Test
Monitors packet loss and signal strength at various distances
"""

import serial
import struct
import time
import argparse
from collections import deque
from datetime import datetime

PACKET_SIZE = 71

class RangeTest:
    def __init__(self, port, baud=115200, source='lora'):
        """
        args:
            port: serial port for lora/xbee receiver
            baud: baud rate (default 115200)
            source: 'lora' or 'xbee'
        """
        self.port = port
        self.source = source
        
        try:
            self.serial = serial.Serial(port, baud, timeout=1)
            print(f"[{source.upper()}] connected to {port}")
        except Exception as e:
            print(f"[{source.upper()}] ERROR: {e}")
            raise
        
        # statistics
        self.packets_received = 0
        self.packets_lost = 0
        self.last_seq = -1
        self.seq_errors = 0
        
        # rssi tracking
        self.rssi_history = deque(maxlen=100)
        self.rssi_min = 0
        self.rssi_max = -200
        
        # timing
        self.start_time = time.time()
        self.last_report_time = time.time()
        
    def parse_packet(self, data):
        """parse telemetry packet"""
        if len(data) != PACKET_SIZE:
            return None
        
        try:
            # unpack key fields
            # (full struct parsing not needed for range test)
            timestamp_ms = struct.unpack('<I', data[0:4])[0]
            packet_seq = data[67]  # sequence number offset
            rssi = struct.unpack('b', bytes([data[68]]))[0]  # signed byte
            checksum = data[70]
            
            # validate checksum
            calc_checksum = 0
            for byte in data[:-1]:
                calc_checksum ^= byte
            
            if calc_checksum != checksum:
                return None
            
            return {
                'timestamp': timestamp_ms,
                'seq': packet_seq,
                'rssi': rssi,
                'valid': True
            }
        except Exception as e:
            print(f"[{self.source.upper()}] parse error: {e}")
            return None
    
    def update_stats(self, packet):
        """update statistics from received packet"""
        self.packets_received += 1
        
        # check sequence number
        if self.last_seq != -1:
            expected_seq = (self.last_seq + 1) % 256
            
            if packet['seq'] != expected_seq:
                # calculate packets lost
                if packet['seq'] > expected_seq:
                    lost = packet['seq'] - expected_seq
                else:
                    lost = (256 - expected_seq) + packet['seq']
                
                self.packets_lost += lost
                self.seq_errors += 1
                
                print(f"[{self.source.upper()}] LOSS: expected seq={expected_seq}, "
                      f"got seq={packet['seq']} (lost {lost} packets)")
        
        self.last_seq = packet['seq']
        
        # track rssi
        rssi = packet['rssi']
        self.rssi_history.append(rssi)
        self.rssi_min = min(self.rssi_min, rssi)
        self.rssi_max = max(self.rssi_max, rssi)
    
    def print_report(self, force=False):
        """print statistics report"""
        now = time.time()
        
        # report every 10 seconds or if forced
        if not force and (now - self.last_report_time < 10.0):
            return
        
        elapsed = now - self.start_time
        total_packets = self.packets_received + self.packets_lost
        
        if total_packets == 0:
            return
        
        loss_pct = (self.packets_lost / total_packets) * 100.0
        packet_rate = self.packets_received / elapsed
        
        # calculate rssi stats
        if self.rssi_history:
            rssi_avg = sum(self.rssi_history) / len(self.rssi_history)
            rssi_current = self.rssi_history[-1]
        else:
            rssi_avg = 0
            rssi_current = 0
        
        print(f"\n{'='*60}")
        print(f"[{self.source.upper()}] RANGE TEST REPORT")
        print(f"{'='*60}")
        print(f"elapsed time:     {elapsed:.1f}s")
        print(f"packets received: {self.packets_received}")
        print(f"packets lost:     {self.packets_lost}")
        print(f"total packets:    {total_packets}")
        print(f"loss rate:        {loss_pct:.2f}%")
        print(f"sequence errors:  {self.seq_errors}")
        print(f"packet rate:      {packet_rate:.1f} packets/sec")
        print(f"\nRSSI statistics:")
        print(f"  current: {rssi_current} dBm")
        print(f"  average: {rssi_avg:.1f} dBm")
        print(f"  min:     {self.rssi_min} dBm")
        print(f"  max:     {self.rssi_max} dBm")
        
        # signal quality assessment
        if rssi_avg >= -60:
            quality = "EXCELLENT"
        elif rssi_avg >= -80:
            quality = "GOOD"
        elif rssi_avg >= -100:
            quality = "FAIR"
        elif rssi_avg >= -115:
            quality = "MARGINAL"
        else:
            quality = "POOR"
        
        print(f"  quality: {quality}")
        print(f"{'='*60}\n")
        
        self.last_report_time = now
    
    def run(self, duration=None):
        """
        run range test
        
        args:
            duration: test duration in seconds (None = infinite)
        """
        print(f"\n[{self.source.upper()}] starting range test")
        if duration:
            print(f"[{self.source.upper()}] duration: {duration}s")
        print(f"[{self.source.upper()}] press ctrl+c to stop\n")
        
        start_time = time.time()
        
        try:
            while True:
                # check duration
                if duration and (time.time() - start_time > duration):
                    print(f"\n[{self.source.upper()}] test duration reached")
                    break
                
                # read packet
                data = self.serial.read(PACKET_SIZE)
                
                if len(data) == PACKET_SIZE:
                    packet = self.parse_packet(data)
                    
                    if packet and packet['valid']:
                        self.update_stats(packet)
                        
                        # print inline updates (every 50 packets)
                        if self.packets_received % 50 == 0:
                            total = self.packets_received + self.packets_lost
                            loss_pct = (self.packets_lost / total) * 100 if total > 0 else 0
                            print(f"[{self.source.upper()}] seq={packet['seq']:3d} "
                                  f"rssi={packet['rssi']:4d}dBm "
                                  f"rx={self.packets_received:5d} "
                                  f"loss={loss_pct:5.2f}%")
                    
                    # periodic report
                    self.print_report()
                    
        except KeyboardInterrupt:
            print(f"\n\n[{self.source.upper()}] stopped by user")
        
        # final report
        self.print_report(force=True)
        
        # save log
        self.save_log()
    
    def save_log(self):
        """save test results to file"""
        timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        filename = f"range_test_{self.source}_{timestamp}.txt"
        
        elapsed = time.time() - self.start_time
        total = self.packets_received + self.packets_lost
        loss_pct = (self.packets_lost / total) * 100 if total > 0 else 0
        rssi_avg = sum(self.rssi_history) / len(self.rssi_history) if self.rssi_history else 0
        
        with open(filename, 'w') as f:
            f.write("="*60 + "\n")
            f.write(f"RANGE TEST LOG - {self.source.upper()}\n")
            f.write("="*60 + "\n")
            f.write(f"date: {datetime.now().strftime('%Y-%m-%d %H:%M:%S')}\n")
            f.write(f"port: {self.port}\n")
            f.write(f"duration: {elapsed:.1f}s\n\n")
            
            f.write("RESULTS:\n")
            f.write(f"  packets received: {self.packets_received}\n")
            f.write(f"  packets lost:     {self.packets_lost}\n")
            f.write(f"  total packets:    {total}\n")
            f.write(f"  loss rate:        {loss_pct:.2f}%\n")
            f.write(f"  sequence errors:  {self.seq_errors}\n\n")
            
            f.write("RSSI:\n")
            f.write(f"  average: {rssi_avg:.1f} dBm\n")
            f.write(f"  min:     {self.rssi_min} dBm\n")
            f.write(f"  max:     {self.rssi_max} dBm\n\n")
            
            f.write("RAW DATA:\n")
            f.write("seq,rssi\n")
            # would log individual packets here if needed
        
        print(f"\n[{self.source.upper()}] log saved to {filename}")

def main():
    parser = argparse.ArgumentParser(description='LoRa/XBee Range Test')
    parser.add_argument('--port', required=True,
                       help='Serial port (e.g., /dev/ttyUSB0)')
    parser.add_argument('--baud', type=int, default=115200,
                       help='Baud rate (default: 115200)')
    parser.add_argument('--source', choices=['lora', 'xbee'], default='lora',
                       help='Radio source (default: lora)')
    parser.add_argument('--duration', type=int,
                       help='Test duration in seconds (default: infinite)')
    
    args = parser.parse_args()
    
    # create tester
    tester = RangeTest(port=args.port, baud=args.baud, source=args.source)
    
    # run test
    tester.run(duration=args.duration)

if __name__ == "__main__":
    main()
