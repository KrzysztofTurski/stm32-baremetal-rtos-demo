# STM32F411RE Bare-Metal RTOS Platform

A small preemptive RTOS for the **STM32F411RE (Cortex-M4)**, written in C and ARM assembly. The kernel, IPC mechanisms and peripheral drivers use direct register access and CMSIS, without HAL or FreeRTOS.

The platform integrates periodic sensor sampling, interrupt-driven motion detection and UART logging.

## Hardware demo

NUCLEO-F411RE prototype with LPS25HB, HC-SR04, ADXL345 and a logic analyzer.

![Three-sensor prototype](docs/images/adxl_hardware_setup.jpg)

### UART output

RealTerm capture from the prototype. The output includes temperature and pressure, ultrasonic distance and raw signed XYZ acceleration counts.

![RealTerm sensor output](docs/images/adxl_uart_log.png)

### I2C verification

PulseView capture of the 100 kHz I2C bus, acquired at 12 MHz with 10 million samples.

![ADXL345 I2C transactions](docs/images/adxl_i2c_capture.png)

Two decoded transactions to the ADXL345 (7-bit address `0x53`):

| Register | Read data (hex) | Description |
| --- | --- | --- |
| `0x30` | `12` | INT_SOURCE; ACTIVITY bit set |
| `0x32` | `A8 FF 45 FF 1E FF` | Six-byte XYZ burst read |

The second transfer returns three little-endian signed 16-bit values: X = -88, Y = -187, Z = -226 (raw counts). Both transfers use a repeated START and end with NACK and STOP.

The capture verifies the I2C transactions; INT1 and RTOS scheduling are not captured directly. The photographs and captures document the ADXL345 prototype before repository integration.

## Features

- Round-robin scheduling with a 10 ms SysTick interval.
- PendSV context switching in ARM assembly.
- Five threads (including IdleTask), each with an 8-byte-aligned stack of 800 32-bit words.
- Blocking mutex and single-slot mailboxes with overwrite semantics.
- ISR-to-thread notification through a blocking event mailbox.
- Register-level I2C1 driver with burst transfers, error detection and controller reset on failed transfers.
- TIM2 input capture for ultrasonic distance measurement.
- Single UART writer after scheduler startup.

## Architecture

### System architecture

```mermaid
%%{init: {"htmlLabels": false, "flowchart": {"htmlLabels": false, "padding": 20, "nodeSpacing": 35, "rankSpacing": 45}}}%%
flowchart TD
    APP["Application tasks"]
    subgraph SERVICES["Firmware services"]
        K["RTOS kernel"]
        IPC["IPC services"]
        DRV["Peripheral drivers"]
        IRQ["EXTI handler"]
    end
    MCU["STM32F411RE"]
    LPS_HW["LPS25HB"]
    ADXL_HW["ADXL345"]
    SONAR_HW["HC-SR04"]

    APP --> K
    APP --> IPC
    APP --> DRV
    IPC --> K
    IRQ --> IPC
    K --> MCU
    DRV --> MCU
    MCU -->|EXTI interrupt| IRQ
    MCU <--> LPS_HW
    MCU <--> ADXL_HW
    MCU <--> SONAR_HW

    classDef app fill:#dbeafe,stroke:#2563eb,color:#172554
    classDef kernel fill:#ede9fe,stroke:#7c3aed,color:#3b0764
    classDef driver fill:#ccfbf1,stroke:#0f766e,color:#134e4a
    classDef hardware fill:#f1f5f9,stroke:#64748b,color:#0f172a
    class APP app
    class K,IPC kernel
    class DRV,IRQ driver
    class MCU,LPS_HW,ADXL_HW,SONAR_HW hardware
```

Application tasks: `TaskLPS`, `TaskADXL`, `TaskSonar`, `TaskLogger` and `IdleTask`. RTOS services use SysTick, PendSV, mutexes and mailboxes; peripheral drivers use I2C1, TIM2 and USART2 through CMSIS and direct register access.

### Interrupt-driven data flow

```mermaid
%%{init: {"htmlLabels": false, "flowchart": {"htmlLabels": false, "padding": 20, "nodeSpacing": 35, "rankSpacing": 45}}}%%
flowchart TD
    INT["ADXL345"] -->|INT1 / PB5| ISR["EXTI9_5 ISR"]
    ISR -->|Event| EVT["Event Mailbox"]
    EVT --> A["TaskADXL"]

    L["TaskLPS"] --> LM["LPS Mailbox"]
    A --> AM["ADXL Data Mailbox"]
    S["TaskSonar"] --> SM["Sonar Mailbox"]

    L -.- MUTEX["I2C1 mutex"]
    A -.- MUTEX

    LM --> LOG["TaskLogger"]
    AM --> LOG
    SM --> LOG
    LOG --> UART["USART2 TX"]
    UART --> PC["Serial terminal"]

    classDef task fill:#dbeafe,stroke:#2563eb,color:#172554
    classDef mailbox fill:#ede9fe,stroke:#7c3aed,color:#3b0764
    classDef sync fill:#fef3c7,stroke:#d97706,color:#78350f
    classDef output fill:#dcfce7,stroke:#16a34a,color:#14532d
    classDef hardware fill:#f1f5f9,stroke:#64748b,color:#0f172a
    class L,A,S task
    class EVT,LM,AM,SM mailbox
    class ISR,MUTEX sync
    class LOG,UART,PC output
    class INT hardware
```

