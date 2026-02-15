# EV5 Telemetry Testing Guide

## Overview

three-tier testing approach:
1. bench test (no car, simulated data)
2. range test (rf validation)
3. integration test (on-car validation)

---

## Bench Testing (No Car Required)

### setup virtual can interface (linux)

```bash
# load vcan kernel module
sudo modprobe vcan

# create virtual can interface
sudo ip link add dev vcan0 type vcan
sudo ip link set up vcan0

# verify
ip link show vcan0
```

### can injector script

use `test/can_injector.py` to simulate ecu messages:

```bash
# run injector
python test/can_injector.py

# should see output:
# [CAN] sending BMS data: voltage=400.0V, current=50.0A
# [CAN] sending motor data: rpm=3245, torque=145.2Nm
# ...
```

### loopback test

tests can hardware without external devices:

```cpp
// add to main.cpp setup() for testing
#ifdef TEST_MODE
    test_mode_loopback();
#endif
```

run loopback:
```bash
# compile with test flag
pio run -e teensy41 -D TEST_MODE

# upload and monitor
pio run --target upload
pio device monitor

# expected output:
# [TEST] loopback test starting...
# [TEST] sent message id=0x123
# [TEST] received message id=0x123
# [TEST] data match: OK
# [TEST] loopback PASSED
```

### decoder validation

verify signal extraction:

```bash
# send known can message
cansend vcan0 123#0190006400000000

# expected teensy output:
# [DECODE] BMS_PackData: voltage=400.0V, current=100.0A, soc=50%
```

test edge cases:
```bash
# max values
cansend vcan0 123#FFFF7FFF6400

# min values  
cansend vcan0 123#00008000640000

# verify no overflow/underflow in serial output
```

---

## Range Testing (RF Validation)

### equipment needed

- car side: teensy + lora + 12v battery
- pit side: laptop + lora usb dongle
- distance markers: cones at 10m, 50m, 100m, 500m, 1km
- walkie-talkies (coordinate testing)

### test procedure

**step 1: close range (10m)**
```bash
# pit laptop
cd pit
python range_test.py --port /dev/ttyUSB0

# expected output:
# [RANGE] distance: 10m
# [RANGE] packets: 1000, loss: 0 (0.00%)
# [RANGE] rssi: -45 dBm (excellent)
```

**step 2: medium range (100m)**
```bash
# move car to 100m marker
# continue monitoring

# expected:
# [RANGE] packets: 5000, loss: 2 (0.04%)
# [RANGE] rssi: -75 dBm (good)
```

**step 3: long range (500m)**
```bash
# expected:
# [RANGE] packets: 10000, loss: 15 (0.15%)
# [RANGE] rssi: -95 dBm (marginal)
```

**step 4: max range (1km)**
```bash
# line-of-sight required

# acceptable:
# [RANGE] packets: 20000, loss: 200 (1.0%)
# [RANGE] rssi: -110 dBm (weak but usable)

# if loss >5%, check:
# - antenna orientation
# - obstructions
# - interference sources
```

### rssi benchmarks

| rssi (dbm) | signal quality | expected range |
|------------|----------------|----------------|
| -30 to -60 | excellent | 0-50m |
| -60 to -80 | good | 50-200m |
| -80 to -100 | fair | 200-800m |
| -100 to -115 | marginal | 800m-1.5km |
| < -115 | unusable | >1.5km |

### xbee failover test

```bash
# at 500m, disable lora on car side
# (comment out lora.init() and reflash)

# verify xbee takes over:
# [RADIO] LORA FAILED -> XBEE FAILOVER
# [RANGE] source: xbee
# [RANGE] packets arriving (higher latency expected)
```

---

## Integration Testing (On Car)

### pre-flight checklist

**hardware:**
```
□ can termination resistors installed
  - location 1: ecu end (120Ω)
  - location 2: dashboard end (120Ω)
  - verify w/ multimeter: 60Ω across can_h/can_l when powered off

□ power supply validated
  - measure 5v rail: 4.95-5.05v under load
  - ripple <50mV pk-pk (use scope)
  - current capacity: >2a available

□ grounds verified
  - teensy gnd → chassis gnd
  - dc-dc gnd → lv battery gnd
  - can gnd → ecu gnd
  - single-point ground (star topology)

□ antennas mounted
  - lora: vertically polarized, clear line-of-sight
  - xbee: omnidirectional, roof-mounted
  - sma connectors hand-tight (no wrench)

□ sd card prepared
  - formatted fat32
  - <32gb (compatibility)
  - industrial/automotive grade preferred

□ mechanical
  - teensy secured (no vibration)
  - connectors strain-relieved
  - wires zip-tied every 15cm
```

