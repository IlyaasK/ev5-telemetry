# EV5 Telemetry Architecture

high-level system design document.

---

## 1. system overview

### what is telemetry?

telemetry = measuring thing far away

in our case:
- **thing:** car sensors (battery voltage, motor rpm, wheel speed, temps)
- **far away:** car on track, pit in paddock (up to 1km)
- **measuring:** reading can bus, transmitting wirelessly

### why do we need it?

**real-time:** engineers monitor car health during run
- battery depleting too fast? adjust strategy
- motor overheating? pit for cooldown
- driver pushing too hard? radio to back off

**post-race:** analyze performance
- where did we lose time?
- how efficient was energy usage?
- what broke and why?

### system requirements

| requirement | specification | why |
|-------------|--------------|-----|
| data rate | 50 packets/sec | smooth dashboard updates |
| latency | <100ms | react to faults quickly |
| range | 1km line-of-sight | cover typical track size |
| reliability | <1% packet loss | don't miss critical faults |
| boot time | <1 sec | fast power-on at tech inspection |
| power | <2w | limited lv battery capacity |
| operating temp | -20°C to 85°C | competitions in cold/heat |

---

## 2. architecture layers

### layer 1: sensors → ecu (physical layer)

```
brake pedal sensor ──┐
throttle pedals    ──┤
wheel speed sensors ─┤
battery cells      ──┼─→ ecu (electronic control unit)
motor controller   ──┤
inverter           ──┤
imd (safety)       ──┘
```

**ecu responsibility:**
- read all sensor inputs
- make control decisions (how much torque? regen braking?)
- broadcast state on can bus

**our responsibility:**
- none! ecu team handles this
- we just observe can messages

### layer 2: can bus (network layer)

```
ecu ←─────────────────→ teensy ←─────────────────→ dashboard
     120Ω terminator          can_h/can_l          120Ω terminator
```

**can bus = controller area network**

think of it like wifi for cars:
- twisted pair wires (can_h, can_l)
- multiple devices on same bus
- messages have IDs (0x123, 0x456, etc)
- faster messages have priority

**key parameters:**
- baud rate: 500kbps or 1mbps (500k = 500,000 bits/sec)
- termination: 120Ω resistors on both ends (prevents signal reflection)
- max devices: ~30 (we only have 3: ecu, teensy, dashboard)

**message format:**
```
┌──────────┬─────┬────────────┬─────┐
│ ID (11b) │ DLC │ DATA (0-8) │ CRC │
└──────────┴─────┴────────────┴─────┘

example:
ID=0x123 DLC=8 DATA=[01 90 00 64 00 00 00 00]
         ↑           ↑
         length      battery voltage (0x0190 = 400 * 0.1V)
```

### layer 3: teensy processing (application layer)

```
┌─────────────────────────────────────┐
│ TEENSY 4.1                          │
│                                     │
│  ┌──────────┐   ┌──────────────┐   │
│  │ CAN RX   │──→│   DECODER    │   │
│  │ (1khz)   │   │ (dbc lookup) │   │
│  └──────────┘   └──────────────┘   │
│                        ↓            │
│                 ┌──────────────┐   │
│                 │  TELEMETRY   │   │
│                 │   PACKET     │   │
│                 └──────────────┘   │
│                   ↙          ↘     │
│         ┌──────────┐   ┌─────────┐│
│         │ LORA TX  │   │ SD LOG  ││
│         │ (50hz)   │   │ (backup)││
│         └──────────┘   └─────────┘│
└─────────────────────────────────────┘
```

**freertos tasks:**

| task | priority | frequency | purpose |
|------|----------|-----------|---------|
| can_rx | 5 (highest) | 1khz | read can messages asap |
| decoder | 4 | 1khz | extract signals from raw data |
| radio_tx | 3 | 50hz | transmit via lora |
| sd_logger | 2 | async | backup to sd card |
| watchdog | 1 (lowest) | 10hz | monitor health |

**why freertos?**
- run tasks concurrently (all at same time)
- priority-based scheduling (important tasks go first)
- no os overhead (lightweight, <10KB ram)

### layer 4: wireless transmission (physical layer)

