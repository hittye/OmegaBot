<div align="center">

# OmegaBot/RemoteControll

**Teleoperation, live video and route replay for a tracked robot**

![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?style=flat-square&logo=cplusplus)
![Raspberry Pi](https://img.shields.io/badge/Raspberry_Pi-Raspberry_Pi_OS-A22846?style=flat-square&logo=raspberrypi)
![Arduino](https://img.shields.io/badge/Arduino-Uno-00979D?style=flat-square&logo=arduino)
![OpenCV](https://img.shields.io/badge/OpenCV-DNN-5C3EE8?style=flat-square&logo=opencv)
![Platform](https://img.shields.io/badge/Operator-Windows-0078D4?style=flat-square)

[Overview](#overview) · [Architecture](#system-architecture) · [Features](#features) · [Getting started](#getting-started) · [Limitations](#limitations) · [Русская версия](README.ru.md)

</div>

## Overview

OmegaBot lets an operator drive a tracked robot through a maze using a live camera feed. The Windows console displays range readings and highlights cups in the video. The operator can save a frame as a marker or request a short recorded survey.

The Raspberry Pi keeps a history of turns and straight runs. If the Wi-Fi link drops during a run, it can attempt the return trip without the operator PC. An Arduino Uno controls both motors and measures the time of flight of ultrasonic pulses.

## Features

| Capability | Implementation |
|---|---|
| Remote control | WASD, arrow keys and GUI buttons over local Wi-Fi |
| Live video | MJPEG stream from the onboard camera |
| Telemetry | Ultrasonic distance, drive state and onboard event log |
| Marker capture | JPEG snapshots saved on both the operator PC and Raspberry Pi |
| Connection-loss recovery | Reverse replay of recorded movement commands and durations |
| Fault handling | Command watchdog, CRC-8 checks for I²C packets and motor stop on faults |
| Computer vision | YOLOv8n via OpenCV DNN, highlighting the COCO `cup` class on the PC |
| Video survey | Operator-requested timed forward movement and turn with AVI/MJPEG recording in the v7 firmware variant |

This repository pairs the v7 survey controller and corrected Arduino sketch with the YOLO-enabled Windows console. The separate gripper variant is outside this build.

## System architecture

```mermaid
flowchart LR
    subgraph PC["Operator PC · Windows"]
        UI["Win32 GUI"]
        YOLO["OpenCV DNN · YOLOv8n"]
        UI -->|"JPEG frames"| YOLO
        YOLO -->|"Cup detections"| UI
    end
    subgraph PI["Raspberry Pi · Linux"]
        R["C++ onboard controller"]
        CAM["IMX219 camera"] -->|"MJPEG"| R
        R --> LOG["SD card · flight log & snapshots"]
    end
    subgraph MCU["Arduino Uno · ATmega328P"]
        A["Low-level controller"]
        A -->|"PWM + direction"| M["Motor driver & tracks"]
        US["HC-SR04"] -->|"Echo pulse"| A
    end
    UI <-->|"Wi-Fi / TCP :5004"| R
    R <-->|"I²C · 0x12"| A
```

| Layer | Responsibility |
|---|---|
| Windows PC | Native GUI, keyboard input, network client, image display, asynchronous cup detection |
| Raspberry Pi | TCP server, camera capture, route history, mission state, black-box logging |
| Arduino Uno | Real-time motor outputs, ultrasonic ranging, I²C communication and command watchdog |

### Hardware

- Raspberry Pi running Raspberry Pi OS
- Arduino Uno (ATmega328P), motor driver shield and two track motors
- Raspberry Pi Camera Module with IMX219 sensor (CSI)
- HC-SR04 ultrasonic rangefinder.
- Operator computer running Windows and a shared local Wi-Fi network.

### Communication

| Link | Transport |
|---|---|
| Operator PC ↔ Raspberry Pi | TCP, port `5004` |
| Raspberry Pi ↔ Arduino | I²C, bus `/dev/i2c-1`, slave address `0x12` |
| Camera → Raspberry Pi | CSI camera, MJPEG via `rpicam-vid`; USB V4L2 MJPEG alternative |

The TCP application protocol uses a one-byte message type followed by a four-byte network-order payload length and payload. The I²C protocol sends motor commands and reads distance values with CRC-8 validation.

## Connection-loss recovery

During a drive, the onboard controller stores each movement direction and its duration. If the connection is lost during manual operation, the robot first stops and then attempts to return to the start by replaying the movement segments in reverse order with opposite directions.

```mermaid
stateDiagram-v2
    [*] --> READY
    READY --> MANUAL: Start
    MANUAL --> SCAN: Video survey
    SCAN --> MANUAL: Survey complete
    SCAN --> RETURN: Connection lost
    SCAN --> STOPPED: Operator stop
    MANUAL --> RETURN: Connection timeout
    RETURN --> HOME: Recorded path exhausted
    MANUAL --> STOPPED: Operator stop
    RETURN --> STOPPED: Operator stop
    MANUAL --> FAULT: Control fault
    RETURN --> FAULT: Control fault
    HOME --> MANUAL: New run
    STOPPED --> MANUAL: New run
```

The Pi stops manual drive after 300 ms without a fresh direction packet. A 900 ms timeout or closed connection triggers the return sequence during a run. The Arduino independently cuts motor output after 350 ms without a valid motor command. `HOME` means the replay has finished. The robot has no absolute position feedback.

## Computer vision

The Windows application includes an asynchronous YOLOv8n inference worker. When a JPEG frame arrives, the detector automatically processes the latest available frame, without an extra activation button.

1. Decode JPEG and letterbox to 640 × 640 pixels.
2. Run an ONNX model using OpenCV DNN.
3. Filter detections to COCO class `cup` (ID 41).
4. Apply confidence threshold 0.35 and NMS threshold 0.45.
5. Draw bounding boxes and confidence scores on the video.

Object detection is an operator-assistance feature. It does not generate motor commands, approach objects automatically or control a gripper.

## Repository structure

Start with the [Arduino sketch](Arduino/Omegabot/Omegabot.ino), [onboard controller](Raspberry/robot_5.cpp) or [operator console](Windows/pc_5.cpp).

```text
OmegaBot/
├── Arduino/
│   └── Omegabot/
│       └── Omegabot.ino       # Embedded firmware
├── Raspberry/
│   └── robot_5.cpp           # Onboard application
├── Windows/
│   └── pc_5.cpp              # Operator application (YOLO version)
├── README.md
├── README.ru.md
└── .gitignore
```

The YOLO model is an external dependency. If the model fails to load, the console logs the error and continues with the camera feed. Restart the console after adding the model.

## Getting started

### 1. Arduino

Open `Arduino/Omegabot/Omegabot.ino` in Arduino IDE, select **Arduino Uno**, choose its serial port and upload the sketch.

Pin assignments for this sketch

| Connection | Arduino | Raspberry Pi |
|---|---|---|
| I²C SDA | A4 | GPIO2 / physical pin 3 |
| I²C SCL | A5 | GPIO3 / physical pin 5 |
| Motor direction, L / R | D4 / D7 | — |
| Motor PWM, L / R | D5 / D6 | — |
| Ultrasonic TRIG / ECHO | D10 / D11 | — |

Use a shared ground and appropriate bidirectional I²C level shifting between the 3.3 V Raspberry Pi and 5 V Arduino. Check the shield wiring and power requirements before connecting modules. Initially test motor control with the tracks raised.

### 2. Raspberry Pi

Enable I²C in `sudo raspi-config`. Check the presence of the camera and Arduino, then compile the onboard application:

```bash
rpicam-hello --list-cameras
i2cdetect -y 1

cd Raspberry
g++ -std=c++17 -O2 robot_5.cpp -o robot
```

With the IMX219 camera, launch the onboard application using a JPEG stream through standard input:

```bash
rpicam-vid -n -t 0 --rotation 180 --mode 1640:1232:10:P \
  --width 640 --height 480 --framerate 10 --codec mjpeg -o - | ./robot -
```

Adjust camera mode and rotation to your installation. For a compatible USB MJPEG camera, use `./robot /dev/video0` instead. Find the Pi's local IP address with `hostname -I`.

The application listens on port 5004. Use only a trusted local network; the prototype TCP protocol does not provide authentication or encryption.

### 3. Windows operator application

The YOLO-enabled source requires a C++17 compiler (MinGW-w64 / MSYS2 UCRT64), the Win32 SDK headers and OpenCV with the DNN module. In the UCRT64 terminal, from the Windows source folder:

```bash
g++ -std=c++17 -O2 -mwindows -pthread pc_5.cpp -o OmegaBot.exe \
  $(pkg-config --cflags --libs opencv4) \
  -lws2_32 -lgdiplus -lshlwapi -lshell32 -lgdi32 -luser32
```

Use the installed OpenCV pkg-config name (`opencv4` or `opencv5`). Put a compatible `yolov8n.onnx` model beside the executable and launch from that directory. The detector expects a COCO YOLOv8 model with floating-point output shaped `[1, 84, N]`, 640 × 640 input and no embedded NMS.

#### Visual Studio 2022 alternative

The console was also compiled with MSVC and OpenCV 4.12 from vcpkg. Open an **x64 Native Tools Command Prompt** in `Windows`. Adjust `CV` to your installation. This example uses the dynamic `x64-windows` triplet.

```bat
set "CV=%USERPROFILE%\vcpkg\installed\x64-windows"
set "PATH=%CV%\bin;%PATH%"
cl /nologo /utf-8 /EHsc /std:c++17 /O2 /MD /I"%CV%\include\opencv4" /Fe:OmegaBot.exe pc_5.cpp ^
  /link /SUBSYSTEM:WINDOWS /LIBPATH:"%CV%\lib" opencv_core4.lib opencv_imgproc4.lib ^
  opencv_imgcodecs4.lib opencv_dnn4.lib ws2_32.lib gdiplus.lib shlwapi.lib shell32.lib gdi32.lib user32.lib ole32.lib
```

### 4. Operate the robot

Connect the PC and Raspberry Pi to the same local network. Run the onboard software, start `OmegaBot.exe`, enter the Pi's IP address and click **Подключиться** (Connect).

| Input | Action |
|---|---|
| W / ↑ | Forward |
| S / ↓ | Reverse |
| A / ← | Turn left |
| D / → | Turn right |
| Space | Stop the drive |
| Начать заезд | Start a new run |
| Снять метку | Capture the current video marker |
| Видеообзор 360° | Request a timed video survey (v7 onboard application only) |

A movement key also starts a new run when the robot is in a suitable idle state. Release the key to stop manual motion. **Press Space and check for a stop before disconnecting.** Closing the connection during a run can cause the robot to move on its own.

The survey drives forward for 1 second and turns for 2.5 seconds by default. Allow space for both movements. Calibrate `SCAN_FORWARD_MS` and `SCAN_TURN_MS` in the Pi source and rebuild for your platform. A valid range below 120 mm inhibits forward motion. A missing echo does not trigger this check.

### Black-box data

Onboard files are organized by session and run:

```text
blackbox/
└── <session>/
    ├── flight.log
    └── run-1/
        ├── mark-<frame-id>.jpg
        └── scan-<number>.avi  # v7 survey only
```

The flight log records state transitions, connection events, distance and motor commands. Windows saves marker images under its Pictures/OmegaBot folder; v7 also supports transferring recorded survey videos.

## Limitations

- Timed reverse replay is affected by wheel slip, speed variations and obstacles.
- The v7 survey uses fixed motion durations; the nominal 360° angle is not measured by an encoder or IMU.
- The project has no documented benchmark for detection accuracy, inference latency or return-position error.
- The HC-SR04. reports valid distances or a no-echo condition; range data alone is not a map or safety-rated protective system.
- Confirm all hardware functions on the actual robot before use. The project is an educational prototype.

## Project context

Developed as a robotics engineering project at Peter the Great St. Petersburg Polytechnic University (SPbPU), within the Mechatronics and Robotics programme.

## License

OmegaBot is distributed under the [BSD 3-Clause License](LICENSE).