**software:**
```
□ dbc file up-to-date
  - matches ecu firmware version
  - all critical signals present
  
□ firmware compiled
  - optimization: -O3
  - warnings: none
  - size: <200kb flash

□ config validated
  - can baud rates match ecu
  - lora frequency: 915mhz (us) or 868mhz (eu)
  - packet rate: 50hz
```

### first power-on sequence

**1. connect serial monitor**
```bash
pio device monitor --baud 115200
```

**2. power on lv (12v battery)**

watch boot sequence:
```
=== EV5 TELEMETRY SYSTEM ===
build: Feb 14 2026 14:32:10

init can...ok
init lora...ok
init sd...ok (log_12345.bin)
init xbee...ok

creating tasks...
[CAN_RX] task started
[DECODE] task started
[RADIO] task started
[SD_LOG] task started
[WATCHDOG] task started

starting scheduler...
```

if any init fails:
- `can...FAILED`: check wiring, termination
- `lora...FAILED`: check spi connections, antenna
- `sd...FAILED (continuing)`: acceptable, will log to ram only
- system hangs: power cycle, check for shorts

**3. verify can reception**

turn on ecu, observe:
```
[CAN_RX] buffer: 45 msgs, rate: 120 msgs/sec
[DECODE] BMS_PackData: voltage=385.2V, current=0.0A
[DECODE] MC_Velocity: rpm=0, torque=0.0Nm
```

if no messages:
```
- scope can bus (should see traffic)
- check can_h/can_l not swapped
- verify ecu is transmitting (separate can sniffer)
- confirm baud rate matches (500k vs 1M)
```

**4. verify telemetry transmission**

pit laptop should receive:
```
[lora] seq=001 batt=385.2V current=0.0A speed=0.0km/h rssi=-42dBm
[lora] seq=002 batt=385.3V current=0.0A speed=0.0km/h rssi=-42dBm
```

if no reception:
- check pit lora dongle connected
- verify frequency match (car=pit=915mhz)
- test with radios 1m apart first

**5. check thermals**

after 5min runtime:
```
[WATCHDOG] health: temp=48.2°C, heap=245632, stack=892

# acceptable: <60°C
# warning: 60-75°C (add heatsink)
# critical: >75°C (add fan immediately)
```

**6. sd card verification**

power off, remove sd, insert in laptop:
```bash
# list log files
ls -lh /media/sd/

# expected:
# log_12345.bin  (12 MB)  - 5min @ 50hz = ~21KB

# verify contents
hexdump -C log_12345.bin | head -20

# should see telemetry packet structure
```

### static tests (car stationary)

**test 1: sensor sweep**

actuate each input, verify telemetry updates:

```
action: press brake pedal
expect: brake_pressure increases

action: press throttle pedal  
expect: throttle_position increases

action: toggle drive mode switch
expect: drive_mode changes (eco/normal/sport)

action: simulate imd fault (test button)
expect: state_flags shows imd_fault=true
```

**test 2: load test**

run all systems (motor spinning, lights on, fans on):
```
[WATCHDOG] health: temp=52.1°C, heap=245120, stack=856
[CAN_RX] rate: 340 msgs/sec
[RADIO] sent=17000, failed=0

# verify:
# - no buffer overflows
# - packet loss <0.1%
# - temp <65°C under sustained load
```

**test 3: failover simulation**

disconnect lora antenna while running:
```
[RADIO] lora tx timeout
[RADIO] lora tx timeout  
[RADIO] lora tx timeout
[RADIO] LORA FAILED -> XBEE FAILOVER
[RADIO] state=XBEE

# reconnect antenna after 30sec
[RADIO] attempting lora recovery...
[RADIO] LORA RECOVERED -> PRIMARY
```

### dynamic tests (car moving)

**test 1: slow roll (5 km/h)**

driver walks car forward:
```
[DECODE] wheel_speed_avg: 5.2 km/h
[DECODE] motor_rpm: 285

# verify:
# - speed calculation accurate (compare gps if available)
# - no can errors during motion
# - radio link stable
```

**test 2: acceleration run**

0-60 km/h sprint:
```
# monitor for:
# - packet loss during acceleration
# - buffer overflows at high rpm (5000+)
# - thermal rise (motors generate emi)
```

**test 3: endurance simulation**

20min continuous operation:
```
# check every 5min:
t=5min:  temp=55°C, packets=15000, sd=10MB
t=10min: temp=58°C, packets=30000, sd=20MB  
t=15min: temp=59°C, packets=45000, sd=30MB
t=20min: temp=60°C, packets=60000, sd=40MB

# verify:
# - thermal stability (not rising >1°C/min)
# - no sd write errors
# - consistent packet rate
```

---

## Regression Testing

run before each competition:

### quick validation (15min)