```
car antenna )))  ~915MHz rf  ((( pit antenna
   lora tx                       lora rx
```

**lora = long range**

physics:
- frequency: 915MHz (ISM band, unlicensed)
- modulation: chirp spread spectrum (resistant to interference)
- power: 100mw (legal limit, ~20dBm)
- range: 2-3km line-of-sight

**spreading factor tradeoff:**

| sf | bitrate | range | airtime (71 bytes) |
|----|---------|-------|--------------------|
| 7 | 5.5 kbps | 2km | 103ms |
| 12 | 293 bps | 6km | 2.3 sec |

we use sf7 bc we need low latency (50hz packet rate = 20ms/packet)

**xbee backup:**
- 900MHz frequency
- mesh network (packets hop through nodes)
- activates if lora fails
- slower but more reliable

### layer 5: data storage (persistence layer)

**local (car side):**
```
sd card: binary log file
├─ packet 1 (71 bytes)
├─ packet 2 (71 bytes)
├─ packet 3 (71 bytes)
└─ ... (20GB capacity = 80 hours @ 50hz)
```

**remote (pit side):**
```
influxdb (time-series database)
├─ measurement: "telemetry"
├─ tags: {source: "lora", car: "ev5"}
├─ fields: {battery_voltage: 385.2, motor_rpm: 3245, ...}
└─ timestamp: 1676389482123000000 (nanoseconds)
```

**why influxdb?**
- optimized for time-series (sensor data over time)
- fast queries ("battery voltage last 5 min")
- built-in downsampling (1sec avg, 1min avg, etc)
- integrates w/ marple for visualization

### layer 6: visualization (presentation layer)

**marple = motorsports data platform**

replaces grafana bc:
- purpose-built for racing (lap times, sector splits)
- better ui for non-technical users (drivers, sponsors)
- advanced features (track maps, video sync)

**marple connects to influxdb:**
```
influxdb ←── query ──→ marple
   ↑                     ↓
   data              dashboard
                     (plots, alerts)
```

**how it works:**
1. marple queries influxdb: "give me battery_voltage from last lap"
2. influxdb returns time-series data
3. marple plots it, overlays on track map
4. engineer sees voltage sag in turn 3 → diagnose issue

---

## 3. data flow walkthrough

### example: brake pedal press → dashboard

**t=0ms: driver presses brake**
```
brake pressure sensor → 1500 psi analog voltage → ecu adc
```

**t=1ms: ecu broadcasts can message**
```
ecu: "sending CAN ID=0x200, data=[... 05 DC ...]"
                                       ↑
                                    1500 psi encoded
can bus: all devices see message
```

**t=2ms: teensy receives**
```
flexcan peripheral → hardware fifo → interrupt fires
can_rx task: push message to ring buffer (lockfree queue)
```

**t=3ms: decoder extracts signal**
```
decoder task: pop message from queue
  extract bits 20-31 (12 bits for brake pressure)
  raw value = 0x05DC = 1500
  scale = 1.0 (no scaling)
  result: brake_pressure = 1500 psi
  
  store in decoder_state.brake_pressure_front
```

**t=20ms: telemetry packet created**
```
decoder task (every 20ms):
  pack_telemetry_packet():
    pkt.brake_pressure = 1500 * 10 (fixed-point)
    pkt.checksum = xor(all bytes)
    
  push packet to tx buffer
```

**t=21ms: lora transmits**
```
radio_tx task:
  pop packet from buffer
  lora.send(packet, 71 bytes)
  
  rf transmission:
    preamble → sync word → header → payload → crc
    total airtime: 103ms @ sf7
```

**t=124ms: pit receives**
```
lora rx: interrupt fires
telemetry_receiver.py: read 71 bytes from serial
  validate checksum
  deserialize packet
  write to influxdb
```

**t=125ms: marple updates**
```
marple polls influxdb every 100ms:
  query: SELECT brake_pressure WHERE time > now() - 1s
  
  influxdb returns: 1500 psi @ 1676389482123
  
  marple updates plot in real-time
```

**total latency: 125ms** (well under 200ms requirement)

---

## 4. deep dive: can bus decoding

### why is decoding needed?

can messages are binary blobs. example:

