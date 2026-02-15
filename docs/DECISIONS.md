# Design Decisions

why we made each choice in the ev5 telemetry system.

---

## hardware architecture

### decision 1: teensy 4.1 over raspberry pi

**choice:** arm cortex-m7 microcontroller

**alternatives considered:**
- raspberry pi 4 (arm cortex-a72)
- arduino mega (atmega2560)
- stm32f4 discovery board
- esp32

**rationale:**

**why not raspberry pi:**
```
issue: boot time
- raspi: 30 seconds (linux boot)
- teensy: <1 second (bare metal)
- impact: tech inspection delays, power cycle recovery

issue: determinism
- raspi: linux scheduler jitter (1-10ms variance)
- teensy: freertos priority scheduling (<1μs jitter)
- impact: missed can messages, unpredictable latency

issue: power consumption
- raspi: 6w peak (w/ wifi, hdmi, peripherals)
- teensy: 1w peak
- impact: limited lv battery capacity, thermal management

issue: failure modes
- raspi: sd card corruption, os crashes, driver issues
- teensy: hardware-only failures (much simpler)
- impact: reliability at competition

issue: complexity
- raspi: maintain linux os, drivers, security updates
- teensy: just firmware, no os overhead
- impact: less that can go wrong
```

**why not arduino mega:**
```
too slow:
- 16mhz vs 600mhz (teensy)
- can't keep up w/ 500kbps can + 50hz telemetry
- 8kb ram vs 1mb (teensy)
```

**why not stm32:**
```
considered: same capability as teensy
rejected: toolchain complexity
- teensy: arduino ide (familiar)
- stm32: stm32cube, keil, bare-metal startup
- impact: steeper learning curve for team
```

**why not esp32:**
```
pros: built-in wifi/bluetooth, cheap ($10)
cons: single core occupied by wifi stack
      less deterministic than teensy
      lower clock speed (240mhz vs 600mhz)
decided: wifi not useful (car moving, no ap in range)
         need determinism more than wireless
```

**final choice: teensy 4.1**
- fastest arm cortex-m7 (600mhz)
- arduino-compatible (easy onboarding)
- native usb (serial debug)
- 3x can controllers (future expansion)
- proven in aerospace/robotics

**tradeoff accepted:** less compute than raspi, but don't need it

---

### decision 2: dual radios (lora + xbee)

**choice:** primary lora, backup xbee mesh

**alternatives:**
- lora only
- wifi only
- cellular modem
- halow (802.11ah)

**rationale:**

**why lora primary:**
```
range: 2-3km vs 100m (wifi)
power: 100mw vs 1w (wifi)
interference: 915mhz less crowded than 2.4ghz
cost: $20 vs $50+ (cellular modem)
latency: 50ms vs 200ms (cellular)
```

**why not lora-only:**
```
single point of failure
if antenna damaged → blind for entire run
can't justify risk at competition
```

**why xbee backup:**
```
mesh network: packets route through intermediate nodes
example: car behind building → packet hops via timing tower → pit
reliability: digimesh auto-healing (finds alternate paths)
proven: used in industrial telemetry for decades
```

**why not cellular:**
```
cost: $20/month data plan
latency: 200-500ms (tower round-trip)
coverage: rural tracks may lack signal
dependency: relies on carrier infrastructure
complexity: sim card management, data plans
```

**why not halow initially:**
```
halow = 802.11ah (long-range wifi, 1km)

pros: 
- ip-based (familiar networking)
- higher bandwidth than lora
- emerging standard

cons:
- new technology (less proven)
- expensive ($100+ modules)
- complex setup (wifi configuration)
- power hungry (1-2w vs 0.1w lora)

decision: wait for ev6, let halow mature
         lora + xbee proven, cheaper, simpler
```

**final choice:** lora primary (fast, long-range) + xbee backup (mesh reliability)

**tradeoff:** cost ($85 for both) vs reliability (worth it)

