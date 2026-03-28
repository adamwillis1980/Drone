#pragma once
#include "config.h"
#include "altitude.h"
#include "navigation.h"
#include "gps.h"

// =============================================================================
// Flight Mode State Machine
// =============================================================================

// ---------------------------------------------------------------------------
// Flight mode enumeration
// ---------------------------------------------------------------------------
enum FlightMode {
    FM_MANUAL = 0,     // Full pilot RC control
    FM_HOVER,          // Altitude hold; pilot controls horizontal / yaw
    FM_POSITION_HOLD,  // GPS position hold (intermediate; AUX1 + GPS quality)
    FM_RTH_CLIMB,      // Climbing to RTH safe altitude
    FM_RTH_NAVIGATE,   // Flying toward home
    FM_RTH_DESCEND,    // Directly above home; descending
    FM_RTH_LAND,       // Final landing sequence
    FM_DISARMED        // Motors stopped
};

extern FlightMode CurrentFlightMode;

// ---------------------------------------------------------------------------
// Internal state for the state machine
// ---------------------------------------------------------------------------
static FlightMode prevFlightMode  = FM_DISARMED;
static uint32_t   landConfirmStart = 0;   // millis() when landed condition first seen
static bool       landConfirmActive = false;

// AUX switch state (debounced)
static bool aux1_prev = false;
static bool aux2_prev = false;

// RTH descent target altitude (set when entering RTH_DESCEND)
static float rth_descend_target = 0.0f;

// ---------------------------------------------------------------------------
// Helper: is the AUX switch high?
// ---------------------------------------------------------------------------
static inline bool aux_high(uint16_t value) {
    return value > AUX_HIGH_THRESH;
}

// ---------------------------------------------------------------------------
// flightmode_init — call once in setup()
// ---------------------------------------------------------------------------
inline void flightmode_init() {
    CurrentFlightMode = FM_DISARMED;
}