```
raw bytes: [01 90 00 64 50 00 00 00]
           ↑
           what does this mean?
```

humans don't speak binary. we need **dbc file** (database can).

### dbc file explained

dbc = text file defining message structure

```dbc
BO_ 291 BMS_PackData: 8 Vector__XXX
 SG_ pack_voltage : 0|16@1+ (0.1,0) [0|600] "V" Vector__XXX
 SG_ pack_current : 16|16@1- (0.1,-1000) [-1000|1000] "A" Vector__XXX
 SG_ pack_soc : 32|8@1+ (0.5,0) [0|100] "%" Vector__XXX

breakdown:
BO_ 291              → message ID (0x123 in hex)
BMS_PackData: 8      → name, 8 bytes long
SG_ pack_voltage     → signal name
    : 0|16           → starts at bit 0, length 16 bits
    @1+              → byte order (1=intel/little-endian), unsigned
    (0.1,0)          → scale=0.1, offset=0
    [0|600]          → min/max range
    "V"              → unit
```

### decoding process

**step 1: extract bits**
```cpp
// message: [01 90 00 64 50 00 00 00]
//           ---- 
//           pack_voltage (bits 0-15)

uint16_t raw = (data[1] << 8) | data[0];  // little-endian
// raw = 0x9001 = 36865 (decimal)
```

**step 2: apply scale/offset**
```cpp
float voltage = raw * 0.1 + 0;
// voltage = 36865 * 0.1 = 3686.5V
```

wait, that's wrong! should be ~400V.

**correction: byte order was backwards**
```cpp
uint16_t raw = (data[0] << 8) | data[1];  // big-endian (motorola)
// raw = 0x0190 = 400
float voltage = 400 * 0.1 = 40.0V
```

still wrong! check dbc again... oh, signal is at byte 0-1, not bits 0-15.

**this is why dbc parser exists:**
- handles byte order (intel vs motorola)
- handles bit alignment (signals can start mid-byte)
- handles signed vs unsigned
- generates correct extraction code

### dbc parser tool

```bash
python tools/dbc_parser.py DBC/ev4.dbc lib/CANDecoder/
```

**input:** dbc file (text)

**output:** can_decoder.h (c++ code)

```cpp
// auto-generated code
bool decode_BMS_PackData(const uint8_t* data, DecodedMessage* out) {
    uint16_t raw_voltage = extract_bits(data, 0, 16, INTEL);
    out->signals[0].value = raw_voltage * 0.1f + 0.0f;
    out->signals[0].name = "pack_voltage";
    out->signals[0].unit = "V";
    
    uint16_t raw_current = extract_bits(data, 16, 16, INTEL);
    int16_t signed_current = to_signed(raw_current, 16);
    out->signals[1].value = signed_current * 0.1f - 1000.0f;
    // ... etc
    
    return true;
}
```

now decoder task just calls:
```cpp
decode_BMS_PackData(msg.buf, &decoded);
```

and gets clean signals:
```
decoded.signals[0] = {name: "pack_voltage", value: 385.2, unit: "V"}
decoded.signals[1] = {name: "pack_current", value: 45.3, unit: "A"}
```

---

## 5. freertos task coordination

### lockfree ring buffers

**problem:** tasks run concurrently, need to share data

**bad solution:** mutex locks
```cpp
mutex.lock();
buffer.push(data);
mutex.unlock();
// what if higher priority task preempted? lock held, everyone waits
```

**good solution:** lockfree queue
```cpp
// producer (can_rx task)
can_rx_buffer.push(msg);  // atomic operation, never blocks

// consumer (decoder task)
can_rx_buffer.pop(msg);   // atomic operation, never blocks
```

**how it works:**
```cpp
template<typename T, size_t SIZE>
class RingBuffer {
    T buffer[SIZE];
    atomic<size_t> head{0};  // write position
    atomic<size_t> tail{0};  // read position
    
    bool push(T item) {
        size_t current_head = head.load();
        size_t next_head = (current_head + 1) % SIZE;
        
        if (next_head == tail.load()) return false;  // full
        
        buffer[current_head] = item;
        head.store(next_head);  // atomic update
        return true;
    }
};
```