---

### decision 3: 50hz telemetry rate

**choice:** emit packets at 50hz (every 20ms)

**alternatives:**
- 10hz (slower)
- 100hz (faster)
- adaptive (variable)

**rationale:**

**why not 10hz:**
```
too slow for driver coaching
- turn events happen in <1 sec
- need granular data to see what happened
- 10hz = one sample every 100ms = miss details
```

**why not 100hz:**
```
unnecessary bandwidth usage
- lora limited to ~5.5kbps @ sf7
- 100hz * 71 bytes = 56.8kbps (exceeds capacity)
- would need sf12 → range drops to 500m
- dashboard updates at 60hz anyway (no benefit)
```

**why 50hz:**
```
human perception: 20ms is smooth (like 50fps video)
can bus typical: ecu transmits at 10-100hz
nyquist theorem: need 2x sampling of fastest signal
              fastest signal ~20hz → need 40hz minimum
              50hz gives margin
lora airtime: 71 bytes @ sf7 = 103ms
            50hz = one packet/20ms (5 packets in-flight ok)
```

**adaptive considered:**
```
idea: 50hz during critical moments, 10hz otherwise
rejected: complexity not worth it
         always run 50hz, simpler code
         battery life not limited by telemetry power
```

**final choice: 50hz fixed rate**

**tradeoff:** bandwidth vs data quality (chosen quality)

---

### decision 4: freertos over bare metal

**choice:** real-time operating system w/ multiple tasks

**alternatives:**
- bare metal (single loop)
- cooperative scheduler (no os)

**rationale:**

**bare metal approach:**
```cpp
void loop() {
    read_can();      // blocks 1ms
    decode();        // blocks 5ms
    transmit_lora(); // blocks 100ms (airtime)
    log_to_sd();     // blocks 10ms
}
// total: 116ms/loop = 8.6hz effective rate
// can messages arrive every 1ms → 115 messages dropped!
```

**problem:** sequential execution, everything waits

**cooperative scheduler:**
```cpp
void loop() {
    if (can_available()) read_can();
    if (decode_ready()) decode();
    if (tx_ready()) transmit();
    if (log_ready()) log_to_sd();
}
// better, but still no priorities
// lora tx (low priority) can starve can rx (high priority)
```

**freertos approach:**
```cpp
task_can_rx (priority 5):    while(1) read_can();
task_decoder (priority 4):   while(1) decode();
task_radio (priority 3):     while(1) transmit();
task_sd_log (priority 2):    while(1) log();

// scheduler runs highest-priority ready task
// can rx never waits on lora tx
```

**benefits:**
- priority-based preemption (important tasks go first)
- concurrent execution (all tasks progress)
- blocking operations don't stall system
- easier to reason about (each task simple)

**costs:**
- 10kb ram overhead
- context switch time (~10μs)
- learning curve (task synchronization)

**why acceptable:**
```
teensy has 1mb ram → 10kb is 1%
context switch 10μs << 1ms can period
team learns valuable skill (rtos used in industry)
```

**final choice: freertos**

**tradeoff:** complexity vs responsiveness (need responsiveness)

---

## software architecture

### decision 5: lockfree ring buffers

**choice:** single-producer-single-consumer queues

**alternatives:**
- mutex-protected queue
- message passing (copy)
- shared global variables

**rationale:**

**mutex approach:**
```cpp
pthread_mutex_lock(&lock);
queue.push(data);
pthread_mutex_unlock(&lock);

// problem: what if high-priority task preempted while holding lock?
// lower priority task waits → priority inversion
// can lose messages during critical moments
```

**lockfree approach:**
```cpp
// atomic operations, never blocks
can_buffer.push(msg);  // always succeeds or fails immediately
```

