#pragma once
#include "config.h"
#include "pid.h"

// =============================================================================
// Altitude Estimation and Altitude-Hold PID
// =============================================================================

// ---------------------------------------------------------------------------
// Shared state — written here, read by main loop and flightmodes
// ---------------------------------------------------------------------------
extern float AltitudeEstimate;     // metres AGL (fused)
extern float AltitudeVelocity;     // m/s upward (derivative of fused estimate)
extern float TargetAltitude;       // metres — set by flight mode manager
extern float HoverThrottleBase;    // µs throttle at the moment hover was engaged

// Internal altitude PID state
static PIDState altPID = {0, 0};

// Previous fused altitude for velocity estimate
static float alt_prev = 0.0f;

// ---------------------------------------------------------------------------
// altitude_complementary_filter
//
// Three-source altitude fusion: barometer + accelerometer + VL53L1X LiDAR.
//
// Called every main loop iteration (250 Hz).
//
// baro_alt      : barometric altitude (m, relative to launch)
// accelZ_world  : world-frame vertical acceleration (m/s², positive = up)
// lidar_mm      : VL53L1X range in millimetres (pass 0 if not available)
// lidar_status  : VL53L1X range_status (0 = valid; 255 = sensor absent)
//
// Fusion strategy
// ───────────────
// Step 1 — complementary filter (baro + accel), running at 250 Hz.
// Step 2 — blend the result with the LiDAR reading using a linear weight
//          that increases from 0 to 1 as altitude drops from LIDAR_BLEND_CEIL
//          to LIDAR_BLEND_FLOOR.  This means:
//            • Above 3.5 m : 100% baro+accel (LiDAR at/near its range limit)
//            • At 2.0 m    : ~43 % LiDAR, 57 % baro+accel
//            • At 0.5 m    : ~86 % LiDAR, 14 % baro+accel  (precision landing)
//            • At 0.0 m    : 100 % LiDAR  (ground contact detection)
// ---------------------------------------------------------------------------
inline void altitude_complementary_filter(float baro_alt, float accelZ_world,
                                           uint16_t lidar_mm, uint8_t lidar_status)
{
    const float dt = LOOP_PERIOD_US * 1e-6f;

    // --- Step 1: complementary filter (baro + accel integral) ---
    float alt_prev_fused = AltitudeEstimate;

    float baro_fused = ALT_COMP_ALPHA * (AltitudeEstimate + accelZ_world * dt)
                     + (1.0f - ALT_COMP_ALPHA) * baro_alt;

    // --- Step 2: LiDAR blend ---
    bool lidar_valid = (lidar_status == 0)
                    && (lidar_mm >= (uint16_t)LIDAR_VALID_MIN_MM)
                    && (lidar_mm <= (uint16_t)LIDAR_VALID_MAX_MM);

    if (lidar_valid) {
        float lidar_alt = lidar_mm * 0.001f;   // mm → m

        // Linear blend weight: 0 at LIDAR_BLEND_CEIL, 1 at LIDAR_BLEND_FLOOR
        float span = LIDAR_BLEND_CEIL - LIDAR_BLEND_FLOOR;
        float lidar_weight = (span > 0.0f)
            ? (1.0f - (lidar_alt - LIDAR_BLEND_FLOOR) / span)
            : 1.0f;
        if (lidar_weight < 0.0f) lidar_weight = 0.0f;
        if (lidar_weight > 1.0f) lidar_weight = 1.0f;

        AltitudeEstimate = lidar_weight * lidar_alt
                         + (1.0f - lidar_weight) * baro_fused;
    } else {
        AltitudeEstimate = baro_fused;
    }

    // --- Velocity estimate (low-pass filtered finite difference) ---
    float raw_vel = (AltitudeEstimate - alt_prev_fused) / dt;
    AltitudeVelocity = 0.9f * AltitudeVelocity + 0.1f * raw_vel;
}

// ---------------------------------------------------------------------------
// accelZ_world_from_imu
//
// Converts body-frame AccZ (g, positive down) to world-frame upward
// acceleration (m/s²), removing the gravity component.
//
// pitch, roll : Euler angles in degrees
// AccZ        : body-frame Z accelerometer in g (positive down)
// ---------------------------------------------------------------------------
inline float accelZ_world_from_imu(float pitch_deg, float roll_deg, float AccZ_g) {
    float pitch = pitch_deg * 0.017453f;  // deg → rad
    float roll  = roll_deg  * 0.017453f;
    // Project AccZ into world vertical; subtract 1 g to get net acceleration
    float cos_pitch = cosf(pitch);
    float cos_roll  = cosf(roll);
    return (AccZ_g * cos_pitch * cos_roll - 1.0f) * 9.81f;
}

// ---------------------------------------------------------------------------
// altitude_pid_output
//
// Outer-loop altitude PID.  Returns a throttle adjustment in µs.
// Called at ALT_PID rate (every ALT_PID_EVERY_N loops → 50 Hz).
// ---------------------------------------------------------------------------
inline float altitude_pid_output() {
    const float dt = (float)ALT_PID_EVERY_N * LOOP_PERIOD_US * 1e-6f;

    float error = TargetAltitude - AltitudeEstimate;

    float output = pid_equation(error,
                                KP_ALT, KI_ALT, KD_ALT,
                                dt,
                                ALT_ITERM_MAX, ALT_OUTPUT_MAX,
                                altPID);
    return output;
}

// ---------------------------------------------------------------------------
// altitude_hover_activate
//
// Call when transitioning into HOVER mode.  Captures the current throttle
// as the feedforward base and records the current altitude as the target.
// ---------------------------------------------------------------------------
inline void altitude_hover_activate(float currentThrottle, float currentAltitude) {
    HoverThrottleBase = currentThrottle;
    TargetAltitude    = currentAltitude;
    pid_reset(altPID);
}

// ---------------------------------------------------------------------------
// altitude_apply_trim
//
// Adjusts TargetAltitude based on pilot throttle-stick deflection.
// throttleInput : ReceiverValue[CH_THROTTLE] in µs (1000–2000)
// ---------------------------------------------------------------------------
inline void altitude_apply_trim(float throttleInput) {
    float stick  = throttleInput - 1500.0f;
    float absStick = (stick < 0) ? -stick : stick;
    if (absStick > (float)TRIM_DEADBAND) {
        const float dt = LOOP_PERIOD_US * 1e-6f;
        TargetAltitude += stick * CLIMB_RATE_SCALE * dt;
    }
    // Safety floor — don't command below ground
    if (TargetAltitude < 0.5f) TargetAltitude = 0.5f;
}

// ---------------------------------------------------------------------------
// altitude_reset_pid
// ---------------------------------------------------------------------------
inline void altitude_reset_pid() {
    pid_reset(altPID);
}