key: only one producer, one consumer per buffer (single-producer-single-consumer queue)

### task priorities in action

**scenario:** all tasks want cpu at same time

```
t=0: can interrupt fires
  → scheduler preempts current task
  → can_rx task runs (priority 5)
  → push msg to buffer
  → return from interrupt

t=1: scheduler resumes next highest priority
  → decoder task runs (priority 4)
  → pop msg, decode
  → push telemetry packet
  → yield

t=2: radio_tx task runs (priority 3)
  → pop packet
  → lora.send()
  → blocks waiting for tx complete
  
t=3: scheduler switches to sd_logger (priority 2)
  → write buffered data
  → yield

t=4: watchdog runs (priority 1)
  → check health
  → yield

cycle repeats
```

**what if can msgs arrive faster than we can process?**
- ring buffer fills up
- oldest messages dropped (or newest, depends on strategy)
- watchdog detects buffer overflow
- log warning, but system keeps running (graceful degradation)

---

## 6. fault tolerance design

### redundant radios

**why two radios?**

lora can fail:
- antenna damaged
- interference (wifi hotspots at competition)
- obstruction (car behind building)

**failover logic:**
```cpp
if (lora_send(packet)) {
    // success
} else {
    failure_count++;
    if (failure_count > 5) {
        mode = XBEE_FAILOVER;
    }
}

if (mode == XBEE_FAILOVER) {
    xbee_send(packet);
    
    // try lora recovery every 10sec
    if (time_since_last_success > 10000) {
        if (lora_test()) {
            mode = LORA_PRIMARY;
        }
    }
}
```

### graceful degradation

**if sd card fails:**
- log error
- disable sd_logger task
- keep transmitting via radio (system continues)

**if lora and xbee both fail:**
- data buffered in ram (30sec capacity)
- when link restores, burst send backlog
- if ram full, keep only latest data

**if decoder can't decode message:**
- log unknown message id
- continue processing other messages
- system doesn't crash

**if watchdog detects overheat:**
- reduce telemetry rate (50hz → 10hz)
- disable non-critical tasks
- log thermal event
- auto-resume when temp drops

### power loss protection

**supercapacitor:**
```
12v lv battery → dc-dc → 5v → teensy + supercap

if lv disconnected:
  supercap provides 10sec runtime
  └─ flush sd buffer
  └─ close log file
  └─ safe shutdown
```

prevents sd card corruption from sudden power loss.

---

## 7. performance optimization

### fixed-point math

**problem:** floating point slow on embedded

```cpp
// slow (floating point)
float voltage = raw * 0.1f;  // ~10 cpu cycles

// fast (integer math)
uint16_t voltage_scaled = raw;  // stored as volts * 10
// when needed: display_voltage = voltage_scaled / 10.0f
```

**telemetry packet uses fixed-point:**
```cpp
struct TelemetryPacket {
    uint16_t battery_voltage;  // actually volts * 10
    // 385.2V stored as 3852
};
```

**why:**
- smaller packet (uint16 vs float = 2 bytes vs 4 bytes)
- faster cpu (integer ops vs float ops)
- sufficient precision (0.1V resolution ok for our needs)

### dma for can reception

**problem:** cpu interrupt for every can message = overhead

**solution:** dma (direct memory access)
```
can peripheral → dma controller → fifo buffer → teensy ram
                 (no cpu involved)
```

cpu only interrupted when fifo half-full, processes batch.

### zero-copy architecture

**bad:**
```cpp
// copy 1: can → temp buffer
CAN_message_t temp;
can.read(&temp);

// copy 2: temp → decode buffer
memcpy(decode_buf, &temp, sizeof(temp));

// copy 3: decoded → telemetry
memcpy(telemetry, decoded, sizeof(decoded));
```

**good:**
```cpp
// single allocation in ring buffer
can_rx_buffer.push(msg);  // stored once

// consumers read by reference
decoder: pop(&msg);  // pointer to same memory
```

---

## 8. marple integration

### influxdb as middleware

```
teensy → lora → pit receiver → influxdb ← marple
                                  ↓
                              persistent storage
```

**why not skip influxdb?**

