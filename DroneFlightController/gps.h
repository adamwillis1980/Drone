#pragma once
#include <TinyGPSPlus.h>
#include "config.h"

// =============================================================================
// GPS Interface — Non-blocking NMEA parsing via TinyGPSPlus
// =============================================================================

static TinyGPSPlus gps_parser;

// ---------------------------------------------------------------------------
// Shared GPS state — updated when a new fix arrives
// ---------------------------------------------------------------------------
extern double  GpsLat, GpsLon;        // current position (decimal degrees)
extern float   GpsSpeedMps;           // ground speed (m/s)
extern float   GpsCourse;             // course over ground (degrees, 0=North)
extern uint8_t GpsSats;               // satellites in view
extern float   GpsHDOP;               // Horizontal Dilution of Precision
extern bool    GpsFixValid;           // true = 3D fix acquired
extern bool    GpsNewFix;             // true for exactly one loop after new fix

// Home point (saved once at arm + stable fix)
extern double  HomeLat, HomeLon;
extern float   HomeNorth, HomeEast;   // always 0 (home is origin)
extern bool    HomeSet;

// Current position relative to home in world frame (metres)
extern float   CurrentNorth, CurrentEast;

// ---------------------------------------------------------------------------
// gps_init — call once in setup()
// ---------------------------------------------------------------------------
inline void gps_init() {
    GPS_SERIAL.begin(GPS_BAUD);
}

// ---------------------------------------------------------------------------
// gps_update_nonblocking
//
// Drain the UART receive buffer each main loop iteration.
// Returns true the first time a complete, valid sentence is processed.
// The GPS fix data is updated in the shared extern variables.
// ---------------------------------------------------------------------------
inline bool gps_update_nonblocking() {
    bool newData = false;

    while (GPS_SERIAL.available()) {
        char c = GPS_SERIAL.read();
        if (gps_parser.encode(c)) {
            newData = true;
        }
    }

    if (!newData) {
        GpsNewFix = false;
        return false;
    }

    // Update shared state from TinyGPSPlus objects
    if (gps_parser.location.isValid()) {
        GpsLat      = gps_parser.location.lat();
        GpsLon      = gps_parser.location.lng();
        GpsFixValid = true;
    } else {
        GpsFixValid = false;
    }

    if (gps_parser.speed.isValid())
        GpsSpeedMps = gps_parser.speed.mps();

    if (gps_parser.course.isValid())
        GpsCourse = gps_parser.course.deg();

    GpsSats = gps_parser.satellites.isValid() ? gps_parser.satellites.value() : 0;
    GpsHDOP = gps_parser.hdop.isValid()       ? gps_parser.hdop.hdop()        : 99.0f;

    // Compute flat-earth North/East offset from home
    if (GpsFixValid && HomeSet) {
        const double DEG_TO_RAD = 0.017453292519943;
        const double R          = 6371000.0;
        double dlat = GpsLat - HomeLat;
        double dlon = GpsLon - HomeLon;
        CurrentNorth = (float)(dlat * DEG_TO_RAD * R);
        CurrentEast  = (float)(dlon * DEG_TO_RAD * R * cos(HomeLat * DEG_TO_RAD));
    }

    GpsNewFix = true;
    return true;
}

// ---------------------------------------------------------------------------
// gps_quality_ok
//
// Returns true when the GPS fix meets minimum quality requirements.
// ---------------------------------------------------------------------------
inline bool gps_quality_ok() {
    return GpsFixValid
        && GpsSats  >= GPS_MIN_SATS
        && GpsHDOP  <= GPS_MAX_HDOP;
}

// ---------------------------------------------------------------------------
// gps_try_save_home
//
// Call every loop while waiting to set the home point.
// Saves home when quality criteria and stability criteria are met.
// Returns true once home has been saved.
// ---------------------------------------------------------------------------
static float  home_stable_timer = 0.0f;

inline bool gps_try_save_home() {
    if (HomeSet) return true;

    if (!gps_quality_ok() || GpsSpeedMps > GPS_HOME_SPEED_MPS) {
        home_stable_timer = 0.0f;
        return false;
    }

    home_stable_timer += LOOP_PERIOD_US * 1e-3f;   // accumulate ms

    if (home_stable_timer >= GPS_HOME_STABLE_MS) {
        HomeLat    = GpsLat;
        HomeLon    = GpsLon;
        HomeNorth  = 0.0f;
        HomeEast   = 0.0f;
        HomeSet    = true;
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// gps_distance_to_home
//
// Returns straight-line distance from current position to home (metres).
// Uses the flat-earth offset stored in CurrentNorth / CurrentEast.
// ---------------------------------------------------------------------------
inline float gps_distance_to_home() {
    return sqrtf(CurrentNorth * CurrentNorth + CurrentEast * CurrentEast);
}

// ---------------------------------------------------------------------------
// gps_bearing_to_home
//
// Returns the bearing (degrees, 0=North, clockwise) from the current
// position to the home point.
// ---------------------------------------------------------------------------
inline float gps_bearing_to_home() {
    const double DEG_TO_RAD = 0.017453292519943;
    const double RAD_TO_DEG = 57.295779513082;

    double lat1  = GpsLat  * DEG_TO_RAD;
    double lat2  = HomeLat * DEG_TO_RAD;
    double dlon  = (HomeLon - GpsLon) * DEG_TO_RAD;

    double y = sin(dlon) * cos(lat2);
    double x = cos(lat1) * sin(lat2) - sin(lat1) * cos(lat2) * cos(dlon);
    double bearing = atan2(y, x) * RAD_TO_DEG;
    return (float)fmod(bearing + 360.0, 360.0);
}
