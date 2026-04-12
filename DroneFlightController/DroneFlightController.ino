// =============================================================================
// Carbon Aeronautics — Quadcopter Flight Controller
// Extended with Auto-Hover (Altitude Hold) and Auto-Home (Return-to-Home)
//
// Target:   Teensy 4.0 (ARM Cortex-M7, 600 MHz)
// Language: Arduino C++
// Loop:     250 Hz (4 ms)
//
// Based on the Carbon Aeronautics open-source quadcopter project:
//   https://github.com/CarbonAeronautics
//
// Required libraries:
//   - PulsePosition  (Teensy, bundled)
//   - Wire           (built-in)
//   - TinyGPSPlus    (Arduino Library Manager)
//   - VL53L1X        by Pololu (Arduino Library Manager)
//
// Additional hardware over base Carbon Aeronautics build:
//   - MS5611 barometer      (I2C 0x77)
//   - u-blox NEO-M8N GPS    (Serial2 — pins 7 TX, 8 RX)
//   - QMC5883L compass      (I2C 0x0D)
//   - VL53L1X laser ranger  (I2C 0x29, XSHUT pin 20)
// =============================================================================

#include <Wire.h>
#include <PulsePosition.h>
#include <TinyGPSPlus.h>

#include "config.h"
#include "pid.h"
#include "sensors.h"
#include "altitude.h"
#include "gps.h"
#include "navigation.h"
#include "flightmodes.h"

// =============================================================================
// Global variable definitions
// (declarations live in the respective header files as 'extern')
// =============================================================================

// --- Sensor outputs ---
float RateRoll  = 0, RatePitch  = 0, RateYaw  = 0;
float AccX = 0, AccY = 0, AccZ = 0;
float BaroAltitude  = 0;
float BaroP0        = 0;
float MagX = 0, MagY = 0, MagZ = 0;
float MagOffsetX = 0, MagOffsetY = 0, MagOffsetZ = 0;
float AngleRoll = 0, AnglePitch = 0;

// VL53L1X laser rangefinder
uint16_t LidarRangeMM = 0;
uint8_t  LidarStatus  = 255;   // 255 = not yet initialised

// --- Altitude ---
float AltitudeEstimate  = 0;
float AltitudeVelocity  = 0;
float TargetAltitude    = 0;
float HoverThrottleBase = 1500;

// --- GPS ---
double  GpsLat = 0, GpsLon = 0;
float   GpsSpeedMps = 0, GpsCourse = 0;
uint8_t GpsSats     = 0;
float   GpsHDOP     = 99.0f;
bool    GpsFixValid = false;
bool    GpsNewFix   = false;
double  HomeLat = 0, HomeLon = 0;
float   HomeNorth = 0, HomeEast = 0;
bool    HomeSet   = false;
float   CurrentNorth = 0, CurrentEast = 0;

// --- Navigation ---
float NavDesiredRateRoll  = 0;
float NavDesiredRatePitch = 0;
float NavDesiredRateYaw   = 0;
float HeadingPsi          = 0;

// --- Flight mode ---
FlightMode CurrentFlightMode = FM_DISARMED;

// =============================================================================
// RC Receiver
// =============================================================================
PulsePositionInput ReceiverInput(RISING);
uint16_t ReceiverValue[8] = {1500, 1500, 1000, 1500, 1000, 1000, 1000, 1000};

void read_receiver() {
    int channels = ReceiverInput.available();
    if (channels > 0) {
        for (int i = 0; i < channels && i < 8; i++) {
            uint16_t v = (uint16_t)ReceiverInput.read(i + 1);
            // Basic sanity clamp
            if (v >= 900 && v <= 2100)
                ReceiverValue[i] = v;
        }
    }
}

// =============================================================================
// Inner-loop PID states
// =============================================================================
static PIDState ratePID_roll  = {0, 0};
static PIDState ratePID_pitch = {0, 0};
static PIDState ratePID_yaw   = {0, 0};

// =============================================================================
// Motor output
// =============================================================================
static float MotorInput[4];   // 0=FR, 1=RL, 2=FL, 3=RR