**how it works:**
```cpp
template<typename T, size_t SIZE>
class RingBuffer {
    atomic<size_t> head;  // write position
    atomic<size_t> tail;  // read position
    
    bool push(T item) {
        size_t h = head.load();
        size_t next = (h + 1) % SIZE;
        if (next == tail.load()) return false;  // full
        
        buffer[h] = item;
        head.store(next);  // atomic update
        return true;
    }
};
```

**key constraint:** single producer, single consumer
- can_rx task only pushes (producer)
- decoder task only pops (consumer)
- no contention, no locks needed

**if buffer full:**
```
option a: drop oldest (fifo)
option b: drop newest (keep historical)
chosen: drop newest (buffer full = system overloaded, recent data less valuable)
```

**final choice: lockfree ring buffers**

**tradeoff:** constrained topology (spsc) vs performance (10x faster than mutex)

---

### decision 6: binary log format

**choice:** raw telemetry packets (71 bytes each)

**alternatives:**
- csv text
- json
- msgpack
- protocol buffers

**rationale:**

**csv comparison:**
```
csv row: "1676389482123,385.2,45.3,3245,..."
binary:  [4 bytes][2 bytes][2 bytes][2 bytes]...

csv: 150 bytes/row, slow string parsing
binary: 71 bytes/row, direct memcpy

at 50hz for 1 hour:
csv: 27 MB
binary: 12.78 MB

write speed:
csv: sprintf + file.write (slow)
binary: memcpy + file.write (fast)
```

**why not json:**
```
{"timestamp": 1676389482123, "battery_voltage": 385.2, ...}
~300 bytes/packet (verbose)
requires json parser (cpu overhead)
human-readable but we have tools for that
```

**why not protobuf:**
```
efficient encoding (better than binary)
but requires schema compilation
adds dependency
overkill for simple struct
```

**binary format:**
```cpp
struct TelemetryPacket {
    uint32_t timestamp;
    uint16_t signals[32];
    uint8_t checksum;
} __attribute__((packed));

// write: just dump to file
file.write(&packet, sizeof(packet));

// read: just load from file
file.read(&packet, sizeof(packet));
```

**conversion when needed:**
```bash
# post-race, convert to csv for matlab/excel
python tools/binary_to_csv.py log_12345.bin output.csv
```

**final choice: binary log**

**tradeoff:** human-readability vs performance (performance critical on car)

---

### decision 7: fixed-point telemetry

**choice:** integers with implicit scale (e.g., volts * 10)

**alternatives:**
- floating point (float/double)
- scaled integers (current approach)

**rationale:**

**float comparison:**
```cpp
// float (4 bytes each)
struct Packet {
    float battery_voltage;  // 385.2
    float motor_rpm;        // 3245.0
};

// fixed-point (2 bytes each)
struct Packet {
    uint16_t battery_voltage;  // 3852 (means 385.2)
    uint16_t motor_rpm;        // 3245
};
```

**packet size:**
```
32 signals * 4 bytes (float) = 128 bytes
32 signals * 2 bytes (uint16) = 64 bytes

at 50hz:
float: 6.4 KB/sec
fixed: 3.2 KB/sec

50% bandwidth savings
```

**precision:**
```
uint16 range: 0-65535
if voltage scaled by 10:
  range: 0-6553.5V (more than enough for ev)
  precision: 0.1V (acceptable)

if need higher precision:
  scale by 100 → precision 0.01V
  range becomes 0-655.35V (still ok)
```

**cpu performance:**
```
float multiply: ~10 cycles (m7 has fpu, but still slower)
integer ops: ~1 cycle
decode throughput: 10x faster
```

**when we use floats:**
```
decoder.cpp: convert to float for calculations
telemetry packet: store as uint16 for transmission
pit receiver: convert back to float for display
```

**final choice: fixed-point in packets, float in code**

**tradeoff:** slight complexity vs bandwidth + speed

---

### decision 8: dbc-based decoding

**choice:** auto-generate decoder from dbc file

**alternatives:**
- hardcoded manual decode
- runtime interpreted dbc
- no decode (send raw bytes)

