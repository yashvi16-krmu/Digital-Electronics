# Smart Habit Dispenser

## About the Project

The **Smart Habit Dispenser** is an IoT-based project designed to help users maintain their daily habits and routines through scheduled reminders and automatic dispensing.

The project uses an ESP32 controller and an RTC module to keep track of time. At the scheduled time, the system activates an LED and buzzer to notify the user. A motorized component opens the dispenser automatically for a short duration and then closes it.

This project can be used as a prototype for smart medicine reminders, daily habit management, and routine assistance.

## Components Used

- ESP32 Controller
- RTC Module (DS3231)
- Alert Unit (Buzzer)
- LED
- Servo Motor (Motorized Component)
- Jumper Wires
- Breadboard (if required)
- External 5V Power Supply for Servo

## Features

- Real-time clock-based reminders
- Automatic dispensing mechanism
- LED indication for reminders
- Buzzer alert system
- Multiple daily reminder schedules
- Automatic opening and closing of the dispenser
- Serial Monitor for displaying date and time

## Working Principle

1. The RTC module provides the current date and time.
2. The ESP32 continuously checks the time.
3. When the scheduled reminder time arrives, the system activates the LED and buzzer.
4. The servo motor opens the dispenser.
5. After a short duration, the servo motor closes the dispenser.
6. The alert stops automatically after the configured time.

## Circuit Connections

| Component | ESP32 Pin |
|---|---|
| RTC SDA | GPIO 21 |
| RTC SCL | GPIO 22 |
| LED | GPIO 2 |
| Buzzer | GPIO 25 |
| Servo Signal | GPIO 18 |

The RTC is connected through the I2C communication interface. The servo motor uses an external 5V supply with a common ground connected to the ESP32.

## Software Requirements

- Arduino IDE
- ESP32 Board Package
- RTClib by Adafruit
- ESP32Servo Library

## How to Run

1. Install Arduino IDE on your computer.
2. Install the ESP32 board package.
3. Install the required libraries.
4. Connect the components according to the circuit connections.
5. Open the Arduino source code.
6. Select the correct ESP32 board and COM port.
7. Upload the code to the ESP32.
8. Open the Serial Monitor at 115200 baud.
9. Observe the reminders and dispensing mechanism at the scheduled time.

## Reminder Schedule

The project currently supports three daily reminders:

- 9:00 AM
- 1:00 PM
- 8:00 PM

The reminder timings can be modified in the source code according to the user's requirements.

## Applications

- Smart medicine reminder prototype
- Daily habit tracking
- Routine management
- Smart dispensing systems
- IoT-based automation projects

## Future Improvements

- Mobile application integration
- Wi-Fi notifications
- Habit tracking dashboard
- Adjustable reminder schedules
- Display screen for time and reminders
- Reminder confirmation button
- Improved dispensing mechanism

## Conclusion

The Smart Habit Dispenser demonstrates how IoT technology can be used to automate daily routines and provide timely reminders. By combining an ESP32, RTC module, alert unit, LED, and motorized component, the project creates a simple and useful smart automation system.

This project is developed for educational and prototype purposes.

