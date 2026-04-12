#pragma once
#include <Wire.h>
#include "config.h"

// =============================================================================
// Sensor Drivers
// MPU-6050, MS5611, QMC5883L
// =============================================================================

// ---------------------------------------------------------------------------
// Shared output variables — written by the read functions, consumed by main
// ---------------------------------------------------------------------------

// MPU-6050
extern float RateRoll;          // deg/s
extern float RatePitch;
extern float RateYaw;
extern float AccX, AccY, AccZ;  // g  (raw, body frame, Z positive down)

// MS5611
extern float BaroAltitude;      // metres above sea level (calibrated to launch)
extern float BaroP0;            // reference pressure set at startup

// QMC5883L
extern float MagX, MagY, MagZ; // calibrated, body frame
extern float MagOffsetX, MagOffsetY, MagOffsetZ;  // hard-iron offsets

// =============================================================================
// MPU-6050
// =============================================================================

inline void mpu6050_init() {
    Wire.beginTransmission(MPU6050_ADDR);
    Wire.write(0x6B);   // PWR_MGMT_1
    Wire.write(0x00);   // Wake up (clear sleep bit)
    Wire.endTransmission();

    Wire.beginTransmission(MPU6050_ADDR);
    Wire.write(0x1B);   // GYRO_CONFIG
    Wire.write(0x08);   // FS_SEL = 1 → ±500 deg/s, sensitivity 65.5 LSB/deg/s
    Wire.endTransmission();

    Wire.beginTransmission(MPU6050_ADDR);
    Wire.write(0x1C);   // ACCEL_CONFIG
    Wire.write(0x10);   // AFS_SEL = 2 → ±8 g, sensitivity 4096 LSB/g
    Wire.endTransmission();
}

// Calibration offsets — filled by mpu6050_calibrate()
static float GyroCalRoll = 0, GyroCalPitch = 0, GyroCalYaw = 0;

inline void mpu6050_calibrate(int samples = 2000) {
    double sumR = 0, sumP = 0, sumY = 0;
    for (int i = 0; i < samples; i++) {
        Wire.beginTransmission(MPU6050_ADDR);
        Wire.write(0x43);
        Wire.endTransmission();
        Wire.requestFrom(MPU6050_ADDR, 6);
        int16_t gx = Wire.read() << 8 | Wire.read();
        int16_t gy = Wire.read() << 8 | Wire.read();
        int16_t gz = Wire.read() << 8 | Wire.read();
        sumR += (float)gx / 65.5f;
        sumP += (float)gy / 65.5f;
        sumY += (float)gz / 65.5f;
        delayMicroseconds(1000);
    }
    GyroCalRoll  = sumR / samples;
    GyroCalPitch = sumP / samples;
    GyroCalYaw   = sumY / samples;
}

inline void mpu6050_read() {
    // Read gyro (registers 0x43–0x48) and accel (0x3B–0x40) in one burst
    Wire.beginTransmission(MPU6050_ADDR);
    Wire.write(0x3B);
    Wire.endTransmission(false);
    Wire.requestFrom(MPU6050_ADDR, 14);

    int16_t ax = Wire.read() << 8 | Wire.read();
    int16_t ay = Wire.read() << 8 | Wire.read();
    int16_t az = Wire.read() << 8 | Wire.read();
    Wire.read(); Wire.read();   // skip temperature
    int16_t gx = Wire.read() << 8 | Wire.read();
    int16_t gy = Wire.read() << 8 | Wire.read();
    int16_t gz = Wire.read() << 8 | Wire.read();

    // Convert accelerometer to g  (AFS_SEL=2 → 4096 LSB/g)
    AccX = (float)ax / 4096.0f;
    AccY = (float)ay / 4096.0f;
    AccZ = (float)az / 4096.0f;

    // Convert gyro to deg/s and subtract calibration offset
    RateRoll  = (float)gx / 65.5f - GyroCalRoll;
    RatePitch = (float)gy / 65.5f - GyroCalPitch;
    RateYaw   = (float)gz / 65.5f - GyroCalYaw;
}

// =============================================================================
// MS5611 Barometer
// =============================================================================
// Datasheet: TE Connectivity MS5611-01BA03
// =============================================================================

static uint16_t ms5611_C[7];   // Factory calibration coefficients C1–C6

inline void ms5611_send_cmd(uint8_t cmd) {
    Wire.beginTransmission(MS5611_ADDR);
    Wire.write(cmd);
    Wire.endTransmission();
}

inline uint32_t ms5611_read_adc() {
    Wire.beginTransmission(MS5611_ADDR);
    Wire.write(0x00);  // Read ADC
    Wire.endTransmission(false);
    Wire.requestFrom(MS5611_ADDR, 3);
    uint32_t v = (uint32_t)Wire.read() << 16
               | (uint32_t)Wire.read() << 8
               | Wire.read();
    return v;
}