**rationale:**

**manual decode:**
```cpp
// brittle, easy to get wrong
uint16_t voltage = (data[1] << 8) | data[0];
voltage = voltage * 0.1;  // wait, was it 0.1 or 1.0?
```

**dbc-generated:**
```cpp
// correct by construction
decode_BMS_PackData(data, &result);
// result.signals[0] = {name: "voltage", value: 385.2}
```

**when dbc changes:**
```bash
# ecu team updates signal definition
# regenerate decoder (1 command)
python tools/dbc_parser.py ev4.dbc lib/CANDecoder/

# done, no code changes needed
```

**runtime interpretation:**
```cpp
// load dbc at runtime, parse messages dynamically
// pros: no regeneration needed
// cons: slow (parse dbc every message)
//       more ram (store dbc in memory)
//       more complex code
```

**sending raw bytes:**
```
idea: just send raw can frames, decode on pit side
pros: car does minimal work
cons: pit needs dbc file + decoder
      can't do on-car processing (alerts, etc)
      bandwidth waste (send 8 bytes when only need 2)
```

**final choice: dbc auto-generation**

**tradeoff:** build step vs correctness + maintainability

---

## data flow decisions

### decision 9: influxdb for storage

**choice:** time-series database

**alternatives:**
- sqlite
- postgres
- csv files
- no storage (stream only)

**rationale:**

**why time-series db:**
```
telemetry = measurements over time
influxdb optimized for:
- time-based queries ("last 5 minutes")
- high write throughput (50hz * 32 signals = 1600 writes/sec)
- automatic downsampling (1sec avg, 1min avg)
- retention policies (auto-delete old data)
```

**sqlite comparison:**
```sql
-- sqlite: general-purpose
CREATE TABLE telemetry (
    timestamp INTEGER,
    signal_name TEXT,
    value REAL
);
INSERT INTO telemetry VALUES (...);

-- slow for time-range queries
-- no built-in downsampling
-- file-based (manual backup)
```

**influxdb:**
```flux
from(bucket: "telemetry")
  |> range(start: -5m)
  |> filter(fn: (r) => r._field == "battery_voltage")
  |> aggregateWindow(every: 1s, fn: mean)

// optimized indexes for time queries
// column store (fast aggregation)
// built-in clustering, replication
```

**csv files:**
```
simple but:
- no queries (grep? slow)
- no aggregation (need external tools)
- no web api (can't connect marple)
```

**final choice: influxdb**

**tradeoff:** infrastructure complexity vs query capability

---

### decision 10: marple over grafana

**choice:** purpose-built motorsports platform

**alternatives:**
- grafana (general monitoring)
- custom web app
- excel/matlab offline

**rationale:**

**grafana:**
```
pros:
- free and open source
- powerful, customizable
- large community

cons:
- generic (built for servers, iot)
- no lap timing (manual setup)
- no track maps (plugins)
- no video sync
- steep learning curve
```

**marple:**
```
pros:
- motorsports-specific
- automatic lap detection
- track map overlay
- video synchronization
- sector analysis
- driver coaching features

cons:
- paid ($50/month)
- less flexible than grafana
- vendor lock-in
```

**cost-benefit:**
```
grafana: free, but 40 hours to set up features
marple: $600/year, works out-of-box

team engineering time: $0/hour (students)
but time spent on telemetry = time not spent on car

decision: buy marple, spend time improving car
```

**custom web app:**
```
considered: react + plotly + flask
rejected: 200+ hours development
         ongoing maintenance
         not our core competency
```

**final choice: marple for visualization, influxdb for storage**

**tradeoff:** $600/year vs 100+ hours dev time

---

## communication decisions

### decision 11: lora spreading factor 7

**choice:** sf7 (fastest, shortest range)

**alternatives:**
- sf8-12 (slower, longer range)
- adaptive (change based on rssi)

