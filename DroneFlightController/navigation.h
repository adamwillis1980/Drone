#pragma once
#include "config.h"
#include "pid.h"
#include "gps.h"

// =============================================================================
// Horizontal Navigation — Position PID and World-to-Body Frame Transform
// =============================================================================

// ---------------------------------------------------------------------------
// Outputs — rate commands that replace pilot RC input in navigation modes
// ---------------------------------------------------------------------------
extern float NavDesiredRateRoll;    // deg/s — output to inner rate PID
extern float NavDesiredRatePitch;   // deg/s
extern float NavDesiredRateYaw;     // deg/s (usually 0 during RTH)

// Current magnetic heading (degrees, 0 = North, clockwise)
extern float HeadingPsi;            // written by navigation_update_heading()

// ---------------------------------------------------------------------------
// Internal PID state for North and East axes
// ---------------------------------------------------------------------------
static PIDState posPID_north = {0, 0};
static PIDState posPID_east  = {0, 0};

// ---------------------------------------------------------------------------
// navigation_reset_pids
// ---------------------------------------------------------------------------
inline void navigation_reset_pids() {
    pid_reset(posPID_north);
    pid_reset(posPID_east);
    NavDesiredRateRoll  = 0.0f;
    NavDesiredRatePitch = 0.0f;
    NavDesiredRateYaw   = 0.0f;
}

// ---------------------------------------------------------------------------
// navigation_update_heading
//
// Computes the tilt-compensated magnetic heading from the QMC5883L.
// AngleRoll, AnglePitch are in degrees (from compute_accel_angles()).
// MagX, MagY, MagZ are calibrated magnetometer values.
//
// Sets HeadingPsi (degrees, 0 = North, clockwise positive).
// ---------------------------------------------------------------------------
inline void navigation_update_heading(float roll_deg, float pitch_deg,
                                      float mx, float my, float mz) {
    float roll  = roll_deg  * 0.017453f;
    float pitch = pitch_deg * 0.017453f;

    // Tilt compensation (see METHODS_GUIDE.md section 7.3)
    float Mx_comp = mx * cosf(pitch)
                  + my * sinf(roll) * sinf(pitch)
                  + mz * cosf(roll) * sinf(pitch);

    float My_comp = my * cosf(roll)
                  - mz * sinf(roll);

    float psi = atan2f(-My_comp, Mx_comp) * 57.2958f;
    HeadingPsi = fmodf(psi + 360.0f, 360.0f);
}

// ---------------------------------------------------------------------------
// navigation_compute_position_commands
//
// Runs the North/East position PIDs and transforms the outputs into
// body-frame pitch and roll rate commands.
//
// errorNorth, errorEast : metres from target (positive = need to move N/E)
// velNorth, velEast     : current velocity components (m/s, from GPS or 0)
// headingDeg            : current yaw heading (degrees, 0 = North)
//
// Writes NavDesiredRatePitch and NavDesiredRateRoll.
// ---------------------------------------------------------------------------
inline void navigation_compute_position_commands(float errorNorth, float errorEast,
                                                  float velNorth,  float velEast,
                                                  float headingDeg) {
    const float dt = (float)POS_PID_EVERY_N * LOOP_PERIOD_US * 1e-6f;

    // --- North PID ---
    // Use GPS velocity as the derivative term to avoid GPS noise amplification
    float dterm_north = -KD_POS * velNorth;
    float cmdNorth = pid_equation(errorNorth,
                                  KP_POS, KI_POS, 0.0f,  // D=0, handled separately
                                  dt,
                                  POS_ITERM_MAX, POS_OUTPUT_MAX,
                                  posPID_north)
                   + dterm_north;

    // --- East PID ---
    float dterm_east = -KD_POS * velEast;
    float cmdEast  = pid_equation(errorEast,
                                  KP_POS, KI_POS, 0.0f,
                                  dt,
                                  POS_ITERM_MAX, POS_OUTPUT_MAX,
                                  posPID_east)
                   + dterm_east;

    // Clamp world-frame commands
    if (cmdNorth >  POS_OUTPUT_MAX) cmdNorth =  POS_OUTPUT_MAX;
    if (cmdNorth < -POS_OUTPUT_MAX) cmdNorth = -POS_OUTPUT_MAX;
    if (cmdEast  >  POS_OUTPUT_MAX) cmdEast  =  POS_OUTPUT_MAX;
    if (cmdEast  < -POS_OUTPUT_MAX) cmdEast  = -POS_OUTPUT_MAX;

    // --- World → Body frame rotation (yaw only, see METHODS_GUIDE.md §9) ---
    float psi = headingDeg * 0.017453f;    // radians
    float cosPsi = cosf(psi);
    float sinPsi = sinf(psi);

    float desiredPitch_body =  cmdNorth * cosPsi + cmdEast * sinPsi;
    float desiredRoll_body  = -cmdNorth * sinPsi + cmdEast * cosPsi;

    // Scale from tilt angle (degrees) to rate (deg/s)
    NavDesiredRatePitch = desiredPitch_body * POS_TO_RATE;
    NavDesiredRateRoll  = desiredRoll_body  * POS_TO_RATE;
    NavDesiredRateYaw   = 0.0f;  // Let the pilot or a heading-hold controller manage yaw
}

// ---------------------------------------------------------------------------
// navigation_velocity_from_gps
//
// Decomposes GPS ground speed and course into North/East velocity components.
// speedMps  : speed in m/s
// courseDeg : course over ground in degrees (0 = North, clockwise)
// ---------------------------------------------------------------------------
inline void navigation_velocity_from_gps(float speedMps, float courseDeg,
                                          float &velNorth, float &velEast) {
    float courseRad = courseDeg * 0.017453f;
    velNorth = speedMps * cosf(courseRad);
    velEast  = speedMps * sinf(courseRad);
}