inline void ms5611_init() {
    ms5611_send_cmd(0x1E);  // Reset
    delay(3);

    // Read PROM — coefficients C1..C6 at addresses 0xA2..0xAC
    for (int i = 1; i <= 6; i++) {
        Wire.beginTransmission(MS5611_ADDR);
        Wire.write(0xA0 + i * 2);
        Wire.endTransmission(false);
        Wire.requestFrom(MS5611_ADDR, 2);
        ms5611_C[i] = (uint16_t)Wire.read() << 8 | Wire.read();
    }
}

// State machine for non-blocking ADC conversion
// OSR=256 conversion time ~0.6 ms; we trigger and read on alternate calls
static bool ms5611_reading_pressure = true;
static uint32_t ms5611_raw_P = 0, ms5611_raw_T = 0;
static bool ms5611_conversion_pending = false;

inline void ms5611_update() {
    if (!ms5611_conversion_pending) {
        // Trigger conversion
        if (ms5611_reading_pressure) {
            ms5611_send_cmd(0x40);  // D1 pressure, OSR=256
        } else {
            ms5611_send_cmd(0x50);  // D2 temperature, OSR=256
        }
        ms5611_conversion_pending = true;
    } else {
        // Read result
        uint32_t raw = ms5611_read_adc();
        if (ms5611_reading_pressure) {
            ms5611_raw_P = raw;
        } else {
            ms5611_raw_T = raw;

            // Both values available — compute compensated temperature + pressure
            // Using MS5611 datasheet second-order compensation
            int32_t dT   = (int32_t)ms5611_raw_T - ((int32_t)ms5611_C[5] << 8);
            int32_t TEMP = 2000 + (int32_t)(((int64_t)dT * ms5611_C[6]) >> 23);

            int64_t OFF  = ((int64_t)ms5611_C[2] << 16)
                         + ((int64_t)ms5611_C[4] * dT >> 7);
            int64_t SENS = ((int64_t)ms5611_C[1] << 15)
                         + ((int64_t)ms5611_C[3] * dT >> 8);

            // Second order compensation (low temperature)
            if (TEMP < 2000) {
                int64_t T2    = ((int64_t)dT * dT) >> 31;
                int64_t OFF2  = 5 * ((int64_t)(TEMP - 2000) * (TEMP - 2000)) >> 1;
                int64_t SENS2 = 5 * ((int64_t)(TEMP - 2000) * (TEMP - 2000)) >> 2;
                if (TEMP < -1500) {
                    OFF2  += 7 * (int64_t)(TEMP + 1500) * (TEMP + 1500);
                    SENS2 += 11 * (int64_t)(TEMP + 1500) * (TEMP + 1500) / 2;
                }
                TEMP -= T2;
                OFF  -= OFF2;
                SENS -= SENS2;
            }

            int32_t P = (int32_t)(((int64_t)ms5611_raw_P * SENS >> 21) - OFF) >> 15;
            // P is in Pa × 100 (0.01 mbar)

            float pressure_hPa = P * 0.01f * 0.01f;  // → hPa
            if (BaroP0 < 1.0f) BaroP0 = pressure_hPa;  // first reading = reference

            // Barometric altitude formula
            BaroAltitude = BARO_A * (1.0f - powf(pressure_hPa / BaroP0, 1.0f / BARO_B));
        }
        ms5611_conversion_pending = false;
        ms5611_reading_pressure   = !ms5611_reading_pressure;
    }
}

// =============================================================================
// QMC5883L Magnetometer
// =============================================================================

inline void qmc5883l_init() {
    Wire.beginTransmission(QMC5883L_ADDR);
    Wire.write(0x09);           // Control register 1
    Wire.write(0b00011101);     // OSR=512, RNG=8G, ODR=100Hz, MODE=Continuous
    Wire.endTransmission();

    Wire.beginTransmission(QMC5883L_ADDR);
    Wire.write(0x0B);           // Control register 2
    Wire.write(0x01);           // Soft reset
    Wire.endTransmission();
}

inline void qmc5883l_read() {
    Wire.beginTransmission(QMC5883L_ADDR);
    Wire.write(0x00);           // Data output X LSB
    Wire.endTransmission(false);
    Wire.requestFrom(QMC5883L_ADDR, 6);

    int16_t rx = (int16_t)(Wire.read() | Wire.read() << 8);
    int16_t ry = (int16_t)(Wire.read() | Wire.read() << 8);
    int16_t rz = (int16_t)(Wire.read() | Wire.read() << 8);

    // Apply hard-iron calibration offsets
    MagX = (float)rx - MagOffsetX;
    MagY = (float)ry - MagOffsetY;
    MagZ = (float)rz - MagOffsetZ;
}

