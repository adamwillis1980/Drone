#pragma once

// =============================================================================
// Generic PID Controller
// =============================================================================
// Identical algorithm to the Carbon Aeronautics original but factored into a
// reusable struct so altitude and position controllers share the same code.
// =============================================================================

struct PIDState {
    float prevError;
    float iterm;
};

// ---------------------------------------------------------------------------
// pid_equation — single PID step
//
// Parameters:
//   error     : current error (setpoint − measurement)
//   kp, ki, kd: gains
//   dt        : sample period (seconds)
//   imax      : I-term anti-windup clamp (absolute value)
//   outmax    : output clamp (absolute value)
//   state     : persistent state (must survive between calls)
//
// Returns the PID output, clamped to ±outmax.
// ---------------------------------------------------------------------------
inline float pid_equation(float error,
                          float kp, float ki, float kd,
                          float dt,
                          float imax, float outmax,
                          PIDState &state)
{
    float pterm = kp * error;

    // Trapezoidal integration (matches original Carbon Aeronautics code)
    state.iterm += ki * (error + state.prevError) * dt * 0.5f;
    if (state.iterm >  imax) state.iterm =  imax;
    if (state.iterm < -imax) state.iterm = -imax;

    float dterm = kd * (error - state.prevError) / dt;

    state.prevError = error;

    float output = pterm + state.iterm + dterm;
    if (output >  outmax) output =  outmax;
    if (output < -outmax) output = -outmax;

    return output;
}

// Reset a PID state (call when switching modes to avoid I-term windup)
inline void pid_reset(PIDState &state) {
    state.prevError = 0.0f;
    state.iterm     = 0.0f;
}