**rationale:**

**spreading factor tradeoff:**
```
sf7:  5.5 kbps, 2km range, 103ms airtime
sf12: 293 bps,  6km range, 2.3sec airtime

our need:
- 50hz = packet every 20ms
- 71 bytes @ sf7 = 103ms airtime
- can have 5 packets in-flight (20ms * 5 = 100ms)
```

**why not sf12:**
```
airtime too long:
- 2.3 sec per packet
- 50hz impossible (would need 0.02hz)
- could drop to 1hz, but defeats real-time goal
```

**range validation:**
```
tested at track:
- sf7: reliable at 1.2km (covers our tracks)
- sf12: works at 3km+ (unnecessary)

tracks we race:
- most <800m
- largest: 1.5km
- sf7 sufficient w/ margin
```

**adaptive sf:**
```
idea: start sf7, increase if packet loss detected
pros: best of both worlds
cons: complex state machine
      mode switching causes gaps
      not worth complexity
```

**final choice: sf7 fixed**

**tradeoff:** range vs latency (latency critical for real-time)

---

### decision 12: 915mhz frequency

**choice:** ism band (unlicensed)

**alternatives:**
- 868mhz (eu)
- 433mhz
- 2.4ghz

**rationale:**

**frequency allocation:**
```
us: 902-928 mhz (ism band, unlicensed)
eu: 863-870 mhz
decision: 915mhz for us competitions
         (team based in us, most events in us)
```

**why not 433mhz:**
```
pros: longer range (lower frequency)
cons: more crowded (garage openers, rc cars)
      larger antenna (wavelength = 69cm vs 33cm)
      lower bandwidth
```

**why not 2.4ghz:**
```
wifi uses 2.4ghz:
- extremely crowded at venues
- interference from:
  - team laptops
  - spectator phones
  - venue wifi
  - rc controllers
- shorter range (higher frequency)
```

**915mhz benefits:**
```
less interference: fewer devices use it
good range: middle ground (not as good as 433, better than 2.4)
small antenna: 33cm wavelength (manageable)
legal: 1w transmit power allowed (vs 100mw @ 2.4ghz)
```

**final choice: 915mhz**

**tradeoff:** us-only vs global compatibility (acceptable, mostly race in us)

---

## performance decisions

### decision 13: 512-message can buffer

**choice:** ring buffer size

**alternatives:**
- smaller (128)
- larger (1024)
- dynamic (resize)

**rationale:**

**buffer sizing math:**
```
can bus: 500 kbps
worst case: all 8-byte messages
overhead: 47 bits (sof, id, crc, ack, eof)
effective: ~300 msgs/sec max

decoder processes at: 500 msgs/sec (measured)

buffer needed:
- if decoder stalls for 1 sec → need 300 msg buffer
- 512 gives 1.7sec margin (512/300)
- acceptable for burst tolerance
```

**why not 128:**
```
too small:
- 128/300 = 0.4 sec tolerance
- if lora tx blocks (103ms airtime)
- and sd write blocks (50ms)
- total: 153ms stall
- 128 buffer ok for normal, but no margin
- prefer safety margin
```

**why not 1024:**
```
memory cost:
- CAN_message_t = 16 bytes
- 1024 * 16 = 16 KB
- teensy has 1 MB → ok
- but diminishing returns
- 512 already gives 1.7sec (plenty)
```

**dynamic resizing:**
```
idea: start small, grow if needed
rejected: complexity
         allocation failures mid-run
         fragmentation
         not worth it
```

**final choice: 512 fixed size**

**tradeoff:** memory (8kb) vs burst tolerance (good)

---

### decision 14: 4kb sd write buffer

**choice:** batch writes to sd card

**alternatives:**
- write every packet (unbuffered)
- larger buffer (16kb)

**rationale:**

**write pattern:**
```
unbuffered:
- open file
- write 71 bytes
- close file
- repeat 50x/sec

= 50 file operations/sec
= sd card thrashing
= wear + heat
```