// =============================================================================
// Angle estimation from accelerometer (for tilt compensation)
// =============================================================================
// These are low-frequency angle estimates — used only by the magnetometer
// tilt-compensation, NOT for attitude control (the rate PID uses gyro directly).
// =============================================================================

extern float AngleRoll, AnglePitch;  // degrees, updated in main loop

inline void compute_accel_angles() {
    AngleRoll  = atan2f(AccY, AccZ) * 57.2958f;
    AnglePitch = atan2f(-AccX, sqrtf(AccY*AccY + AccZ*AccZ)) * 57.2958f;
}

// =============================================================================
// VL53L1X Laser Rangefinder (Time-of-Flight)
// Library: "VL53L1X" by Pololu  (Arduino Library Manager)
//          https://github.com/pololu/vl53l1x-arduino
//
// Wiring:
//   VCC  → 3.3 V (Teensy 4.0 is 3.3 V logic — do NOT use 5 V)
//   GND  → GND
//   SDA  → Pin 18 (I2C SDA, shared bus)
//   SCL  → Pin 19 (I2C SCL, shared bus)
//   XSHUT → PIN_LIDAR_XSHUT (pin 20) — drive HIGH to enable, LOW to reset
//
// The VL53L1X default I2C address is 0x29.  It shares the bus with
// the MPU-6050 (0x68), MS5611 (0x77), and QMC5883L (0x0D) without conflict.
// =============================================================================
#include <VL53L1X.h>

static VL53L1X lidar;

// Published via extern to altitude.h
extern uint16_t LidarRangeMM;   // latest range in millimetres
extern uint8_t  LidarStatus;    // 0 = valid; see VL53L1X datasheet range_status

// --------------------------------------------------------------------------
// lidar_init — call once in setup() AFTER Wire.begin()
// --------------------------------------------------------------------------
inline void lidar_init() {
    // Bring device out of standby
    pinMode(PIN_LIDAR_XSHUT, OUTPUT);
    digitalWrite(PIN_LIDAR_XSHUT, LOW);
    delay(10);
    digitalWrite(PIN_LIDAR_XSHUT, HIGH);
    delay(10);

    lidar.setTimeout(500);
    if (!lidar.init()) {
        // Sensor not found — flag and continue; altitude.h falls back to baro
        LidarStatus = 255;
        return;
    }

    // Long-range mode: effective range up to ~4 m (reduced accuracy vs. short)
    lidar.setDistanceMode(VL53L1X::Long);
    lidar.setMeasurementTimingBudget(LIDAR_TIMING_BUDGET);

    // Start continuous measurements; inter-measurement period = timing budget
    lidar.startContinuous(LIDAR_TIMING_BUDGET / 1000);  // argument is ms
    LidarStatus = 0;
}

// --------------------------------------------------------------------------
// lidar_update — call every main loop iteration (non-blocking poll)
//
// When a new measurement is ready, updates LidarRangeMM and LidarStatus.
// Automatically switches to short-range mode below LIDAR_SHORT_RANGE_M for
// improved precision during the landing phase.
// --------------------------------------------------------------------------
inline void lidar_update() {
    if (LidarStatus == 255) return;   // sensor not initialised

    if (!lidar.dataReady()) return;   // no new sample yet — come back next loop

    lidar.read(false);   // false = do NOT block if not ready (already checked)

    LidarRangeMM = lidar.ranging_data.range_mm;
    LidarStatus  = lidar.ranging_data.range_status;

    // Dynamic range-mode switching for better landing accuracy:
    // Short-range mode (≤~1.3 m) gives ~±1 mm repeatability vs ±5 mm long-range
    static bool shortRangeActive = false;
    float altM = LidarRangeMM * 0.001f;

    if (!shortRangeActive && altM < LIDAR_SHORT_RANGE_M && LidarStatus == 0) {
        lidar.stopContinuous();
        lidar.setDistanceMode(VL53L1X::Short);
        lidar.setMeasurementTimingBudget(20000);   // 20 ms for short-range
        lidar.startContinuous(20);
        shortRangeActive = true;
    } else if (shortRangeActive && altM > (LIDAR_SHORT_RANGE_M + 0.3f)) {
        // Hysteresis: switch back to long-range with a 0.3 m buffer
        lidar.stopContinuous();
        lidar.setDistanceMode(VL53L1X::Long);
        lidar.setMeasurementTimingBudget(LIDAR_TIMING_BUDGET);
        lidar.startContinuous(LIDAR_TIMING_BUDGET / 1000);
        shortRangeActive = false;
    }
}
