# Carbon Aeronautics — Auto-Hover & Auto-Home: Methods Guide

This document describes the mathematical foundations behind the auto-hover
(altitude hold) and auto-home (return-to-home) features added to the Carbon
Aeronautics quadcopter project.

---

## Table of Contents

1. [System Overview](#1-system-overview)
2. [Coordinate Frames](#2-coordinate-frames)
3. [Additional Hardware](#3-additional-hardware)
4. [Altitude Estimation — Complementary Filter + LiDAR Blend](#4-altitude-estimation--complementary-filter)
5. [Altitude Hold — PID Controller](#5-altitude-hold--pid-controller)
6. [GPS Coordinate Mathematics](#6-gps-coordinate-mathematics)
7. [Magnetic Heading Estimation](#7-magnetic-heading-estimation)
8. [Position PID Controllers](#8-position-pid-controllers)
9. [World-to-Body Frame Transformation](#9-world-to-body-frame-transformation)
10. [Flight Mode State Machine](#10-flight-mode-state-machine)
11. [Sensor Update Rates and Loop Integration](#11-sensor-update-rates-and-loop-integration)
12. [PID Tuning Guidelines](#12-pid-tuning-guidelines)

---

## 1. System Overview

The Carbon Aeronautics flight controller runs at **250 Hz** (4 ms loop period)
on a Teensy 4.0. The existing implementation stabilises the drone in **rate
mode**: gyroscope-measured angular rates are compared to pilot-commanded rates,
and a PID controller drives the error toward zero via motor mixing.

The extensions in this project add two autonomous modes on top of that inner
rate loop:

```
┌───────────────────────────────────────────────┐
│  Outer loops (new)                            │
│                                               │
│  ┌─────────────┐     ┌──────────────────────┐ │
│  │ Altitude PID│     │ Position PID (N/E)   │ │
│  │  ↓ throttle │     │  ↓ pitch / roll cmds │ │
│  └─────────────┘     └──────────────────────┘ │
│         ↓                        ↓            │
│  ┌────────────────────────────────────────┐   │
│  │  Inner rate-mode PID  (existing)       │   │
│  │  Roll / Pitch / Yaw rate controllers   │   │
│  └────────────────────────────────────────┘   │
│                     ↓                         │
│            Motor mixing (existing)            │
└───────────────────────────────────────────────┘
```

The outer loops run at a reduced rate (25–50 Hz) to match the slower dynamics
of altitude and horizontal position, while the inner rate loop still executes
at the full 250 Hz.

---

## 2. Coordinate Frames

### Body Frame (B)

Origin at the drone's centre of mass. Axes fixed to the airframe:

- **X** → forward (nose direction)
- **Y** → right
- **Z** → down (NED convention)

Roll is rotation about X, Pitch about Y, Yaw about Z.

### World Frame (W) / NED

North-East-Down frame fixed to Earth:

- **N** → geographic North
- **E** → geographic East
- **D** → downward (altitude decreasing with D increasing)

The GPS and barometer naturally produce measurements in the world frame. The
inner rate PID operates in the body frame. A rotation by the yaw angle ψ
(heading) bridges the two.

---

## 3. Additional Hardware

### 3.1 MS5611 Barometer

| Property | Value |
|----------|-------|
| Interface | I2C, address 0x77 (CSB pin high) or 0x76 |
| Resolution | 24-bit ADC; ≈ 10 cm altitude resolution |
| Update rate | ≈ 10 ms at OSR = 256 |
| Why not BMP280? | BMP280 resolution is ≈ 30 cm, adequate for weather but too coarse for altitude hold |

**Pressure-to-altitude conversion (barometric formula):**

```
h = 44330 × [ 1 − (P / P₀)^(1/5.255) ]   [metres]
```

Where `P₀` is the reference sea-level pressure set at power-on (using the
average of the first 100 readings at the launch site).

### 3.2 u-blox NEO-M8N GPS

| Property | Value |
|----------|-------|
| Interface | UART, 9600 baud (default), upgradeable to 115200 |
| Update rate | Up to 10 Hz with UBX binary protocol; 1 Hz NMEA default |
| Accuracy | 2.5 m CEP horizontal |
| Why not NEO-6M? | M8N has −167 dBm sensitivity, multi-constellation GNSS, faster cold-start |

The module outputs NMEA-0183 sentences. The two sentences used here are:

- `$GPGGA` — position, altitude, fix quality, number of satellites
- `$GPRMC` — position, speed, course over ground

### 3.3 QMC5883L Magnetometer

| Property | Value |
|----------|-------|
| Interface | I2C, address 0x0D |
| Range | ±8 Gauss |
| Why needed? | The GPS course-over-ground only works while moving. A magnetometer provides heading while stationary, required for the world→body rotation during position hold. |

### 3.4 VL53L1X Laser Rangefinder (Time-of-Flight)

| Property | Value |
|----------|-------|
| Interface | I2C, address 0x29 (shared bus — no new pins required) |
| Range | 40 mm – 4 000 mm (long-range mode); 40 mm – 1 300 mm (short-range mode) |
| Accuracy | ±20 mm guaranteed; typically ±5 mm under indoor/outdoor diffuse lighting |
| Beam angle | < 2° (versus 15–30° cone for ultrasonic) |
| Update rate | 30–50 Hz (depending on timing budget) |
| XSHUT pin | Optional GPIO (pin 20) to reset or power-cycle the device |

**Why laser over ultrasonic (HC-SR04)?**

| Property | HC-SR04 Ultrasonic | VL53L1X Laser ToF |
|-----------|-------------------|-------------------|
| Rotor wash immunity | Poor — turbulent air attenuates and scatters the 40 kHz sound wave | Excellent — infrared light is unaffected by airflow |
| Beam angle | 15–30° wide cone — at 1 m the footprint is a 0.25–0.53 m circle | < 2° — footprint at 1 m is a 35 mm spot |
| Blocking risk | `pulseIn()` blocks for up to ~30 ms per reading | Non-blocking: poll `dataReady()` flag; no I2C transaction until ready |
| Interface overhead | Two dedicated digital pins | Joins existing I2C bus; zero extra pins |
| Sunlight sensitivity | None | Reduced signal in direct overhead sunlight; mitigated by downward-facing mount under the frame |

**LiDAR altitude blending** is described in §4.4 below.

---

## 4. Altitude Estimation — Complementary Filter

### 4.1 Why a Complementary Filter?

Two sensors each carry partial information about altitude:

| Sensor | Good at | Bad at |
|--------|---------|--------|
| Barometer | Absolute altitude (low-frequency accurate) | High-frequency noise, vibration |
| Accelerometer (Z-axis) | Short-term vertical motion (high-frequency) | Long-term drift from double-integration |

A **complementary filter** exploits the fact that their error spectra are
complementary: the barometer's noise is high-frequency; the accelerometer's
drift is low-frequency. Together they sum to a flat frequency response.

### 4.2 Derivation

Let:
- `h_b(t)` = barometer altitude
- `a_z(t)` = world-frame vertical acceleration (after removing gravity)
- `h(t)` = fused altitude estimate

In the z-domain (discrete time, period T = 0.004 s):

```
H_baro(z)  = (1−α) · z⁻¹ / (1 − α·z⁻¹)      ← low-pass
H_accel(z) =     α · z⁻¹ / (1 − α·z⁻¹)  · T  ← high-pass integrator
```

The recurrence relation:

```
h[k] = α · (h[k−1] + a_z[k] · T) + (1−α) · h_b[k]
```

Both filters share the same denominator, so they are **complementary**
(sum to 1 across all frequencies), hence no frequency range is double-counted
or ignored.

### 4.3 Choosing α

The filter time constant τ determines the crossover frequency:

```
τ = α · T / (1 − α)
f_c = 1 / (2π · τ)
```

For τ = 0.5 s (crossover at 0.32 Hz) and T = 0.004 s:

```
α = τ / (τ + T) = 0.5 / 0.504 ≈ 0.9921
```

A larger α trusts the accelerometer more (faster transient response, more
noise). A smaller α trusts the barometer more (smoother, slower).

### 4.4 LiDAR Altitude Blending

The VL53L1X provides a direct range measurement to the ground (millimetres).
Because it measures the actual distance to a surface rather than inferring
altitude from pressure, it is more accurate than the barometer at close range
— but it saturates at ~4 m (long-range mode) and is unavailable above that.

**Three-source fusion strategy**

The fusion preserves the complementary filter as the base estimate and then
blends in the LiDAR reading using a **linear weight** that is a function of
the current altitude:

```
lidar_weight = clamp( (LIDAR_BLEND_CEIL − lidar_alt) / LIDAR_BLEND_CEIL, 0, 1 )

AltitudeEstimate = lidar_weight × lidar_alt + (1 − lidar_weight) × baro_fused
```

Where `LIDAR_BLEND_CEIL = 3.5 m`.  Effect by altitude:

| Altitude | LiDAR weight | Source |
|----------|-------------|--------|
| ≥ 3.5 m  | 0 %  | 100% baro+accel |
| 2.0 m    | 43 % | mixed |
| 0.5 m    | 86 % | mostly LiDAR |
| 0.0 m    | 100 %| 100% LiDAR |

**Why not replace the complementary filter entirely with LiDAR?**

The LiDAR only reads up to 4 m; above that the drone has no direct range
measurement. The complementary filter provides altitude estimates at all
heights. The LiDAR blend augments the base estimate near the ground where
precision matters most (landing, very-low hover).

**LiDAR validity check**

A reading is marked invalid and ignored when:

- `range_status ≠ 0` — sensor-reported error (signal failure, wraparound, etc.)
- `range_mm < 40` — too close; below the sensor's minimum range
- `range_mm > 3900` — at or beyond the reliable measurement ceiling

**Dynamic range-mode switching**

The VL53L1X hardware offers two modes:
- **Long-range (≤ 4 m)**: 33 ms timing budget, ~±5 mm typical noise
- **Short-range (≤ 1.3 m)**: 20 ms timing budget, ~±1 mm typical noise

The driver switches to short-range mode when `AltitudeEstimate < 1.5 m`
(with 0.3 m hysteresis), giving near-millimetre precision on the final
landing approach.

### 4.5 World-Frame Vertical Acceleration

The MPU-6050 accelerometer measures acceleration in the body frame. When the
drone is level, the Z-axis reads +1 g downward (NED: positive down).

To obtain true vertical (world-frame upward) acceleration:

```
a_z_world = −( AccZ · cos(pitch) · cos(roll)
             − AccX · sin(pitch)
             + AccY · cos(pitch) · sin(roll) ) · g  +  g
```

Simplified for small angles (hover conditions):

```
a_z_world ≈ (AccZ · cos(pitch) · cos(roll) − 1) · 9.81   [m/s²]
```

The `−1` removes the 1 g gravitational component. The result is the net
upward acceleration of the airframe.

### 4.6 Implementation

```cpp
// Called every 4 ms — baro + accel complementary filter with LiDAR blend
void altitude_complementary_filter(float baro_alt, float accelZ_world,
                                    uint16_t lidar_mm, uint8_t lidar_status) {
    const float alpha = 0.9921f;
    const float dt    = 0.004f;

    // Step 1: complementary filter
    float baro_fused = alpha * (AltitudeEstimate + accelZ_world * dt)
                     + (1.0f - alpha) * baro_alt;

    // Step 2: blend in LiDAR if valid
    bool valid = (lidar_status == 0) && (lidar_mm >= 40) && (lidar_mm <= 3900);
    if (valid) {
        float lidar_alt    = lidar_mm * 0.001f;
        float lidar_weight = constrain(1.0f - lidar_alt / 3.5f, 0.0f, 1.0f);
        AltitudeEstimate   = lidar_weight * lidar_alt
                           + (1.0f - lidar_weight) * baro_fused;
    } else {
        AltitudeEstimate = baro_fused;
    }
}
```

---

## 5. Altitude Hold — PID Controller

### 5.1 Controller Structure

The altitude PID is an **outer loop** that outputs a throttle command. It
replaces the pilot's raw throttle input (`ReceiverValue[2]`) when hover mode
is active.

```
Error_alt = TargetAltitude − CurrentAltitude          [m]

P_alt = Kp_alt × Error_alt
I_alt = I_alt_prev + Ki_alt × (Error_alt + Error_alt_prev) × dt / 2
D_alt = Kd_alt × (Error_alt − Error_alt_prev) / dt

Throttle_adjust = P_alt + I_alt + D_alt
InputThrottle   = HoverThrottle_base + Throttle_adjust
```

The **trapezoidal (bilinear) integration** for the I-term is the same pattern
used in the existing rate PIDs — it reduces integrator error at low sample
rates.

### 5.2 Hover Throttle Feedforward

`HoverThrottle_base` is captured at the moment the hover switch is toggled:

```cpp
if (hover_just_activated) {
    HoverThrottle_base = ReceiverValue[2];
    TargetAltitude     = AltitudeEstimate;
}
```

This provides an immediate feedforward term that equals the throttle needed to
maintain altitude at the current weight and battery charge, so the I-term does
not need to wind up from zero.

### 5.3 Pilot Altitude Trim

When the pilot moves the throttle stick away from centre (1500 µs) by more
than a dead-band of 50 µs, the target altitude is adjusted at a rate
proportional to the deflection:

```
TargetAltitude += (ReceiverValue[2] − 1500) × CLIMB_RATE_SCALE × dt
CLIMB_RATE_SCALE = 0.003   → maps ±500 µs to ±1.5 m/s climb rate
```

### 5.4 Anti-Windup

Integrator windup occurs when the throttle output is saturated (motors at min
or max) but the I-term continues to accumulate. Standard **clamping anti-
windup**:

```cpp
// Clamp I-term to ±200 (same strategy as rate PIDs)
if (I_alt > 200.0f)  I_alt = 200.0f;
if (I_alt < -200.0f) I_alt = -200.0f;

// Clamp total output
InputThrottle = constrain(InputThrottle, 1100, 1900);
```

### 5.5 Recommended Starting Gains

| Gain | Value | Rationale |
|------|-------|-----------|
| Kp_alt | 1.5 | 1 m error → 1.5 throttle units |
| Ki_alt | 0.2 | Slow integrator to correct steady-state offset |
| Kd_alt | 5.0 | Damps oscillations from barometer lag |

---

## 6. GPS Coordinate Mathematics

### 6.1 Flat-Earth Approximation

For distances under 10 km, the Earth's surface can be treated as locally flat.
Given two GPS fixes (lat₁, lon₁) and (lat₂, lon₂) in decimal degrees:

```
dNorth = (lat₂ − lat₁) × DEG_TO_RAD × R_earth
dEast  = (lon₂ − lon₁) × DEG_TO_RAD × R_earth × cos(lat₁ × DEG_TO_RAD)
```

Where R_earth = 6 371 000 m.

The cosine correction on `dEast` accounts for meridian convergence:
longitude degrees become shorter in linear distance as latitude increases.

**Error vs Haversine:** < 0.1 % for distances under 5 km, well within GPS
accuracy. This form avoids trigonometric computation inside the tight loop.

### 6.2 Haversine Formula (reference)

For completeness, the exact spherical distance:

```
a = sin²(Δlat/2) + cos(lat₁) × cos(lat₂) × sin²(Δlon/2)
c = 2 × atan2(√a, √(1−a))
d = R × c
```

### 6.3 Bearing from Current Position to Home

```
Δlon  = lon_home − lon_current          [radians]
y     = sin(Δlon) × cos(lat_home)
x     = cos(lat_current) × sin(lat_home)
      − sin(lat_current) × cos(lat_home) × cos(Δlon)
bearing = atan2(y, x)                   [radians, −π to +π]
bearing = fmod(bearing × RAD_TO_DEG + 360, 360)   [degrees, 0–360]
```

This is the **initial bearing** (great-circle direction) from the drone to the
home point — valid for distances under a few km.

### 6.4 Home Point Registration

The home point is saved when all of the following are true:
1. GPS fix quality ≥ 3D fix (GGA field 6 ≥ 1 and field 7 ≥ 4 satellites)
2. HDOP ≤ 2.5
3. The drone has been stationary (speed < 0.5 m/s) for ≥ 3 seconds
4. Motors are armed

Once saved, the home coordinates are locked for the duration of the flight.

---

## 7. Magnetic Heading Estimation

### 7.1 Raw Heading (level drone)

From the QMC5883L axes Mx, My (with Z pointing down, body frame):

```
ψ_raw = atan2(−My, Mx)    [radians, 0 = North, clockwise positive]
```

**Note on sign convention:** QMC5883L Y-axis positive = West in typical
PCB orientation. The sign of My must be negated to get East-positive.

### 7.2 Hard-Iron Correction

Fixed magnetic biases from the PCB (DC offset):

```
Mx_cal = Mx − offset_x
My_cal = My − offset_y
```

Offsets are calibrated by rotating the drone slowly through 360° on a flat
surface and recording:

```
offset_x = (Mx_max + Mx_min) / 2
offset_y = (My_max + My_min) / 2
```

### 7.3 Tilt Compensation

When the drone pitches or rolls, the magnetometer no longer lies in the
horizontal plane. The measured field must be projected back onto the
horizontal plane using roll (φ) and pitch (θ) from the IMU:

```
Mx_comp = Mx_cal × cos(θ)
        + My_cal × sin(φ) × sin(θ)
        + Mz_cal × cos(φ) × sin(θ)

My_comp = My_cal × cos(φ)
        − Mz_cal × sin(φ)

ψ = atan2(−My_comp, Mx_comp)
```

For small angles (|φ|, |θ| < 15°) the simplified form:

```
Mx_comp ≈ Mx_cal + Mz_cal × sin(θ)
My_comp ≈ My_cal − Mz_cal × sin(φ)
```

introduces < 1° heading error.

---

## 8. Position PID Controllers

### 8.1 Error in World Frame

The drone must move from its current GPS-derived position to the home
position. The error is expressed in the world (NED) frame:

```
ErrorNorth = HomeNorth − CurrentNorth    [m]
ErrorEast  = HomeEast  − CurrentEast    [m]
```

Where HomeNorth/East and CurrentNorth/East are flat-earth offsets from an
arbitrary origin (e.g. the home point itself, making HomeNorth = HomeEast = 0).

### 8.2 PID Structure

Two independent PIDs — one per axis:

```
CmdNorth = Kp_pos × ErrorNorth
         + Ki_pos × integral(ErrorNorth, dt)
         + Kd_pos × d(ErrorNorth)/dt

CmdEast  = Kp_pos × ErrorEast
         + Ki_pos × integral(ErrorEast, dt)
         + Kd_pos × d(ErrorEast)/dt
```

Output units: desired horizontal acceleration (m/s²), which maps linearly to
tilt angle in the linear regime.

**Velocity derivative:** Rather than differentiating the position error
(which amplifies GPS noise), use GPS ground speed components when available:

```
D_north = −Kd_pos × VelocityNorth    [GPS speed projected North]
D_east  = −Kd_pos × VelocityEast
```

### 8.3 Output Saturation

Limit the commanded tilt to avoid aggressive manoeuvres:

```
CmdNorth = constrain(CmdNorth, −MAX_TILT, +MAX_TILT)
CmdEast  = constrain(CmdEast,  −MAX_TILT, +MAX_TILT)
MAX_TILT = 10.0f    [degrees equivalent]
```

---

## 9. World-to-Body Frame Transformation

### 9.1 Why Transformation is Needed

The position PID produces desired accelerations in the world (North/East)
frame. The inner rate PID accepts desired angular rates in the body (forward/
right) frame. These two frames are related by the drone's yaw angle ψ.

### 9.2 Rotation Matrix

A pure yaw rotation (about the Down/Z axis, positive clockwise):

```
R_ψ = [ cos(ψ)   sin(ψ) ]
      [−sin(ψ)   cos(ψ) ]
```

Applying this to the world-frame commands:

```
DesiredPitch_body =  CmdNorth × cos(ψ) + CmdEast × sin(ψ)
DesiredRoll_body  = −CmdNorth × sin(ψ) + CmdEast × cos(ψ)
```

**Intuition:** If the drone is facing North (ψ = 0°), pitching forward
(positive Pitch in body frame) moves the drone North — no transformation
needed. If the drone is facing East (ψ = 90°), pitching forward moves the
drone East, which means `DesiredPitch_body = CmdEast`.

### 9.3 Mapping to Rate Commands

The body-frame tilt commands are scaled to desired angular rates (deg/s) for
input to the existing rate PIDs:

```
DesiredRatePitch = DesiredPitch_body × POSITION_TO_RATE_SCALE
DesiredRateRoll  = DesiredRoll_body  × POSITION_TO_RATE_SCALE
POSITION_TO_RATE_SCALE = 10.0f   [deg/s per degree of tilt command]
```

This scaling means a 1° commanded tilt requests 10 deg/s rotation rate —
gentle but responsive.

---

## 10. Flight Mode State Machine

### 10.1 States

| State | Description |
|-------|-------------|
| `MANUAL` | Full pilot RC control. Existing rate-mode behaviour. |
| `HOVER` | Altitude hold. Pilot still controls roll, pitch, yaw. |
| `RTH_CLIMB` | Ascending to safe RTH altitude (default 10 m AGL). |
| `RTH_NAVIGATE` | Flying toward home GPS position at target altitude. |
| `RTH_DESCEND` | Above home point; controlled vertical descent. |
| `RTH_LAND` | Final landing: slow descent until ground contact. |
| `DISARMED` | Motors stopped. Safety state after landing or startup. |

### 10.2 Transition Diagram

```
              AUX1 HIGH              AUX2 HIGH (+ GPS ok)
  MANUAL ───────────────► HOVER ─────────────────────► RTH_CLIMB
    ▲                        ▲                              │
    │   AUX1 LOW             │   GPS lost → fallback        │ alt ≥ 10 m
    ◄────────────────────────┘                         RTH_NAVIGATE
                                                            │
                    AUX2 LOW (any RTH state)          dist < 1.5 m
                    ────────────────────────►        RTH_DESCEND
                                                            │ alt ≤ 1 m
                                                       RTH_LAND
                                                            │ on ground
                                                        DISARMED
```

### 10.3 Guard Conditions

Before entering any RTH state:

1. GPS fix quality must be ≥ 3D (checked continuously)
2. Minimum 4 satellites in view
3. Home point must have been previously saved
4. Distance to home must be < 500 m (geofence)

If the GPS fix is lost during `RTH_NAVIGATE`, the state transitions to `HOVER`
(maintain altitude, stop horizontal navigation) and an LED warning activates.

### 10.4 Landing Detection

Ground contact is detected when:

```
|AltitudeEstimate − GroundAltitude| < 0.15 m  (for 2 seconds)
AND
|AccelZ_world| < 0.3 m/s²          (drone not accelerating vertically)
```

After ground contact, throttle is cut to idle for 1 second then disarmed.

---

## 11. Sensor Update Rates and Loop Integration

The main loop runs at 250 Hz (4 ms). Different sensors update at different
rates. All sensor reads are **non-blocking** (data is copied from hardware
buffers; the loop never waits).

| Sensor | Rate | Method | Loop Action |
|--------|------|--------|-------------|
| MPU-6050 gyro/accel | 250 Hz | I2C burst read | Every loop |
| MS5611 barometer | 100 Hz | I2C command/read cycle | Every 2nd loop (10 ms) |
| QMC5883L magnetometer | 100 Hz | I2C burst read | Every 10th loop (40 ms) |
| GPS NMEA | 1–10 Hz | UART non-blocking drain | Buffer drained every loop |
| Altitude filter | 250 Hz | Software | Every loop |
| Altitude PID | 50 Hz | Software | Every 5th loop (20 ms) |
| Position PID | 10 Hz | Software | Every 25th loop (100 ms, GPS rate) |

### GPS Non-Blocking Pattern

```cpp
// Drain UART buffer each loop iteration without blocking:
void gps_update_nonblocking() {
    while (GPS_SERIAL.available()) {
        char c = GPS_SERIAL.read();
        gps.encode(c);          // TinyGPSPlus state machine
    }
}
```

New position data becomes available whenever `gps.location.isUpdated()`
returns true — typically once per second (1 Hz default NMEA rate) or up to
10 times per second if the GPS is configured for 10 Hz output.

---

## 12. PID Tuning Guidelines

### Inner Rate Loop (existing — do not change for RTH testing)

| Axis | Kp | Ki | Kd |
|------|----|----|-----|
| Roll | 0.6 | 3.5 | 0.03 |
| Pitch | 0.6 | 3.5 | 0.03 |
| Yaw | 2.0 | 12.0 | 0.0 |

### Outer Altitude Loop

Start conservative. Test hover in a controlled environment.

| Gain | Start | Increase if | Decrease if |
|------|-------|------------|-------------|
| Kp_alt | 1.5 | Slow response to altitude changes | Oscillation |
| Ki_alt | 0.2 | Steady-state altitude error | Low-frequency oscillation |
| Kd_alt | 5.0 | Overshoots on step input | High-frequency buzz |

### Outer Position Loop

| Gain | Start | Increase if | Decrease if |
|------|-------|------------|-------------|
| Kp_pos | 0.4 | Drifts past home point | Oscillates around home |
| Ki_pos | 0.01 | Steady-state wind drift | Low-frequency circles |
| Kd_pos | 0.8 | Approaches home too fast | Doesn't slow down near home |

### General Tuning Order

1. Tune altitude hold (HOVER mode) first — no GPS needed.
2. Tune position hold indoors (low wind) before attempting RTH outdoors.
3. Tune RTH_NAVIGATE in calm conditions, 20 m from home, at 5 m altitude.
4. Only after stable navigation, test full RTH with climb/descend/land.

---

*End of Methods Guide*