marple needs historical data:
- "show me battery voltage for entire race"
- "compare lap 3 vs lap 10"
- "export data to csv for matlab analysis"

influxdb provides:
- time-series storage (optimized for sensor data)
- sql-like query language (flux)
- retention policies (auto-delete old data)
- downsampling (1sec avg, 1min avg)

### marple configuration

**connection:**
```
marple → influxdb api
  url: http://pit-laptop:8086
  token: <generated from influxdb ui>
  bucket: "telemetry"
```

**query example:**
```flux
from(bucket: "telemetry")
  |> range(start: -5m)
  |> filter(fn: (r) => r._measurement == "telemetry")
  |> filter(fn: (r) => r._field == "battery_voltage")
  |> aggregateWindow(every: 1s, fn: mean)
```

**marple displays:**
- real-time plots (battery voltage, motor rpm)
- lap time widget (auto-detect lap completion)
- track map (overlay speed/throttle on turns)
- alerts (voltage <350V, temp >80°C)

**vs grafana:**

| | grafana | marple |
|---|---------|--------|
| general purpose | ✓ | motorsports only |
| free | ✓ | paid ($) |
| track maps | plugin | native |
| video sync | no | yes |
| lap analysis | manual | automatic |
| learning curve | steep | moderate |

marple worth the cost for motorsports-specific features.

---

## 9. design decisions explained

### why teensy over raspberry pi?

| aspect | raspberry pi 4 | teensy 4.1 |
|--------|----------------|------------|
| boot time | 30 sec | 450 ms |
| os | linux (complex) | bare metal (simple) |
| power | 6w | 1w |
| determinism | no (scheduler jitter) | yes (freertos) |
| failure modes | many (sd corruption, os crash) | few (hardware only) |
| cost | $55 | $30 |

raspberry pi = general-purpose computer
teensy = purpose-built embedded controller

### why lora over wifi?

| | wifi | lora |
|---|------|------|
| range | 100m | 2km |
| power | high | low |
| latency | 10ms | 50ms |
| infrastructure | access point needed | point-to-point |
| interference | high (2.4ghz crowded) | low (915mhz less used) |

wifi works in pit area, fails on track. lora covers whole track.

### why freertos over bare metal?

bare metal = single while(1) loop
```cpp
void loop() {
    read_can();
    decode();
    transmit();
    log();
    // if any step blocks, everything waits
}
```

freertos = concurrent tasks
```cpp
// all run "simultaneously"
task_can_rx: while(1) read_can();
task_decoder: while(1) decode();
task_radio: while(1) transmit();
task_sd: while(1) log();
```

better cpu utilization, more responsive.

### why binary log over csv?

csv:
```
timestamp,battery_voltage,battery_current,...
1676389482123,385.2,45.3,...
```
- human-readable
- 150 bytes/row
- slow to write (string formatting)

binary:
```
[timestamp][voltage][current]...
[4 bytes  ][2 bytes][2 bytes]...
```
- machine-only
- 71 bytes/row
- fast to write (memcpy)

2x smaller, 10x faster writes. convert to csv post-race if needed.

---

## 10. future evolution

### ev6 wishlist

**hardware:**
- can-fd (8mbps vs 1mbps)
- dual teensy (redundancy)
- halow wifi (1km range)
- onboard gps (track position)
- imu (g-forces, orientation)

**software:**
- predictive fault detection (ml model)
- auto lap timing (gps-based)
- driver coaching (optimal racing line)
- multi-car telemetry (compare w/ competitors)

**infrastructure:**
- cloud upload (access data from anywhere)
- mobile app (view telemetry on phone)
- historical database (years of race data)

---

## summary

```
sensors → can bus → teensy → lora → pit laptop → marple
          (wire)   (decode)  (rf)   (influxdb)  (viz)

key concepts:
- can bus: car's nervous system
- dbc: dictionary translating binary to human
- freertos: juggling multiple tasks concurrently
- lora: long-range radio for track coverage
- influxdb: time-series storage
- marple: motorsports visualization

design principles:
- determinism > flexibility
- real-time > batch processing
- fail-operational > fail-safe
- simple > complex
```

you now understand the full stack. time to build.
