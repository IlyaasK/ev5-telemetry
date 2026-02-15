#!/usr/bin/env python3
"""
CAN Bus Message Injector
Simulates ECU messages for bench testing telemetry system
"""

import can
import time
import random
import argparse
import signal
import sys

class CANInjector:
    def __init__(self, interface='vcan0', bustype='socketcan'):
        """initialize can bus interface"""
        try:
            self.bus = can.interface.Bus(channel=interface, bustype=bustype)
            print(f"[CAN] connected to {interface}")
        except Exception as e:
            print(f"[CAN] ERROR: could not connect to {interface}: {e}")
            print("\ncreate virtual can interface:")
            print("  sudo modprobe vcan")
            print("  sudo ip link add dev vcan0 type vcan")
            print("  sudo ip link set up vcan0")
            sys.exit(1)
        
        self.running = True
        self.msg_count = 0
        
    def send_bms_voltage_current(self, voltage=None, current=None, soc=None):
        """
        BMS Pack Data (0x123)
        - pack_voltage: 16 bits, scale 0.1, range 0-600V
        - pack_current: 16 bits, scale 0.1, offset -1000, range -1000 to +1000A
        - soc: 8 bits, scale 0.5, range 0-100%
        """
        if voltage is None:
            voltage = random.uniform(350.0, 420.0)  # typical lv pack range
        if current is None:
            current = random.uniform(-50.0, 150.0)  # discharge/regen
        if soc is None:
            soc = random.uniform(20.0, 100.0)
        
        # encode
        voltage_raw = int(voltage * 10)
        current_raw = int((current + 1000) * 10)  # apply offset
        soc_raw = int(soc * 2)
        
        data = [
            voltage_raw & 0xFF,
            (voltage_raw >> 8) & 0xFF,
            current_raw & 0xFF,
            (current_raw >> 8) & 0xFF,
            soc_raw & 0xFF,
            0, 0, 0
        ]
        
        msg = can.Message(arbitration_id=0x123, data=data, is_extended_id=False)
        self.bus.send(msg)
        
        if self.msg_count % 100 == 0:
            print(f"[CAN] BMS: voltage={voltage:.1f}V, current={current:.1f}A, soc={soc:.1f}%")
    
    def send_motor_controller_temps(self, motor_temp=None, inv_temp=None):
        """
        Motor Controller Temperatures (0x0A0)
        - motor_temp: 16 bits, scale 0.1, offset -40, range -40 to 200°C
        - inverter_temp: 16 bits, scale 0.1, offset -40, range -40 to 200°C
        """
        if motor_temp is None:
            motor_temp = random.uniform(40.0, 80.0)
        if inv_temp is None:
            inv_temp = random.uniform(35.0, 75.0)
        
        motor_raw = int((motor_temp + 40) * 10)
        inv_raw = int((inv_temp + 40) * 10)
        
        data = [
            motor_raw & 0xFF,
            (motor_raw >> 8) & 0xFF,
            inv_raw & 0xFF,
            (inv_raw >> 8) & 0xFF,
            0, 0, 0, 0
        ]
        
        msg = can.Message(arbitration_id=0x0A0, data=data)
        self.bus.send(msg)
        
        if self.msg_count % 100 == 0:
            print(f"[CAN] MC Temps: motor={motor_temp:.1f}°C, inverter={inv_temp:.1f}°C")
    
    def send_motor_velocity_torque(self, rpm=None, torque=None):
        """
        Motor Velocity & Torque (0x0A1)
        - rpm: 16 bits signed, scale 1, range -10000 to +10000
        - torque: 16 bits signed, scale 0.1, range -300 to +300 Nm
        """
        if rpm is None:
            rpm = random.uniform(0, 6000)
        if torque is None:
            torque = random.uniform(0, 230)
        
        rpm_raw = int(rpm)
        torque_raw = int(torque * 10)
        
        # handle signed values (two's complement)
        if rpm_raw < 0:
            rpm_raw = (1 << 16) + rpm_raw
        if torque_raw < 0:
            torque_raw = (1 << 16) + torque_raw
        
        data = [
            rpm_raw & 0xFF,
            (rpm_raw >> 8) & 0xFF,
            torque_raw & 0xFF,
            (torque_raw >> 8) & 0xFF,
            0, 0, 0, 0
        ]
        
        msg = can.Message(arbitration_id=0x0A1, data=data)
        self.bus.send(msg)
        
        if self.msg_count % 100 == 0:
            print(f"[CAN] Motor: rpm={rpm:.0f}, torque={torque:.1f}Nm")
    
    def send_pedal_positions(self, apps1=None, apps2=None, brake_front=None):
        """
        Pedal Positions (0x200)
        - apps1: 10 bits, scale 0.1, range 0-100%
        - apps2: 10 bits, scale 0.1, range 0-100%
        - brake_pressure_front: 12 bits, scale 1, range 0-2000 psi
        """
        if apps1 is None:
            apps1 = random.uniform(0, 100)
        if apps2 is None:
            apps2 = apps1 + random.uniform(-2, 2)  # slightly different (dual sensor)
        if brake_front is None:
            brake_front = random.uniform(0, 500)
        
        apps1_raw = int(apps1 * 10)
        apps2_raw = int(apps2 * 10)
        brake_raw = int(brake_front)
        
        # pack into bytes (bitpacking)
        data = [0] * 8
        data[0] = apps1_raw & 0xFF
        data[1] = ((apps1_raw >> 8) & 0x03) | ((apps2_raw & 0x3F) << 2)
        data[2] = (apps2_raw >> 6) & 0x0F
        data[2] |= (brake_raw & 0x0F) << 4
        data[3] = (brake_raw >> 4) & 0xFF
        
        msg = can.Message(arbitration_id=0x200, data=data)
        self.bus.send(msg)
    
    def send_wheel_speeds(self, speed=None):
        """
        Wheel Speeds (0x201)
        All wheels: 16 bits, scale 0.01, range 0-655 km/h
        """
        if speed is None:
            speed = random.uniform(0, 100)
        
        # add slight variation per wheel (simulate slip)
        fl = speed + random.uniform(-1, 1)
        fr = speed + random.uniform(-1, 1)
        rl = speed + random.uniform(-1, 1)
        rr = speed + random.uniform(-1, 1)
        
        fl_raw = int(fl * 100)
        fr_raw = int(fr * 100)
        rl_raw = int(rl * 100)
        rr_raw = int(rr * 100)
        
        data = [
            fl_raw & 0xFF,
            (fl_raw >> 8) & 0xFF,
            fr_raw & 0xFF,
            (fr_raw >> 8) & 0xFF,
            rl_raw & 0xFF,
            (rl_raw >> 8) & 0xFF,
            rr_raw & 0xFF,
            (rr_raw >> 8) & 0xFF,
        ]
        
        msg = can.Message(arbitration_id=0x201, data=data)
        self.bus.send(msg)
        
        if self.msg_count % 100 == 0:
            print(f"[CAN] Wheels: avg_speed={speed:.1f}km/h")
    
    def send_state_flags(self, rtd=True, imd_fault=False, bms_fault=False, drive_mode=1):
        """
        VCU State Flags (0x300)
        - bit 0: ready_to_drive
        - bit 1: imd_fault
        - bit 2: bms_fault
        - bit 3: inverter_fault
        - bits 4-5: drive_mode (0=eco, 1=normal, 2=sport)
        """
        flags = 0
        if rtd:
            flags |= 0x01
        if imd_fault:
            flags |= 0x02
        if bms_fault:
            flags |= 0x04
        
        flags |= (drive_mode & 0x03) << 4
        
        data = [flags, 0, 0, 0, 0, 0, 0, 0]
        
        msg = can.Message(arbitration_id=0x300, data=data)
        self.bus.send(msg)
    
    def run_scenario_idle(self):
        """simulate car idling (rtd but not moving)"""
        print("\n=== SCENARIO: IDLE ===")
        self.send_bms_voltage_current(voltage=385.0, current=5.0, soc=85.0)
        self.send_motor_controller_temps(motor_temp=45.0, inv_temp=40.0)
        self.send_motor_velocity_torque(rpm=0, torque=0)
        self.send_pedal_positions(apps1=0, apps2=0, brake_front=0)
        self.send_wheel_speeds(speed=0)
        self.send_state_flags(rtd=True, drive_mode=1)
    
    def run_scenario_acceleration(self, t):
        """simulate 0-60 acceleration"""
        print("\n=== SCENARIO: ACCELERATION ===")
        
        # ramp up over 5 seconds
        progress = min(t / 5.0, 1.0)
        
        speed = progress * 60.0
        throttle = min(progress * 100, 100)
        rpm = progress * 5500
        torque = 200 * (1 - progress * 0.3)  # torque drops at high rpm
        current = 100 + progress * 50
        motor_temp = 45 + progress * 25
        
        self.send_bms_voltage_current(current=current)
        self.send_motor_controller_temps(motor_temp=motor_temp)
        self.send_motor_velocity_torque(rpm=rpm, torque=torque)
        self.send_pedal_positions(apps1=throttle, apps2=throttle)
        self.send_wheel_speeds(speed=speed)
        self.send_state_flags(rtd=True, drive_mode=2)  # sport mode
    
    def run_scenario_regen(self):
        """simulate regenerative braking"""
        print("\n=== SCENARIO: REGEN BRAKING ===")
        self.send_bms_voltage_current(current=-80.0)  # negative = charging
        self.send_motor_velocity_torque(rpm=3000, torque=-50)  # negative torque
        self.send_pedal_positions(apps1=0, brake_front=300)
        self.send_wheel_speeds(speed=30)
    
    def run_scenario_fault(self):
        """simulate fault condition"""
        print("\n=== SCENARIO: IMD FAULT ===")
        self.send_state_flags(rtd=False, imd_fault=True)
        self.send_bms_voltage_current(voltage=0, current=0)
        self.send_motor_velocity_torque(rpm=0, torque=0)
    
    def run_continuous(self, rate_hz=50, scenario='normal'):
        """
        continuously send messages
        
        args:
            rate_hz: message rate (default 50hz matches typical ecu)
            scenario: 'normal', 'idle', 'accel', 'regen', 'fault'
        """
        print(f"\n[CAN] injecting messages at {rate_hz}hz")
        print(f"[CAN] scenario: {scenario}")
        print("[CAN] press ctrl+c to stop\n")
        
        interval = 1.0 / rate_hz
        start_time = time.time()
        scenario_time = 0
        
        try:
            while self.running:
                loop_start = time.time()
                
                if scenario == 'idle':
                    self.run_scenario_idle()
                elif scenario == 'accel':
                    self.run_scenario_acceleration(scenario_time)
                    scenario_time += interval
                    if scenario_time > 5.0:
                        scenario_time = 0  # repeat
                elif scenario == 'regen':
                    self.run_scenario_regen()
                elif scenario == 'fault':
                    self.run_scenario_fault()
                else:  # normal (random values)
                    self.send_bms_voltage_current()
                    self.send_motor_controller_temps()
                    self.send_motor_velocity_torque()
                    self.send_pedal_positions()
                    self.send_wheel_speeds()
                    self.send_state_flags()
                
                self.msg_count += 6  # 6 messages per cycle
                
                # maintain precise timing
                elapsed = time.time() - loop_start
                sleep_time = max(0, interval - elapsed)
                time.sleep(sleep_time)
                
        except KeyboardInterrupt:
            print("\n\n[CAN] stopped by user")
        
        total_time = time.time() - start_time
        print(f"\n[CAN] statistics:")
        print(f"  messages sent: {self.msg_count}")
        print(f"  duration: {total_time:.1f}s")
        print(f"  avg rate: {self.msg_count / total_time:.1f} msgs/sec")

def signal_handler(sig, frame):
    """handle ctrl+c gracefully"""
    print("\n[CAN] shutting down...")
    sys.exit(0)

def main():
    parser = argparse.ArgumentParser(description='CAN Bus Message Injector')
    parser.add_argument('--interface', default='vcan0', 
                       help='CAN interface (default: vcan0)')
    parser.add_argument('--bustype', default='socketcan',
                       help='Bus type (default: socketcan)')
    parser.add_argument('--rate', type=int, default=50,
                       help='Message rate in Hz (default: 50)')
    parser.add_argument('--scenario', default='normal',
                       choices=['normal', 'idle', 'accel', 'regen', 'fault'],
                       help='Test scenario (default: normal)')
    
    args = parser.parse_args()
    
    # setup signal handler
    signal.signal(signal.SIGINT, signal_handler)
    
    # create injector
    injector = CANInjector(interface=args.interface, bustype=args.bustype)
    
    # run
    injector.run_continuous(rate_hz=args.rate, scenario=args.scenario)

if __name__ == "__main__":
    main()