// ---------------------------------------------------------------------------
// flightmode_update
//
// Must be called every main loop iteration after all sensor data and
// ReceiverValues have been updated.
//
// ReceiverValue : full RC channel array (1000–2000 µs per channel)
// armed         : true when the drone is armed (throttle > threshold etc.)
// currentThrottle: ReceiverValue[CH_THROTTLE]
// ---------------------------------------------------------------------------
inline void flightmode_update(uint16_t ReceiverValue[], bool armed,
                               float currentThrottle)
{
    bool aux1 = aux_high(ReceiverValue[CH_AUX1]);
    bool aux2 = aux_high(ReceiverValue[CH_AUX2]);

    // -----------------------------------------------------------------------
    // Disarmed guard — do nothing autonomous if motors are not armed
    // -----------------------------------------------------------------------
    if (!armed) {
        if (CurrentFlightMode != FM_DISARMED) {
            navigation_reset_pids();
            altitude_reset_pid();
        }
        CurrentFlightMode = FM_DISARMED;
        prevFlightMode    = FM_DISARMED;
        return;
    }

    // -----------------------------------------------------------------------
    // AUX2 LOW while in any RTH state → pilot override → HOVER
    // -----------------------------------------------------------------------
    if (!aux2 && (CurrentFlightMode == FM_RTH_CLIMB    ||
                  CurrentFlightMode == FM_RTH_NAVIGATE ||
                  CurrentFlightMode == FM_RTH_DESCEND  ||
                  CurrentFlightMode == FM_RTH_LAND))
    {
        navigation_reset_pids();
        altitude_hover_activate(currentThrottle, AltitudeEstimate);
        CurrentFlightMode = FM_HOVER;
    }

    // -----------------------------------------------------------------------
    // State transitions
    // -----------------------------------------------------------------------
    switch (CurrentFlightMode) {

        // -------------------------------------------------------------------
        case FM_DISARMED:
            CurrentFlightMode = FM_MANUAL;
            break;

        // -------------------------------------------------------------------
        case FM_MANUAL:
            if (aux1 && !aux1_prev) {
                // AUX1 just toggled HIGH → enter HOVER
                altitude_hover_activate(currentThrottle, AltitudeEstimate);
                CurrentFlightMode = FM_HOVER;
            }
            break;

        // -------------------------------------------------------------------
        case FM_HOVER:
            if (!aux1) {
                // AUX1 toggled LOW → return to manual
                altitude_reset_pid();
                CurrentFlightMode = FM_MANUAL;

            } else if (aux2 && !aux2_prev) {
                // AUX2 just toggled HIGH → begin RTH
                if (!gps_quality_ok() || !HomeSet) {
                    // GPS not ready — stay in HOVER, flash status LED
                    digitalWrite(PIN_LED_STATUS, HIGH);
                } else if (gps_distance_to_home() > GEOFENCE_RADIUS_M) {
                    // Too far — don't attempt RTH
                    digitalWrite(PIN_LED_STATUS, HIGH);
                } else {
                    // Good GPS + within geofence → climb to safe altitude
                    navigation_reset_pids();
                    TargetAltitude    = RTH_SAFE_ALTITUDE;
                    CurrentFlightMode = FM_RTH_CLIMB;
                }
            }
            break;

        // -------------------------------------------------------------------
        case FM_RTH_CLIMB:
            // Rising to RTH_SAFE_ALTITUDE using altitude hold
            if (AltitudeEstimate >= RTH_SAFE_ALTITUDE - 0.5f) {
                // Reached safe altitude — start navigating home
                navigation_reset_pids();
                CurrentFlightMode = FM_RTH_NAVIGATE;
            }
            break;

        // -------------------------------------------------------------------
        case FM_RTH_NAVIGATE:
            {
                float dist = gps_distance_to_home();

                // GPS lost mid-flight — fall back to hover
                if (!gps_quality_ok()) {
                    navigation_reset_pids();
                    CurrentFlightMode = FM_HOVER;
                    digitalWrite(PIN_LED_STATUS, HIGH);
                    break;
                }

                if (dist < RTH_APPROACH_RADIUS) {
                    // Close enough — switch to descent
                    navigation_reset_pids();
                    rth_descend_target = AltitudeEstimate;
                    CurrentFlightMode  = FM_RTH_DESCEND;
                }
            }
            break;

        // -------------------------------------------------------------------
        case FM_RTH_DESCEND:
            // Slowly lower TargetAltitude each loop at RTH_DESCEND_RATE
            {
                const float dt = LOOP_PERIOD_US * 1e-6f;
                TargetAltitude -= RTH_DESCEND_RATE * dt;
                if (TargetAltitude < 0.0f) TargetAltitude = 0.0f;

                if (AltitudeEstimate <= 1.0f) {
                    CurrentFlightMode = FM_RTH_LAND;
                    TargetAltitude    = 0.0f;
                }
            }
            break;

        // -------------------------------------------------------------------
        case FM_RTH_LAND:
            // Very slow descent, wait for ground contact
            {
                const float dt = LOOP_PERIOD_US * 1e-6f;
                TargetAltitude -= (RTH_DESCEND_RATE * 0.4f) * dt;   // 40% descent rate
                if (TargetAltitude < 0.0f) TargetAltitude = 0.0f;

                // Landing detection
                bool onGround = (AltitudeEstimate < LAND_ALTITUDE);
                if (onGround) {
                    if (!landConfirmActive) {
                        landConfirmStart  = millis();
                        landConfirmActive = true;
                    } else if ((millis() - landConfirmStart) >= LAND_CONFIRM_MS) {
                        // Confirmed landed — disarm
                        CurrentFlightMode = FM_DISARMED;
                        landConfirmActive = false;
                    }
                } else {
                    landConfirmActive = false;
                }
            }
            break;

        // -------------------------------------------------------------------
        case FM_DISARMED:
            // Handled above
            break;
    }

    // Save AUX switch states for edge detection
    aux1_prev = aux1;
    aux2_prev = aux2;
    prevFlightMode = CurrentFlightMode;
}

// ---------------------------------------------------------------------------
// flightmode_name — returns a human-readable string (for Serial debug)
// ---------------------------------------------------------------------------
inline const char* flightmode_name(FlightMode m) {
    switch (m) {
        case FM_MANUAL:        return "MANUAL";
        case FM_HOVER:         return "HOVER";
        case FM_POSITION_HOLD: return "POS_HOLD";
        case FM_RTH_CLIMB:     return "RTH_CLIMB";
        case FM_RTH_NAVIGATE:  return "RTH_NAV";
        case FM_RTH_DESCEND:   return "RTH_DESC";
        case FM_RTH_LAND:      return "RTH_LAND";
        case FM_DISARMED:      return "DISARMED";
        default:               return "UNKNOWN";
    }
}
