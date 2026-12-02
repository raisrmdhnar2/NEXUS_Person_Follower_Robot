#include "main.h"

// Inisialisasi Device Object
Adafruit_NeoPixel pixels(NUMPIXELS, WS2812PIN, NEO_GRB + NEO_KHZ800);

// Global Control State
RobotState current_state = STATE_INIT;
DistanceZone current_dist_zone = ZONE_JALAN;
bool is_target_active = false;
float target_dx = 0.0f;
float target_dist_cm = DIST_SETPOINT_CM; // Default awal 100 cm
bool us_sensor_fault = false;
unsigned long last_serial_rx_ms = 0;

// PID Objects
PIDDefaultdata Forward_PID;
PIDDefaultdata Rotation_PID;

// Loop Timing & Diagnostics
static unsigned long last_loop_time_ms = 0;
static unsigned long last_telemetry_ms = 0;

// Evaluasi FSM Histeresis Jarak 1-Arah: JALAN -> STOP -> SIAGA -> JALAN
static void updateDistanceZoneFSM(float jarak_cm) {
    switch (current_dist_zone) {
        case ZONE_JALAN:
            // Dari JALAN hanya boleh turun ke STOP (TIDAK BOLEH masuk SIAGA saat mendekat)
            if (jarak_cm <= DIST_STOP_CM) {
                current_dist_zone = ZONE_STOP;
            }
            break;

        case ZONE_STOP:
            // Dari STOP, jika menjauh ke 50 - 65 cm baru boleh masuk SIAGA
            if (jarak_cm > DIST_JALAN_CM) {
                current_dist_zone = ZONE_JALAN;
            } else if (jarak_cm > DIST_STOP_CM && jarak_cm <= DIST_JALAN_CM) {
                current_dist_zone = ZONE_SIAGA;
            }
            break;

        case ZONE_SIAGA:
            // Dari SIAGA: jika mendekat <= 50 cm -> STOP, jika menjauh > 65 cm -> JALAN
            if (jarak_cm <= DIST_STOP_CM) {
                current_dist_zone = ZONE_STOP;
            } else if (jarak_cm > DIST_JALAN_CM) {
                current_dist_zone = ZONE_JALAN;
            }
            break;
    }
}

void setup() {
    Serial.begin(115200);
    delay(200);

    Serial.println("\n=======================================================");
    Serial.println("  NEXUS PERSON FOLLOWER - ESP32 FIRMWARE v2.1 (HC-SR04)");
    Serial.println("=======================================================");

    // Inisialisasi LED RGB Indikator
    pixels.begin();
    pixels.clear();
    setStatusLED(255, 100, 0); // Orange saat inisialisasi boot
    pixels.show();

    // Inisialisasi Hardware Motor (GPIO 1, 4, 5, 6)
    MotorInit();

    // Inisialisasi Sensor Ultrasonik HC-SR04 (GPIO 11 TRIG, GPIO 10 ECHO)
    UltrasonicInit();

    // Inisialisasi Kontroler PID Dual-Loop
    PIDInitialize();

    last_serial_rx_ms = millis();
    last_loop_time_ms = millis();
    current_state = STATE_STANDBY;
    current_dist_zone = ZONE_JALAN;

    Serial.println("[ESP32] Inisialisasi selesai. Siap menerima data Serial dari Raspberry Pi.");
}

