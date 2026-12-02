#pragma once

#include <Arduino.h>
#include "Adafruit_NeoPixel.h"
#include "logging.h"

// =============================================================================
// 1. PINOUT PCB FISIK (Fixed PCB Layout - SESUAI PCB JALUR TEMBAGA)
// =============================================================================
#define ECHO_PIN 11             // Sensor Ultrasonik ECHO (Pin IRQ pada PCB)
#define TRIG_PIN 10             // Sensor Ultrasonik TRIG (Pin XSHUT pada PCB)

#define LEFTMOTORRELAYPIN 1     // Motor Kiri Direction / Relay
#define LEFTMOTORPWMPIN 5       // Motor Kiri PWM (LEDC Channel 0)
#define LEFT_MOTOR_CHAN 0

#define RIGHTMOTORRELAYPIN 4    // Motor Kanan Direction / Relay
#define RIGHTMOTORPWMPIN 6      // Motor Kanan PWM (LEDC Channel 1)
#define RIGHT_MOTOR_CHAN 1

#define WS2812PIN 48            // Built-in NeoPixel RGB ESP32-S3
#define NUMPIXELS 1

// =============================================================================
// 2. PARAMETER KENDALI, RAMPING & THRESHOLD KEAMANAN
// =============================================================================
#define PWM_FREQ 1000           // 1 kHz PWM frequency untuk BTS7960 / PG36
#define PWM_RES 10              // 10-bit resolution (0 - 1023)
#define PWM_MAX_VAL 650         // Batas maksimum PWM aman (~65% dari 1023)
#define PWM_DEADBAND 45         // Kompensasi zona gesek awal gearbox PG36

#define PWM_CRUISE 450          // Kecepatan motor maju lurus (-0.15 <= dx <= 0.15)
#define PWM_MIN_TURN 380        // Daya motor minimal saat berputar di tempat (|dx| > 0.15)

// Soft Start & Soft Stop (Velocity Ramping Non-Blocking)
#define RAMP_INTERVAL_MS 15     // Interval pembaruan kecepatan bertahap (ms)
#define RAMP_UP_STEP 15         // Kenaikan PWM per interval saat mulai jalan (~0.45s ke 450)
#define RAMP_DOWN_STEP 25       // Penurunan PWM per interval saat berhenti (~0.27s ke 0)

// Threshold Jarak HC-SR04 (dalam centimeter) & FSM Histeresis
#define DIST_SETPOINT_CM 100.0f // Jarak awal default
#define DIST_STOP_CM 50.0f      // Batas masuk kondisi STOP (<= 50 cm)
#define DIST_JALAN_CM 65.0f     // Batas kembali ke kondisi JALAN (> 65 cm)
#define US_READ_INTERVAL_MS 60  // Interval baca ultrasonik (hindari tabrakan echo)
#define US_DISCONNECT_TIMEOUT_COUNT 25 // 25x timeout berturut (~1.5s) -> kabel Echo putus
#define X_MIN_LIMIT 0.15f       // Deadzone belokan dx (+- 0.15 dari kamera)

#define SERIAL_TIMEOUT_MS 500   // Failsafe watchdog timeout serial (500 ms)

// =============================================================================
// 3. FINITE STATE MACHINE (FSM) ENUM
// =============================================================================
enum DistanceZone {
    ZONE_JALAN,
    ZONE_STOP,
    ZONE_SIAGA
};

enum RobotState {
    STATE_INIT,
    STATE_STANDBY,
    STATE_FOLLOWING,
    STATE_SIAGA,
    STATE_EMERGENCY_BRAKE,
    STATE_LOST_SIGNAL,
    STATE_ERROR
};

// =============================================================================
// 4. STRUKTUR DATA PID
// =============================================================================
struct PIDDefaultdata {
    float Kp, Ki, Kd;
    float setpoint;
    float current_val;
    float last_error;
    float integral;
    float integral_max;
    unsigned long last_time;
};

// Variabel Global
extern RobotState current_state;
extern DistanceZone current_dist_zone;
extern bool is_target_active;
extern float target_dx;
extern float target_dist_cm;
extern bool us_sensor_fault;
extern unsigned long last_serial_rx_ms;

extern Adafruit_NeoPixel pixels;
extern PIDDefaultdata Forward_PID;
extern PIDDefaultdata Rotation_PID;

// =============================================================================
// 5. DEKLARASI FUNGSI MODULAR
// =============================================================================
// Sensor Ultrasonik & Serial/PID (CoreZero.cpp)
void UltrasonicInit();
bool UltrasonicRead(float &distance_cm);
void SerialInputHandler();
void PIDInitialize();
float ComputePID(PIDDefaultdata *pid, float error, float dt_sec);

// Motor & Actuator Functions (CoreOne.cpp)
void MotorInit();
void setMotorOutputs(int left_pwm, int right_pwm);
void updateMotorRamp(int target_left_pwm, int target_right_pwm);
void emergencyStop();

// Visual LED & Feedback (logging.cpp)
void setStatusLED(uint8_t r, uint8_t g, uint8_t b);
void updateLEDByState();