```bash
# 1. flash latest firmware
pio run --target upload

# 2. bench test
python test/can_injector.py &
pio device monitor

# verify boot + can rx for 60sec
# kill injector

# 3. range test (100m)
python pit/range_test.py --duration 300

# accept if loss <0.5%

# 4. on-car power cycle test
# power on/off 10 times, verify consistent boot
```

### full validation (2hr)

```bash
# run all tests in this document
# generate test report:
python test/generate_report.py > test_report_$(date +%F).txt
```

---

## Troubleshooting

### symptom: no can messages received

**check list:**
1. termination resistors present? (measure 60Ω)
2. can_h/can_l correct polarity?
3. baud rate matches ecu? (try 250k, 500k, 1M)
4. ecu powered and transmitting? (separate sniffer)
5. flexcan init successful? (check serial log)

**debug:**
```cpp
// add to can_rx task
void debug_can_status() {
    FLEXCAN_MAILBOX mb_status = can_ecu.mailboxStatus();
    Serial.printf("MB status: 0x%08X\n", mb_status);
    
    uint32_t error_count = can_ecu.getErrorCount();
    Serial.printf("errors: %u\n", error_count);
}
```

### symptom: lora not transmitting

**check:**
1. spi wiring correct? (mosi/miso/sck/cs/rst)
2. antenna connected? (tx without antenna damages module)
3. 3.3v present? (lora requires 3.3v, not 5v)
4. init successful? (check serial log)

**debug:**
```cpp
// add verbose lora logging
lora.setModeRx();
Serial.printf("lora mode: %d\n", lora.mode());
Serial.printf("lora freq: %.1f MHz\n", lora.frequency());
Serial.printf("lora power: %d dBm\n", lora.txPower());
```

### symptom: sd writes failing

**check:**
1. card formatted fat32?
2. card <32gb?
3. write-protect switch off?
4. spi pins correct?

**debug:**
```cpp
// test sd independently
void test_sd() {
    File test = sd.open("test.txt", FILE_WRITE);
    if (!test) {
        Serial.println("sd open FAIL");
        return;
    }
    test.println("test");
    test.close();
    Serial.println("sd write OK");
}
```

### symptom: system crashes randomly

**likely causes:**
- stack overflow
- buffer overflow
- watchdog timeout

**debug:**
```cpp
// increase stack sizes
xTaskCreate(task_can_rx, "CAN_RX", 4096, ...);  // was 2048

// enable stack overflow detection
#define configCHECK_FOR_STACK_OVERFLOW 2

// add assertions
configASSERT(can_rx_buffer.push(msg));
```

### symptom: high packet loss

**causes:**
1. interference (wifi, bluetooth nearby)
2. antenna orientation (nulls in radiation pattern)
3. obstruction (metal, concrete)
4. excessive range

**mitigation:**
```cpp
// reduce data rate (more robust)
lora.setSpreadingFactor(10);  // was 7, slower but longer range

// increase tx power
lora.setTxPower(23, true);  // max power w/ pa_boost

// add forward error correction
lora.setCodingRate4(8);  // was 5, more redundancy
```

---

## Performance Benchmarks

target metrics for pass/fail:

| metric | target | acceptable | fail |
|--------|--------|------------|------|
| boot time | <1 sec | <2 sec | >2 sec |
| can msg rate | 500/sec | 300/sec | <100/sec |
| packet loss (100m) | <0.1% | <1% | >5% |
| packet loss (1km) | <1% | <5% | >10% |
| latency (can→pit) | <50ms | <100ms | >200ms |
| cpu temp (ambient+20°C) | <60°C | <70°C | >75°C |
| sd write speed | >1 MB/s | >500 KB/s | <100 KB/s |
| continuous runtime | >4hr | >2hr | <1hr |

---

## Test Log Template

```
=== EV5 TELEMETRY TEST LOG ===

date: ____________
tester: ____________
firmware version: ____________
hardware revision: ____________

BENCH TEST:
□ virtual can: pass / fail
□ loopback: pass / fail  
□ decoder validation: pass / fail
notes: ________________________________

RANGE TEST:
□ 10m: ____ packets, ____ loss, ____ rssi
□ 100m: ____ packets, ____ loss, ____ rssi
□ 500m: ____ packets, ____ loss, ____ rssi
□ 1km: ____ packets, ____ loss, ____ rssi
□ xbee failover: pass / fail
notes: ________________________________

INTEGRATION TEST:
□ pre-flight checklist: complete
□ first power-on: pass / fail
□ can reception: ____ msgs/sec
□ telemetry tx: pass / fail
□ thermals: ____ °C
□ sd logging: pass / fail
□ static tests: pass / fail
□ dynamic tests: pass / fail
notes: ________________________________

OVERALL: PASS / FAIL

issues found: ________________________________

next steps: ________________________________

signature: ____________
```

copy this template to `test/test_log_template.txt` for each test session.