void motor_mix_and_write(float InputThrottle,
                          float InputRoll,
                          float InputPitch,
                          float InputYaw)
{
    // X-frame quadcopter mixing (matches Carbon Aeronautics convention)
    // Motor 1 = Front-Right (CW),  Motor 2 = Rear-Left  (CW)
    // Motor 3 = Front-Left  (CCW), Motor 4 = Rear-Right (CCW)
    MotorInput[0] = 1.024f * (InputThrottle - InputRoll - InputPitch - InputYaw);
    MotorInput[1] = 1.024f * (InputThrottle - InputRoll + InputPitch + InputYaw);
    MotorInput[2] = 1.024f * (InputThrottle + InputRoll + InputPitch - InputYaw);
    MotorInput[3] = 1.024f * (InputThrottle + InputRoll - InputPitch + InputYaw);

    bool disarm = (InputThrottle < THROTTLE_ARM_MAX);

    for (int i = 0; i < 4; i++) {
        if (disarm) {
            MotorInput[i] = MOTOR_DISARM;
        } else {
            if (MotorInput[i] < MOTOR_IDLE)  MotorInput[i] = MOTOR_IDLE;
            if (MotorInput[i] > MOTOR_MAX)   MotorInput[i] = MOTOR_MAX;
        }
        analogWrite(PIN_ESC_1 + i, (int)MotorInput[i]);
    }
}

// =============================================================================
// Battery monitoring
// =============================================================================
static float Voltage = 0, Current = 0;
static float mAh_consumed = 0;

void battery_update() {
    Voltage = analogRead(PIN_BATTERY_V) * BATTERY_VOLTAGE_SCALE;
    Current = analogRead(PIN_BATTERY_I) * BATTERY_CURRENT_SCALE;

    const float dt_h = LOOP_PERIOD_US * (1.0f / 3.6e9f);   // hours per loop
    mAh_consumed += Current * 1000.0f * dt_h;

    bool lowBattery = (Voltage > 0.5f && Voltage < BATTERY_LOW_VOLTS);
    digitalWrite(PIN_LED_BATTERY, lowBattery ? HIGH : LOW);
}

// =============================================================================
// Loop counters for divided-rate tasks
// =============================================================================
static uint8_t baro_counter    = 0;
static uint8_t mag_counter     = 0;
static uint8_t alt_pid_counter = 0;
static uint8_t pos_pid_counter = 0;

// =============================================================================
// Setup
// =============================================================================
void setup() {
    Serial.begin(115200);
    Wire.begin();
    Wire.setClock(400000);   // 400 kHz Fast Mode I2C

    // PWM outputs for ESCs
    analogWriteFrequency(PIN_ESC_1, 250);
    analogWriteFrequency(PIN_ESC_2, 250);
    analogWriteFrequency(PIN_ESC_3, 250);
    analogWriteFrequency(PIN_ESC_4, 250);
    analogWriteResolution(12);

    // Status LEDs
    pinMode(PIN_LED_BATTERY, OUTPUT);
    pinMode(PIN_LED_STATUS,  OUTPUT);

    // RC receiver
    ReceiverInput.begin(PIN_RECEIVER);

    // Sensors
    mpu6050_init();
    ms5611_init();
    qmc5883l_init();
    lidar_init();   // VL53L1X — must come after Wire.begin()
    gps_init();
    flightmode_init();

    // Wait for ESCs to power up
    for (int i = 0; i < 4; i++)
        analogWrite(PIN_ESC_1 + i, MOTOR_DISARM);
    delay(3000);

    // Calibrate gyroscope
    Serial.println("Calibrating gyroscope...");
    mpu6050_calibrate(2000);
    Serial.println("Gyro calibration done.");

    // Establish barometric reference pressure (average first 100 readings)
    Serial.println("Calibrating barometer...");
    BaroP0 = 0;
    for (int i = 0; i < 200; i++) {
        ms5611_update();
        delay(5);
    }
    Serial.print("P0 = "); Serial.println(BaroP0);
    AltitudeEstimate = 0.0f;

    Serial.println("Setup complete. Waiting for GPS fix...");
}

// =============================================================================
// Main Loop — 250 Hz
// =============================================================================
static uint32_t LoopTimer = 0;

