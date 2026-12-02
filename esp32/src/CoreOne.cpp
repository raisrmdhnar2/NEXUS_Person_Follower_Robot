#include "main.h"

// =============================================================================
// KENDALI MOTOR PADA PIN PCB FISIK (DIR: 1, 4 | PWM: 5, 6)
// =============================================================================

void MotorInit() {
    Serial.println("[Motor] Menginisialisasi Pin Motor pada PCB...");

    // 1. Inisialisasi Pin Direction / Relay
    pinMode(LEFTMOTORRELAYPIN, OUTPUT);
    pinMode(RIGHTMOTORRELAYPIN, OUTPUT);
    digitalWrite(LEFTMOTORRELAYPIN, LOW);
    digitalWrite(RIGHTMOTORRELAYPIN, LOW);

    // 2. Inisialisasi Hardware PWM (LEDC) ESP32-S3
    pinMode(LEFTMOTORPWMPIN, OUTPUT);
    pinMode(RIGHTMOTORPWMPIN, OUTPUT);

    ledcSetup(LEFT_MOTOR_CHAN, PWM_FREQ, PWM_RES);
    ledcSetup(RIGHT_MOTOR_CHAN, PWM_FREQ, PWM_RES);

    ledcAttachPin(LEFTMOTORPWMPIN, LEFT_MOTOR_CHAN);
    ledcAttachPin(RIGHTMOTORPWMPIN, RIGHT_MOTOR_CHAN);

    // Pastikan motor berhenti saat boot
    ledcWrite(LEFT_MOTOR_CHAN, 0);
    ledcWrite(RIGHT_MOTOR_CHAN, 0);

    Serial.println("[Motor] ✅ Driver Motor Siap (PWM Frequency: 1000Hz, Res: 10-bit).");
}

void setMotorOutputs(int left_pwm, int right_pwm) {
    // 1. Batasi ke kecepatan maksimum aman
    left_pwm = constrain(left_pwm, -PWM_MAX_VAL, PWM_MAX_VAL);
    right_pwm = constrain(right_pwm, -PWM_MAX_VAL, PWM_MAX_VAL);

    // 2. Kompensasi Zona Gesek Awal (Deadband Compensation) Gearbox PG36
    if (left_pwm > 0 && left_pwm < PWM_DEADBAND) left_pwm = PWM_DEADBAND;
    else if (left_pwm < 0 && left_pwm > -PWM_DEADBAND) left_pwm = -PWM_DEADBAND;

    if (right_pwm > 0 && right_pwm < PWM_DEADBAND) right_pwm = PWM_DEADBAND;
    else if (right_pwm < 0 && right_pwm > -PWM_DEADBAND) right_pwm = -PWM_DEADBAND;

    // 3. Kendali Motor Kiri (DIR: GPIO 1, PWM: GPIO 5)
    // Sesuai karakteristik fisik hardware: HIGH = Maju, LOW = Mundur
    if (left_pwm >= 0) {
        digitalWrite(LEFTMOTORRELAYPIN, HIGH); // Maju ke depan
        ledcWrite(LEFT_MOTOR_CHAN, left_pwm);
    } else {
        digitalWrite(LEFTMOTORRELAYPIN, LOW);  // Mundur ke belakang
        ledcWrite(LEFT_MOTOR_CHAN, abs(left_pwm));
    }

    // 4. Kendali Motor Kanan (DIR: GPIO 4, PWM: GPIO 6)
    // Sesuai karakteristik fisik hardware: HIGH = Maju, LOW = Mundur
    if (right_pwm >= 0) {
        digitalWrite(RIGHTMOTORRELAYPIN, HIGH); // Maju ke depan
        ledcWrite(RIGHT_MOTOR_CHAN, right_pwm);
    } else {
        digitalWrite(RIGHTMOTORRELAYPIN, LOW);  // Mundur ke belakang
        ledcWrite(RIGHT_MOTOR_CHAN, abs(right_pwm));
    }
}

// =============================================================================
// SOFT START & SOFT STOP (VELOCITY RAMPING NON-BLOCKING)
// =============================================================================
static int current_left_pwm = 0;
static int current_right_pwm = 0;
static unsigned long last_ramp_ms = 0;

static int stepRampValue(int current, int target) {
    if (current == target) return current;

    // Pilih laju perubahan: lebih halus saat akselerasi, responsif halus saat deselerasi
    bool is_decelerating = (target == 0) ||
                           ((current > 0 && target < current) && target >= 0) ||
                           ((current < 0 && target > current) && target <= 0);
    int step = is_decelerating ? RAMP_DOWN_STEP : RAMP_UP_STEP;

    if (current < target) {
        current += step;
        if (current > target) current = target;
        // Lewati zona mati (deadband) saat mulai bergerak dari 0 ke arah positif
        if (current > 0 && current < PWM_DEADBAND && target >= PWM_DEADBAND) {
            current = PWM_DEADBAND;
        }
        // Saat melambat dari negatif menuju 0, langsung berhenti bersih di bawah deadband
        if (target == 0 && current > -PWM_DEADBAND && current < 0) {
            current = 0;
        }
    } else {
        current -= step;
        if (current < target) current = target;
        // Lewati zona mati (deadband) saat mulai bergerak dari 0 ke arah negatif
        if (current < 0 && current > -PWM_DEADBAND && target <= -PWM_DEADBAND) {
            current = -PWM_DEADBAND;
        }
        // Saat melambat dari positif menuju 0, langsung berhenti bersih di bawah deadband
        if (target == 0 && current < PWM_DEADBAND && current > 0) {
            current = 0;
        }
    }
    return current;
}

void updateMotorRamp(int target_left_pwm, int target_right_pwm) {
    target_left_pwm = constrain(target_left_pwm, -PWM_MAX_VAL, PWM_MAX_VAL);
    target_right_pwm = constrain(target_right_pwm, -PWM_MAX_VAL, PWM_MAX_VAL);

    unsigned long now = millis();
    if (now - last_ramp_ms >= RAMP_INTERVAL_MS) {
        last_ramp_ms = now;
        current_left_pwm = stepRampValue(current_left_pwm, target_left_pwm);
        current_right_pwm = stepRampValue(current_right_pwm, target_right_pwm);
        setMotorOutputs(current_left_pwm, current_right_pwm);
    }
}

void emergencyStop() {
    current_left_pwm = 0;
    current_right_pwm = 0;
    ledcWrite(LEFT_MOTOR_CHAN, 0);
    ledcWrite(RIGHT_MOTOR_CHAN, 0);
}
