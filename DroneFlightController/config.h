#pragma once

// =============================================================================
// Carbon Aeronautics — Flight Controller Configuration
// =============================================================================
// All tunable parameters are centralised here.
// =============================================================================

// -----------------------------------------------------------------------------
// Hardware — Pins
// -----------------------------------------------------------------------------
#define PIN_ESC_1        1    // Front-right motor (CW)
#define PIN_ESC_2        2    // Rear-left   motor (CW)
#define PIN_ESC_3        3    // Front-left  motor (CCW)
#define PIN_ESC_4        4    // Rear-right  motor (CCW)
#define PIN_RECEIVER     14   // PulsePosition input
#define PIN_BATTERY_V    15   // Voltage divider ADC
#define PIN_BATTERY_I    21   // Current sensor ADC
#define PIN_LED_BATTERY  5    // Low-battery LED
#define PIN_LED_STATUS   6    // Flight-mode status LED (new)
#define PIN_LIDAR_XSHUT  20   // VL53L1X XSHUT — pull LOW to reset, HIGH to run

// GPS UART — Serial2 on Teensy 4.0
//   Pin 7 = Serial2 RX  → connect to GPS module TX pin
//   Pin 8 = Serial2 TX  → connect to GPS module RX pin
// NEO-M8N ships at 9600 baud by default.  To use 115200 (recommended for 10 Hz
// NMEA output) you must first send the UBX-CFG-PRT configuration command to the
// module once at 9600, then change this define and re-flash.
#define GPS_SERIAL       Serial2
#define GPS_BAUD         9600    // change to 115200 after configuring the module

// -----------------------------------------------------------------------------
// Hardware — I2C Addresses
// -----------------------------------------------------------------------------
#define MPU6050_ADDR     0x68
#define MS5611_ADDR      0x77   // CSB pin high; use 0x76 if CSB tied low
#define QMC5883L_ADDR    0x0D

// -----------------------------------------------------------------------------
// Loop Timing
// -----------------------------------------------------------------------------
#define LOOP_PERIOD_US   4000   // 4 ms → 250 Hz main loop
#define BARO_EVERY_N     2      // Read barometer every N loops (~125 Hz)
#define MAG_EVERY_N      10     // Read magnetometer every N loops (~25 Hz)
#define ALT_PID_EVERY_N  5      // Run altitude PID every N loops (50 Hz)
#define POS_PID_EVERY_N  25     // Run position PID every N loops (10 Hz)

// -----------------------------------------------------------------------------
// Inner Rate PID Gains (existing Carbon Aeronautics values)
// -----------------------------------------------------------------------------
#define KP_RATE_ROLL     0.6f
#define KI_RATE_ROLL     3.5f
#define KD_RATE_ROLL     0.03f

#define KP_RATE_PITCH    0.6f
#define KI_RATE_PITCH    3.5f
#define KD_RATE_PITCH    0.03f

#define KP_RATE_YAW      2.0f
#define KI_RATE_YAW      12.0f
#define KD_RATE_YAW      0.0f

// -----------------------------------------------------------------------------
// Outer Altitude PID Gains
// -----------------------------------------------------------------------------
#define KP_ALT           1.5f
#define KI_ALT           0.2f
#define KD_ALT           5.0f
#define ALT_ITERM_MAX    200.0f
#define ALT_OUTPUT_MAX   300.0f   // Max throttle adjustment from PID (µs equiv)

// -----------------------------------------------------------------------------
// Outer Position PID Gains
// -----------------------------------------------------------------------------
#define KP_POS           0.4f
#define KI_POS           0.01f
#define KD_POS           0.8f
#define POS_ITERM_MAX    50.0f
#define POS_OUTPUT_MAX   10.0f    // Max tilt command (degrees)

// Scale factor: degrees of tilt → deg/s rate command for inner loop
#define POS_TO_RATE      10.0f

// -----------------------------------------------------------------------------
// Motor Limits
// -----------------------------------------------------------------------------
#define MOTOR_IDLE       1180     // µs — minimum running speed
#define MOTOR_MAX        1999     // µs — maximum speed
#define MOTOR_DISARM     1000     // µs — stopped
#define THROTTLE_ARM_MIN 1020     // µs — throttle below this = disarmed
#define THROTTLE_ARM_MAX 1050

// -----------------------------------------------------------------------------
// RC Channel Mapping
// -----------------------------------------------------------------------------
#define CH_ROLL          0
#define CH_PITCH         1
#define CH_THROTTLE      2
#define CH_YAW           3
#define CH_AUX1          4   // Hover mode switch
#define CH_AUX2          5   // Return-to-home switch
#define AUX_HIGH_THRESH  1500   // µs threshold to detect switch HIGH

// Rate scaling: maps ±500 µs stick to ±75 deg/s
#define RATE_SCALE       0.15f

// Altitude trim: maps ±500 µs to ±1.5 m/s climb rate
#define CLIMB_RATE_SCALE 0.003f
#define TRIM_DEADBAND    50     // µs dead-band around 1500 centre

// -----------------------------------------------------------------------------
// Altitude / Navigation Settings
// -----------------------------------------------------------------------------
#define RTH_SAFE_ALTITUDE    10.0f   // m — minimum RTH climb altitude
#define RTH_APPROACH_RADIUS  1.5f    // m — switch to descend within this dist
#define RTH_DESCEND_RATE     0.5f    // m/s — descent speed during RTH
#define LAND_ALTITUDE        0.15f   // m — consider landed below this
#define LAND_CONFIRM_MS      2000    // ms — must stay landed for this long

// Complementary filter coefficient for altitude fusion
#define ALT_COMP_ALPHA       0.9921f  // τ ≈ 0.5 s

// Barometric formula constants
#define BARO_R               6371000.0f  // Earth radius (m)
#define BARO_A               44330.0f
#define BARO_B               5.255f

// Maximum allowed distance from home (geofence)
#define GEOFENCE_RADIUS_M    200.0f

// GPS quality thresholds
#define GPS_MIN_SATS         4
#define GPS_MAX_HDOP         2.5f
#define GPS_HOME_SPEED_MPS   0.5f    // m/s — must be below this to save home
#define GPS_HOME_STABLE_MS   3000    // ms — must be stable for this long

// VL53L1X laser rangefinder — altitude blending thresholds
// Below LIDAR_BLEND_FLOOR the fused altitude is 100% LiDAR; above
// LIDAR_BLEND_CEIL it is 100% barometer; between them it blends linearly.
#define LIDAR_BLEND_CEIL     3.5f    // m — above this LiDAR weight = 0
#define LIDAR_BLEND_FLOOR    0.0f    // m — below this LiDAR weight = 1
#define LIDAR_VALID_MIN_MM   40      // mm — below this treat as ground contact
#define LIDAR_VALID_MAX_MM   3900    // mm — above this mark reading invalid
#define LIDAR_TIMING_BUDGET  33000   // µs — timing budget for long-range mode (≤4 m)
#define LIDAR_SHORT_RANGE_M  1.5f    // m — switch to short-range mode for landing

// -----------------------------------------------------------------------------
// Battery Monitoring
// -----------------------------------------------------------------------------
#define BATTERY_VOLTAGE_SCALE  0.00122f  // ADC raw → volts (calibrate per board)
#define BATTERY_CURRENT_SCALE  0.00244f
#define BATTERY_LOW_VOLTS      10.5f     // 3-cell LiPo low threshold
#define BATTERY_CAPACITY_MAH   1000.0f   // mAh of pack (for SoC estimate)