void loop() {
    // =========================================================================
    // 1. Read MPU-6050 gyro + accelerometer (every loop, 250 Hz)
    // =========================================================================
    mpu6050_read();
    compute_accel_angles();

    // =========================================================================
    // 2. Read barometer (every BARO_EVERY_N loops)
    // =========================================================================
    if (++baro_counter >= BARO_EVERY_N) {
        baro_counter = 0;
        ms5611_update();
    }

    // =========================================================================
    // 3. Read magnetometer (every MAG_EVERY_N loops)
    // =========================================================================
    if (++mag_counter >= MAG_EVERY_N) {
        mag_counter = 0;
        qmc5883l_read();
        navigation_update_heading(AngleRoll, AnglePitch, MagX, MagY, MagZ);
    }

    // =========================================================================
    // 4. Drain GPS UART buffer (every loop, non-blocking)
    // =========================================================================
    gps_update_nonblocking();

    // Save home point when quality is good
    if (!HomeSet) gps_try_save_home();

    // =========================================================================
    // 5. Read LiDAR (non-blocking poll — every loop, 250 Hz)
    // =========================================================================
    lidar_update();   // updates LidarRangeMM / LidarStatus when data ready

    // =========================================================================
    // 6a. Altitude complementary filter — baro + accel + LiDAR fusion (250 Hz)
    // =========================================================================
    float accelZ_w = accelZ_world_from_imu(AnglePitch, AngleRoll, AccZ);
    float baro_src = (BaroP0 > 1.0f) ? BaroAltitude : 0.0f;
    altitude_complementary_filter(baro_src, accelZ_w, LidarRangeMM, LidarStatus);

    // =========================================================================
    // 6b. RC receiver update
    // =========================================================================
    read_receiver();

    // =========================================================================
    // 7. Arming logic (throttle low = armed/disarmed flag)
    // =========================================================================
    bool armed = (ReceiverValue[CH_THROTTLE] > THROTTLE_ARM_MAX);

    // =========================================================================
    // 8. Flight mode state machine
    // =========================================================================
    flightmode_update(ReceiverValue, armed, (float)ReceiverValue[CH_THROTTLE]);

    // =========================================================================
    // 9. Outer loops — compute desired rates and throttle per flight mode
    // =========================================================================
    float DesiredRateRoll  = 0;
    float DesiredRatePitch = 0;
    float DesiredRateYaw   = 0;
    float InputThrottle    = (float)ReceiverValue[CH_THROTTLE];

    switch (CurrentFlightMode) {

        // ---------------------------------------------------------------------
        case FM_MANUAL:
        case FM_DISARMED:
            DesiredRateRoll  = RATE_SCALE * (ReceiverValue[CH_ROLL]  - 1500);
            DesiredRatePitch = RATE_SCALE * (ReceiverValue[CH_PITCH] - 1500);
            DesiredRateYaw   = RATE_SCALE * (ReceiverValue[CH_YAW]   - 1500);
            InputThrottle    = ReceiverValue[CH_THROTTLE];
            break;

        // ---------------------------------------------------------------------
        case FM_HOVER:
            DesiredRateRoll  = RATE_SCALE * (ReceiverValue[CH_ROLL]  - 1500);
            DesiredRatePitch = RATE_SCALE * (ReceiverValue[CH_PITCH] - 1500);
            DesiredRateYaw   = RATE_SCALE * (ReceiverValue[CH_YAW]   - 1500);

            // Altitude hold — pilot can trim altitude with throttle stick
            altitude_apply_trim((float)ReceiverValue[CH_THROTTLE]);

            if (++alt_pid_counter >= ALT_PID_EVERY_N) {
                alt_pid_counter = 0;
                float adj = altitude_pid_output();
                InputThrottle = HoverThrottleBase + adj;
            }
            break;

        // ---------------------------------------------------------------------
        case FM_RTH_CLIMB:
        case FM_RTH_NAVIGATE:
        case FM_RTH_DESCEND:
        case FM_RTH_LAND:
            // Altitude hold active (TargetAltitude managed by state machine)
            if (++alt_pid_counter >= ALT_PID_EVERY_N) {
                alt_pid_counter = 0;
                float adj = altitude_pid_output();
                InputThrottle = HoverThrottleBase + adj;
            }

            // Position navigation (RTH_NAVIGATE and RTH_DESCEND only)
            if (CurrentFlightMode == FM_RTH_NAVIGATE ||
                CurrentFlightMode == FM_RTH_DESCEND)
            {
                if (++pos_pid_counter >= POS_PID_EVERY_N) {
                    pos_pid_counter = 0;

                    // Error = target (home) − current position
                    float errorNorth = -CurrentNorth;   // home is at 0,0
                    float errorEast  = -CurrentEast;

                    // GPS velocity components
                    float velNorth = 0, velEast = 0;
                    navigation_velocity_from_gps(GpsSpeedMps, GpsCourse,
                                                  velNorth, velEast);

                    navigation_compute_position_commands(errorNorth, errorEast,
                                                          velNorth,  velEast,
                                                          HeadingPsi);
                }
                DesiredRateRoll  = NavDesiredRateRoll;
                DesiredRatePitch = NavDesiredRatePitch;
                DesiredRateYaw   = NavDesiredRateYaw;
            } else {
                // RTH_CLIMB — hold position, no horizontal navigation yet
                DesiredRateRoll  = 0;
                DesiredRatePitch = 0;
                DesiredRateYaw   = 0;
            }
            break;

        default:
            break;
    }

    // =========================================================================
    // 10. Inner rate PID controllers
    // =========================================================================
    const float dt = LOOP_PERIOD_US * 1e-6f;

    float InputRoll = pid_equation(DesiredRateRoll  - RateRoll,
                                   KP_RATE_ROLL, KI_RATE_ROLL, KD_RATE_ROLL,
                                   dt, 400.0f, 400.0f, ratePID_roll);

    float InputPitch = pid_equation(DesiredRatePitch - RatePitch,
                                    KP_RATE_PITCH, KI_RATE_PITCH, KD_RATE_PITCH,
                                    dt, 400.0f, 400.0f, ratePID_pitch);

    float InputYaw = pid_equation(DesiredRateYaw   - RateYaw,
                                  KP_RATE_YAW, KI_RATE_YAW, KD_RATE_YAW,
                                  dt, 400.0f, 400.0f, ratePID_yaw);

    // Reset rate PIDs when disarmed to prevent windup
    if (!armed) {
        pid_reset(ratePID_roll);
        pid_reset(ratePID_pitch);
        pid_reset(ratePID_yaw);
    }

    // =========================================================================
    // 11. Motor mixing and output
    // =========================================================================
    motor_mix_and_write(InputThrottle, InputRoll, InputPitch, InputYaw);

    // =========================================================================
    // 12. Battery monitoring
    // =========================================================================
    battery_update();

    // =========================================================================
    // 13. Serial telemetry (comment out for flight — adds latency)
    // =========================================================================
#ifdef SERIAL_TELEMETRY
    static uint8_t telem_counter = 0;
    if (++telem_counter >= 50) {   // 5 Hz print rate
        telem_counter = 0;
        Serial.print("MODE:"); Serial.print(flightmode_name(CurrentFlightMode));
        Serial.print(" ALT:");  Serial.print(AltitudeEstimate, 1);
        Serial.print("/");      Serial.print(TargetAltitude, 1);
        Serial.print(" N:");    Serial.print(CurrentNorth, 1);
        Serial.print(" E:");    Serial.print(CurrentEast, 1);
        Serial.print(" HDG:");  Serial.print(HeadingPsi, 0);
        Serial.print(" SATS:"); Serial.print(GpsSats);
        Serial.print(" HDOP:"); Serial.print(GpsHDOP, 1);
        Serial.print(" V:");    Serial.print(Voltage, 2);
        Serial.print(" mAh:");  Serial.println(mAh_consumed, 0);
    }
#endif

    // =========================================================================
    // 14. Loop timer — wait for 4 ms period
    // =========================================================================
    while (micros() - LoopTimer < LOOP_PERIOD_US);
    LoopTimer = micros();
}