Solid arrows show event and data flow. Dotted links indicate shared I2C1 bus synchronization, not data transfers. TaskLogger is the only UART writer after scheduler startup (115200 baud).

### Kernel

SysTick decrements the sleep counters and requests PendSV. PendSV saves the current thread context, selects the next runnable thread and restores its context. IdleTask executes `__WFI()`.

Thread states: `READY`, `SLEEPING`, `BLOCKED_MUTEX`, `BLOCKED_MBOX_RX`.

### Tasks

| Thread | Function | Timing / trigger |
| --- | --- | --- |
| TaskLPS | Temperature and pressure over I2C1 | 6 s sleep between iterations |
| TaskSonar | Median of three HC-SR04 readings | 6 s sleep between measurement groups |
| TaskADXL | Reads INT_SOURCE and raw XYZ over I2C1 | Activity interrupt on INT1 |
| TaskLogger | Reads data mailboxes and formats UART output | 200 ms sleep between iterations |
| IdleTask | Wait for interrupt | No sensor processing |

### ADXL345 interrupt handling

The EXTI handler clears the pending flag and posts an event using `osMailboxPutFromISR()`. TaskADXL blocks on `osMailboxGet()` until an event arrives, then reads the interrupt source and, when activity is confirmed, reads six XYZ bytes. The sample is published through a separate data mailbox.

The ISR does not perform I2C transactions or UART logging. Both sensor tasks acquire the I2C1 mutex before accessing the shared bus. Mailboxes retain the latest sample or pending event; they are not FIFO queues.

Diagnostic variables include `adxlDeviceId`, `adxlIrqCount`, `adxlMotionSamples` and `adxlI2cErrors`.

## Hardware

Target: NUCLEO-F411RE, 16 MHz HSI clock.

| Device | Signal | STM32 pin |
| --- | --- | --- |
| LPS25HB / ADXL345 | I2C1 SCL (AF4) | PB8 |
| LPS25HB / ADXL345 | I2C1 SDA (AF4) | PB9 |
| ADXL345 | INT1 / EXTI5 | PB5 |
| HC-SR04 | TRIG | PA0 |
| HC-SR04 | ECHO / TIM2_CH2 (AF1) | PA1 |
| UART | USART2 TX (AF7) | PA2 |

I2C1: 100 kHz. ADXL345: 7-bit address `0x53`, DEVID `0xE5`, full resolution, ±4 g, 100 Hz output data rate, 125 mg activity threshold. TIM2: 1 µs counter tick.

Use a common ground, suitable I2C pull-ups to 3.3 V and appropriate voltage adaptation for the HC-SR04 ECHO signal.

## Project structure

```text
stm32-baremetal-rtos-demo/
├── core/
│   ├── app/
│   │   ├── app.c/.h
│   │   ├── adxl_irq.c/.h
│   │   └── log/log.c/.h
│   ├── drivers/
│   │   ├── bus/
│   │   │   ├── i2c/i2c1.c/.h
│   │   │   └── usart/usart2.c/.h
│   │   └── sensors/
│   │       ├── adxl345.c/.h
│   │       ├── hc_sr04.c/.h
│   │       └── lps25hb.c/.h
│   └── rtos/
│       ├── osKernel.c/.h
│       ├── osPort.s
│       └── ipc/
│           ├── osMailbox.c/.h
│           └── osMutex.c/.h
├── platform/stm32f411/cmsis/
├── ide/stm32cubeide/
├── docs/images/             # Hardware and protocol captures
├── LICENSE
└── README.md
```

## Build and run

1. Clone the repository and import `ide/stm32cubeide/` as an existing project into STM32CubeIDE (do not copy it into the workspace).
2. Select the Debug build configuration, clean and build the project.
3. Flash the firmware to the NUCLEO-F411RE using ST-LINK.
4. Open a serial terminal at 115200 baud, 8N1.
5. Move the ADXL345 to trigger activity detection and observe the UART output.

The Debug configuration is the intended build target. Release configuration still needs verification.

## Roadmap

- Extended hardware and fault-injection tests.
- FIFO queue IPC and optional timeouts.
- Additional peripheral drivers.

## Background

Inspired by embedded systems courses by Israel Gbati, with extensions for shared-bus synchronization, sensor drivers and interrupt-driven IPC.

## License

[MIT](LICENSE)
