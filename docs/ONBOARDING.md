# DAQ Team Onboarding Guide

welcome to the ev5 telemetry team. this guide gets you from zero to productive contributor.

---

## week 1: environment setup

### day 1-2: hardware familiarity

**goal:** understand what you're working with

**tasks:**
```
□ read README.md (skim for now, details later)
□ examine teensy 4.1 physical board
  - locate: usb port, reset button, sd card slot
  - find gpio pins for can/lora/xbee
□ identify components on car:
  - where is daq mounted?
  - trace can wiring to ecu
  - locate antennas
□ visit pit station, see laptop setup
```

**questions to answer:**
- what does teensy do?
- where does data come from?
- where does data go?

### day 3: software setup

**install tools:**

```bash
# 1. platformio (firmware build system)
# install uv (fast python package manager)
curl -LsSf https://astral.sh/uv/install.sh | sh

# verify uv installed
uv --version

# install platformio
uv tool install platformio

# OR in a venv (recommended)
uv venv venv
source venv/bin/activate
uv pip install platformio

# verify
pio --version

# 2. python environment (pit-side tools)
cd ev5-telemetry

# create virtual environment w/ uv (fast!)
curl -LsSf https://astral.sh/uv/install.sh | sh
uv venv venv
source venv/bin/activate  # or 'venv\Scripts\activate' on windows

# install dependencies
uv pip install -r pit/requirements.txt

# 3. git setup
git config --global user.name "your name"
git config --global user.email "your@email.com"

# clone repo
git clone https://github.com/your-team/ev5-telemetry
cd ev5-telemetry
```

**verify installation:**
```bash
# can you build?
pio run

# can you run python scripts?
python test/can_injector.py --help
```

if errors, see BUILD.md troubleshooting section.

### day 4-5: first build

**follow build guide:**
```bash
# read BUILD.md sections 1-3

# generate dbc decoder (don't worry about details yet)
python tools/dbc_parser.py DBC/ev4.dbc lib/CANDecoder/

# build firmware
pio run

# expected output:
# RAM:   [====      ]  42.1%
# Flash: [==        ]  18.3%
# SUCCESS
```

**if you have teensy hardware:**
```bash
# connect teensy via usb
# press white button when prompted

pio run --target upload

# open serial monitor
pio device monitor --baud 115200

# you should see boot sequence
```

**if no hardware yet:**
- that's ok, you built firmware!
- move to bench testing

---

## week 2: understand the system

### day 1: architecture study

**read these in order:**
1. ARCHITECTURE.md (overview)
2. README.md section "code architecture"
3. draw the data flow on paper:
   ```
   sensors → ecu → can → teensy → lora → pit → marple
   ```

**mental model check:**
- can you explain to someone how data gets from brake pedal to dashboard?
- quiz yourself: what's the difference between can bus and lora?

### day 2-3: code walkthrough

**read source files:**

start here:
```cpp
// src/main.cpp
void setup() {
    // what happens when teensy boots?
    // trace through each init function
}
```

then tasks:
```cpp
// src/tasks/can_rx.cpp
// what does this task do?
// how fast does it run?

// src/tasks/decoder.cpp  
// what's a "signal"?
// why do we decode?

// src/tasks/radio_tx.cpp
// what's failover mean?
```

**exercise:**
- add a `Serial.printf()` to each task
- rebuild and flash
- watch them print in serial monitor
- you just made your first code change!

### day 4: bench testing

**setup virtual can:**
```bash
# linux only (ask teammate for help on windows)
sudo modprobe vcan
sudo ip link add dev vcan0 type vcan
sudo ip link set up vcan0
```

**run can injector:**
```bash
cd ev5-telemetry
source venv/bin/activate
python test/can_injector.py --rate 50 --scenario idle

# you should see:
# [CAN] BMS: voltage=385.0V, current=5.0A
```

**verify teensy receives it:**
```bash
# in another terminal
pio device monitor

# you should see:
# [CAN_RX] rate: 50 msgs/sec
```

if this works, you understand the full data flow!

### day 5: modify something small

**challenge:** change telemetry rate from 50hz to 10hz

**hints:**
- find the decoder task
- look for `millis() - last_packet_time >= 20`
- change 20 to what?
- rebuild, test, verify in serial monitor

**verify:** packet rate should drop to 10/sec

---

## week 3: first real contribution

### choose a starter task

**option a: documentation**
- fix typo in README
- add comments to confusing code
- write troubleshooting guide for issue you hit

**option b: testing**
- run full test suite (see TEST.md)
- document results
- find and report bugs

**option c: feature**
- add new can message (follow customization guide)
- implement led status indicators
- add serial command interface

### code review process

**before you commit:**
```bash
# does it compile?
pio run

# does it run without errors?
pio run --target upload
pio device monitor

# is it formatted?
# (add to your editor: clang-format on save)
```

**create pull request:**
```bash
git checkout -b your-feature-name
git add .
git commit -m "brief description of change"
git push origin your-feature-name

# open PR on github
# request review from senior daq member
```

**code review tips:**
- don't take feedback personally
- ask questions if you don't understand
- learn from others' code

---

## week 4: on-car integration