**buffered:**
```
- accumulate 4kb worth of packets
- write once (one file operation)
- 4kb / 71 bytes = 56 packets
- 56 / 50hz = 1.1 sec buffering

write frequency: ~1 Hz vs 50 Hz
= 98% reduction in file ops
```

**data safety:**
```
concern: if power lost, lose 1 sec of data

mitigation: supercapacitor
- provides 10sec runtime
- enough to flush buffer
- acceptable loss: 1 sec worst-case
```

**why not 16kb:**
```
longer write time:
- 16kb write takes ~30ms
- blocks sd_logger task
- acceptable, but no benefit vs 4kb
- 4kb writes in ~8ms (measured)
```

**final choice: 4kb buffer, flush every 500ms**

**tradeoff:** data loss risk (1sec max) vs write performance (50x better)

---

## tooling decisions

### decision 15: platformio over arduino ide

**choice:** cli build system

**alternatives:**
- arduino ide 2.x
- makefile
- cmake

**rationale:**

**arduino ide:**
```
pros: gui, beginner-friendly
cons: 
- slow builds (no incremental)
- limited library management
- no ci/cd integration
- manual board selection
```

**platformio:**
```
pros:
- cli + vscode extension
- automatic dependency management
- build configurations (debug/release)
- ci/cd friendly
- better library versioning
- cross-platform

cons:
- more complex initially
- learning curve
```

**makefile:**
```
considered: full control
rejected: maintain include paths, flags manually
         error-prone
         team would struggle
```

**why platformio wins:**
```
platformio.ini:
  [env:teensy41]
  lib_deps = FlexCAN_T4@^1.0.0

vs arduino:
  - sketch → include library → scroll through list
  - version conflicts? good luck
  - different computer? re-install all libraries
```

**ci/cd:**
```bash
# github actions
- name: Build
  run: pio run

# works out of box, no configuration
```

**final choice: platformio**

**tradeoff:** initial learning curve vs long-term maintainability

---

### decision 16: uv over pip

**choice:** rust-based package manager

**alternatives:**
- pip
- conda
- poetry

**rationale:**

**pip issues:**
```
slow: 30 sec to install packages
resolution: can fail on conflicts
reliability: dependency hell
```

**uv:**
```
speed: 10-100x faster (rust)
example: requirements.txt w/ 20 packages
  pip:  30 seconds
  uv:   1 second

reliability: better resolver (same as cargo)
determinism: uv.lock ensures reproducible installs
```

**conda:**
```
overkill for our use case
large install size
aimed at data science (we're embedded)
```

**poetry:**
```
better dependency management than pip
but slower than uv
more complex than needed
```

**final choice: uv**

**tradeoff:** none really, uv is strictly better for our case

---

## summary of key tradeoffs

**hardware:**
1. raspi flexibility → teensy determinism ✓
2. single radio simplicity → dual radio reliability ✓
3. wifi familiarity → lora range ✓

**software:**
4. bare metal simplicity → freertos responsiveness ✓
5. mutex safety → lockfree performance ✓
6. csv readability → binary efficiency ✓
7. manual control → dbc automation ✓

**infrastructure:**
8. grafana free → marple purpose-built ✓
9. simple csv → influxdb capability ✓

**communication:**
10. sf12 range → sf7 latency ✓
11. 2.4ghz wifi → 915mhz ism ✓

**performance:**
12. small buffer → large buffer headroom ✓
13. unbuffered sd → 4kb batching ✓

**each decision optimized for:**
- reliability (competition environment)
- performance (real-time requirements)
- maintainability (team continuity)

**philosophy:**
```
simple > complex (but not simpler)
proven > cutting-edge (but stay modern)
performance > cost (within reason)
reliability > features (core must work)
```

these decisions can be revisited for ev6, but for ev5 they represent the optimal balance given constraints.
