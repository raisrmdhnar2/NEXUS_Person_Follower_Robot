#include "main.h"

// =============================================================================
// INISIALISASI & PEMBACAAN SENSOR ULTRASONIK HC-SR04 / HC-SR04P
// Pinout PCB Fisik: TRIG = GPIO 11 (XSHUT), ECHO = GPIO 10 (IRQ)
// =============================================================================

static float us_samples[3] = {100.0f, 100.0f, 100.0f};
static uint8_t us_sample_idx = 0;
static unsigned long last_us_read_ms = 0;
static uint16_t us_timeout_count = 0;

static float medianOfThree(float a, float b, float c) {
    if ((a >= b && a <= c) || (a <= b && a >= c)) return a;
    if ((b >= a && b <= c) || (b <= a && b >= c)) return b;
    return c;
}

void UltrasonicInit() {
    pinMode(TRIG_PIN, OUTPUT);
    pinMode(ECHO_PIN, INPUT_PULLDOWN); // Pull-down agar kabel Echo putus tidak floating
    digitalWrite(TRIG_PIN, LOW);
    last_us_read_ms = millis();
    us_timeout_count = 0;
    us_sensor_fault = false;
    Serial.printf("[Ultrasonic] ✅ HC-SR04 Siap (TRIG: GPIO %d, ECHO: GPIO %d).\n", TRIG_PIN, ECHO_PIN);
}

bool UltrasonicRead(float &distance_cm) {
    unsigned long now = millis();
    if (now - last_us_read_ms < US_READ_INTERVAL_MS) {
        return false; // Tunggu interval 60 ms agar echo tidak saling bertabrakan
    }
    last_us_read_ms = now;

    // 1. Kirim pulsa trigger 10 mikrodetik
    digitalWrite(TRIG_PIN, LOW);
    delayMicroseconds(2);
    digitalWrite(TRIG_PIN, HIGH);
    delayMicroseconds(10);
    digitalWrite(TRIG_PIN, LOW);

    // 2. Baca durasi echo (timeout 25.000 us ~ 4.2 meter)
    long durasi = pulseIn(ECHO_PIN, HIGH, 25000);

    // Deteksi kabel Echo putus / sensor mati (timeout berturut-turut)
    if (durasi == 0) {
        if (us_timeout_count < US_DISCONNECT_TIMEOUT_COUNT) {
            us_timeout_count++;
        }
        if (us_timeout_count >= US_DISCONNECT_TIMEOUT_COUNT) {
            us_sensor_fault = true;
        }
    } else {
        us_timeout_count = 0;
        us_sensor_fault = false;
    }

    // Jika timeout (0), tidak ada halangan di depan -> anggap jauh (999 cm)
    float raw_cm = (durasi == 0) ? 999.0f : ((durasi * 0.0343f) / 2.0f);

    // 3. Filter median 3 sampel untuk meredam lonjakan noise sesaat
    us_samples[us_sample_idx] = raw_cm;
    us_sample_idx = (us_sample_idx + 1) % 3;

    distance_cm = medianOfThree(us_samples[0], us_samples[1], us_samples[2]);
    return true;
}

// =============================================================================
// PARSING SERIAL UART KOMUNIKASI RASPBERRY PI
// =============================================================================
static char rx_buffer[32];
static uint8_t rx_idx = 0;

void SerialInputHandler() {
    while (Serial.available() > 0) {
        char c = (char)Serial.read();

        if (c == '\n' || c == '\r') {
            if (rx_idx > 0) {
                rx_buffer[rx_idx] = '\0';

                // Parsing Protokol NEXUS:
                // 1. Jika menerima 'X' -> Robot Standby / Deaktivasi
                if (rx_buffer[0] == 'X' || rx_buffer[0] == 'x') {
                    is_target_active = false;
                    target_dx = 0.0f;
                }
                // 2. Jika menerima nilai float dx (contoh: "+0.15", "-0.20", "0.00")
                else {
                    float parsed_dx = atof(rx_buffer);
                    target_dx = constrain(parsed_dx, -1.0f, 1.0f);
                    is_target_active = true;
                }

                last_serial_rx_ms = millis();
                rx_idx = 0;
            }
        } else {
            if (rx_idx < sizeof(rx_buffer) - 1) {
                rx_buffer[rx_idx++] = c;
            } else {
                rx_idx = 0; // Reset jika buffer overflow
            }
        }
    }
}

// =============================================================================
// SISTEM KONTROL PID DUAL-LOOP
// =============================================================================
void PIDInitialize() {
    // 1. PID Maju / Jarak (Forward PID)
    Forward_PID.Kp = 3.5f;
    Forward_PID.Ki = 0.02f;
    Forward_PID.Kd = 0.8f;
    Forward_PID.setpoint = DIST_SETPOINT_CM; // 100 cm
    Forward_PID.current_val = DIST_SETPOINT_CM;
    Forward_PID.last_error = 0.0f;
    Forward_PID.integral = 0.0f;
    Forward_PID.integral_max = 200.0f;
    Forward_PID.last_time = millis();

    // 2. PID Rotasi / Belok Kamera (Rotation PID)
    Rotation_PID.Kp = 420.0f;
    Rotation_PID.Ki = 0.0f;
    Rotation_PID.Kd = 35.0f;
    Rotation_PID.setpoint = 0.0f; // Target dx = 0.0 (Tengah frame)
    Rotation_PID.current_val = 0.0f;
    Rotation_PID.last_error = 0.0f;
    Rotation_PID.integral = 0.0f;
    Rotation_PID.integral_max = 150.0f;
    Rotation_PID.last_time = millis();
}

float ComputePID(PIDDefaultdata *pid, float error, float dt_sec) {
    if (dt_sec <= 0.0f || dt_sec > 1.0f) dt_sec = 0.02f; // Fallback 20ms

    // Proportional term
    float p_term = pid->Kp * error;

    // Integral term dengan Anti-Windup clamp
    pid->integral += (error * dt_sec);
    pid->integral = constrain(pid->integral, -pid->integral_max, pid->integral_max);
    float i_term = pid->Ki * pid->integral;

    // Derivative term
    float d_term = pid->Kd * ((error - pid->last_error) / dt_sec);
    pid->last_error = error;

    return (p_term + i_term + d_term);
}