**shadow experienced member:**
- watch them install hardware
- observe debugging process
- ask "why" questions

**hands-on tasks:**
- help with wiring
- run static tests
- monitor serial output during test
- log any issues

**safety first:**
- never work on car alone
- high voltage is dangerous - ask before touching
- always disconnect lv battery before wiring changes

---

## ongoing learning

### monthly goals

**month 1:**
- understand full system architecture
- contribute one feature or bugfix
- run complete test suite

**month 2:**
- understand can bus protocol
- decode new message type
- optimize for performance

**month 3:**
- design new feature independently
- mentor newer member
- prepare for competition

### resources

**books:**
- "controller area network (can) basics" - kvaser
- "embedded systems programming" - elecia white

**online:**
- teensy forum: forum.pjrc.com
- platformio docs: docs.platformio.org
- can bus tutorial: csselectronics.com/pages/can-bus-simple-intro-tutorial

**internal:**
- ask in #daq slack channel
- schedule 1:1 with daq lead
- attend weekly daq meetings

---

## common beginner mistakes

### mistake 1: not reading documentation
**symptom:** asking questions answered in README
**fix:** search docs first, then ask

### mistake 2: working on wrong branch
**symptom:** merging broken code to main
**fix:** always create feature branch

### mistake 3: not testing before commit
**symptom:** breaking build for everyone
**fix:** run `pio run` before every commit

### mistake 4: copy-pasting without understanding
**symptom:** code works but you don't know why
**fix:** read every line, understand every function

### mistake 5: afraid to ask questions
**symptom:** stuck for hours on simple issue
**fix:** ask in slack after 15min of debugging

---

## debugging 101

### when code won't compile

**error:** `undefined reference to 'function_name'`
```bash
# check: did you include the header?
# check: is function declared in header?
# check: is library added to platformio.ini?
```

**error:** `fatal error: file.h not found`
```bash
# check: is file in correct directory?
# check: is path in platformio.ini include_dirs?
# regenerate dbc decoder if it's can_decoder.h
```

### when teensy won't flash

**symptom:** upload timeout
```bash
# try: press reset button on teensy
# try: different usb cable
# try: different usb port
# check: is teensy_loader_cli installed?
```

### when no can messages received

**symptom:** [CAN_RX] rate: 0 msgs/sec
```bash
# check: is ecu powered on?
# check: can_h and can_l not swapped?
# check: termination resistors present?
# measure: should be 60Ω across can_h/can_l
```

### when to escalate

**ask teammate after 15min stuck**
**ask daq lead after 30min stuck**
**never be stuck for hours in silence**

---

## terminology cheat sheet

**can bus:** communication network connecting ecu, sensors, teensy
**ecu:** electronic control unit, brain of car
**dbc file:** database defining can message formats
**signal:** individual data point (e.g. battery voltage)
**telemetry:** data transmitted from car to pit
**lora:** long-range radio (primary communication)
**xbee:** backup radio (mesh network)
**teensy:** our microcontroller (like arduino but faster)
**freertos:** real-time operating system (runs multiple tasks)
**influxdb:** time-series database (stores telemetry)
**marple:** motorsports data analysis platform

**packet:** bundle of data sent over radio
**checksum:** error detection mechanism
**rssi:** received signal strength indicator
**latency:** delay from sensor to dashboard
**throughput:** amount of data per second

---

## your first day checklist

```
before you leave today:

□ slack access granted
□ github repo access
□ platformio installed and working
□ built firmware successfully
□ know who your mentor is
□ know when next daq meeting is
□ know where to ask questions
□ excited about contributing!
```

---

## mentor responsibilities

if you're mentoring a new member:

**week 1:**
- help with software installation
- answer environment setup questions
- be available for debugging help

**week 2:**
- walk through architecture together
- explain can bus basics
- review their first code change

**week 3:**
- assign appropriate starter task
- code review their PR
- provide constructive feedback

**week 4:**
- bring them to on-car testing
- explain safety procedures
- let them run tests under supervision

**ongoing:**
- check in weekly
- celebrate their wins
- be patient with questions

---

## graduation criteria

you're ready to work independently when you can:

```
□ build and flash firmware without help
□ explain data flow from sensor to dashboard
□ add new can message and verify it works
□ run full test suite and interpret results
□ debug common issues (no can msgs, flash failure)
□ safely work on car hardware
□ review another member's code
□ answer beginner questions
```

typically takes 4-8 weeks depending on prior experience.

---

## advanced topics (later)

once comfortable with basics, explore:

- freertos task scheduling
- lockfree data structures
- can bus bit timing
- lora phy layer parameters
- embedded systems optimization
- power management
- fault injection testing

ask daq lead when ready for advanced projects.

---

## contact info

**daq lead:** [name] - [email] - [slack]
**ecu team lead:** [name] - [email]
**general questions:** #daq slack channel
**urgent issues:** text daq lead

**remember:** everyone was new once. ask questions. break things (in test environment). learn from mistakes. you got this.

---

## your path forward

```
week 1: setup → week 2: understand → week 3: contribute → week 4: integrate

month 1: basics → month 2: intermediate → month 3: advanced

freshman → sophomore → junior → senior → daq lead

start learning. start building. start shipping.
```