void loop() {
    unsigned long now_ms = millis();
    float dt_sec = (now_ms - last_loop_time_ms) / 1000.0f;
    if (dt_sec <= 0.001f) return; // Rate limiter
    last_loop_time_ms = now_ms;

    // -------------------------------------------------------------------------
    // 1. Baca Komunikasi Serial UART dari Raspberry Pi
    // -------------------------------------------------------------------------
    SerialInputHandler();

    // -------------------------------------------------------------------------
    // 2. Baca Sensor Ultrasonik HC-SR04 & Evaluasi FSM Histeresis Jarak
    // -------------------------------------------------------------------------
    float measured_dist = 0.0f;
    if (UltrasonicRead(measured_dist)) {
        target_dist_cm = measured_dist;
        updateDistanceZoneFSM(target_dist_cm);
    }

    // -------------------------------------------------------------------------
    // 3. Evaluasi State Machine (FSM) Utama
    // -------------------------------------------------------------------------
    bool serial_timed_out = (now_ms - last_serial_rx_ms) > SERIAL_TIMEOUT_MS;

    if (serial_timed_out) {
        // Failsafe: Kabel USB terlepas atau Raspberry Pi hang -> Soft Stop
        current_state = STATE_LOST_SIGNAL;
    }
    else if (!is_target_active) {
        // Raspberry Pi mengirim 'X' (Robot Standby / Off / Greeting) -> Soft Stop
        current_state = STATE_STANDBY;
    }
    else if (us_sensor_fault) {
        // Failsafe: Kabel Echo putus / sensor mati (>1.5s tanpa pantulan saat aktif) -> Soft Stop
        current_state = STATE_ERROR;
    }
    else if (current_dist_zone == ZONE_STOP) {
        // Jarak <= 50 cm -> STOP (Berhenti Bertahap)
        current_state = STATE_EMERGENCY_BRAKE;
    }
    else if (current_dist_zone == ZONE_SIAGA) {
        // Jarak 50 - 65 cm (setelah STOP) -> SIAGA (Tetap diam hingga > 65 cm)
        current_state = STATE_SIAGA;
    }
    else {
        // Jarak aman (ZONE_JALAN) -> Ikuti orientasi kamera
        current_state = STATE_FOLLOWING;
    }

    // -------------------------------------------------------------------------
    // 4. Eksekusi Kontrol Motor dengan Soft Start & Soft Stop (Ramping)
    // -------------------------------------------------------------------------
    int target_left_pwm = 0;
    int target_right_pwm = 0;

    if (current_state == STATE_FOLLOWING) {
        // KONDISI 1: -0.15 <= dx <= 0.15 -> Maju Lurus dengan Kecepatan Seimbang
        if (target_dx >= -X_MIN_LIMIT && target_dx <= X_MIN_LIMIT) {
            Rotation_PID.integral = 0.0f; // Reset akumulasi integral saat di tengah
            target_left_pwm = PWM_CRUISE;
            target_right_pwm = PWM_CRUISE;
        }
        // KONDISI 2: dx > 0.15 -> Belok (Dibalik sesuai sudut pandang kamera terbalik)
        else if (target_dx > X_MIN_LIMIT) {
            float rot_correction = ComputePID(&Rotation_PID, target_dx, dt_sec);
            int rot_pwm = constrain((int)(PWM_MIN_TURN + rot_correction), PWM_MIN_TURN, PWM_MAX_VAL);

            target_left_pwm = -rot_pwm;  // Kiri Mundur
            target_right_pwm = +rot_pwm; // Kanan Maju
        }
        // KONDISI 3: dx < -0.15 -> Belok (Dibalik sesuai sudut pandang kamera terbalik)
        else {
            float rot_correction = ComputePID(&Rotation_PID, abs(target_dx), dt_sec);
            int rot_pwm = constrain((int)(PWM_MIN_TURN + rot_correction), PWM_MIN_TURN, PWM_MAX_VAL);

            target_left_pwm = +rot_pwm;  // Kiri Maju
            target_right_pwm = -rot_pwm; // Kanan Mundur
        }
    }
    else {
        // Pada STANDBY, SIAGA, EMERGENCY_BRAKE, atau LOST_SIGNAL: target = 0 (Soft Stop)
        Rotation_PID.integral = 0.0f;
        target_left_pwm = 0;
        target_right_pwm = 0;
    }

    // Terapkan perubahan kecepatan secara bertahap (Soft Start & Soft Stop)
    updateMotorRamp(target_left_pwm, target_right_pwm);

    // -------------------------------------------------------------------------
    // 5. Perbarui Warna LED WS2812 Berdasarkan State
    // -------------------------------------------------------------------------
    updateLEDByState();

    // -------------------------------------------------------------------------
    // 6. Telemetri Diagnostik Serial (Tiap 150 ms)
    // -------------------------------------------------------------------------
    if (now_ms - last_telemetry_ms >= 150) {
        last_telemetry_ms = now_ms;
        const char *state_names[] = {
            "INIT", "STANDBY", "FOLLOWING", "SIAGA", "STOP", "LOST_SIG", "ERROR"
        };
        const char *zone_names[] = {"JALAN", "STOP", "SIAGA"};
        const char *action_str = state_names[current_state];
        if (current_state == STATE_FOLLOWING) {
            if (target_dx > X_MIN_LIMIT) action_str = "TURN_RIGHT";
            else if (target_dx < -X_MIN_LIMIT) action_str = "TURN_LEFT";
            else action_str = "FORWARD";
        }
        Serial.printf("[ESP32] State: %-9s | Zone: %-5s | Action: %-10s | US: %5.1f cm | dx: %+5.2f | Target: %s\n",
            state_names[current_state],
            zone_names[current_dist_zone],
            action_str,
            target_dist_cm,
            target_dx,
            is_target_active ? "ON " : "OFF"
        );
    }

    delay(5); // Yield untuk background housekeeping FreeRTOS
}
