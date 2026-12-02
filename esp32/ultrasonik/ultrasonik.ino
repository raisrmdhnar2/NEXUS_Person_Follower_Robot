// =============================================================================
// PROGRAM UJI SENSOR ULTRASONIK HC-SR04 / HC-SR04P (ESP32-S3)
// Simulasi FSM Histeresis 3 State: JALAN -> STOP -> SIAGA -> JALAN
//
// Pinout Header PCB NEXUS:
//   - TRIG_PIN  = GPIO 11 (Pin XSHUT pada PCB)
//   - ECHO_PIN  = GPIO 10 (Pin IRQ pada PCB)
//   - WS2812PIN = GPIO 48 (LED Internal RGB ESP32-S3)
// =============================================================================

#include <Arduino.h>
#include "Adafruit_NeoPixel.h"

#define TRIG_PIN 11
#define ECHO_PIN 10

#define WS2812PIN 48
#define NUMPIXELS 1

// Batas jarak (cm)
#define DIST_STOP_CM   50.0f   // <= 50 cm  -> Masuk STOP
#define DIST_JALAN_CM  65.0f   // > 65 cm   -> Masuk JALAN

enum SimState {
  STATE_JALAN,   // Aman (> 65 cm, atau saat mendekat sebelum menyentuh <= 50 cm) -> LED MATI
  STATE_STOP,    // Bahaya (<= 50 cm) -> LED MERAH
  STATE_SIAGA    // Pemulihan (50 - 65 cm, HANYA bisa masuk dari STATE_STOP) -> LED KUNING
};

Adafruit_NeoPixel pixels(NUMPIXELS, WS2812PIN, NEO_GRB + NEO_KHZ800);
SimState currentState = STATE_JALAN;

void setLEDByState(SimState st) {
  switch (st) {
    case STATE_STOP:
      // Menyala MERAH terang saat STOP (<= 50 cm)
      pixels.setPixelColor(0, pixels.Color(255, 0, 0));
      break;
    case STATE_SIAGA:
      // Menyala KUNING/ORANYE saat SIAGA (50 - 65 cm setelah STOP)
      pixels.setPixelColor(0, pixels.Color(255, 160, 0));
      break;
    case STATE_JALAN:
    default:
      // MATI saat kondisi JALAN
      pixels.clear();
      break;
  }
  pixels.show();
}

float bacaJarakCm() {
  // 1. Kirim pulsa trigger 10 mikrodetik
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  // 2. Baca durasi echo (timeout 30.000 us ~ 5 meter)
  long durasi = pulseIn(ECHO_PIN, HIGH, 30000);

  // PENTING: Jika timeout (0), artinya tidak ada halangan di depan (> 400 cm).
  // Kembalikan 999.0 cm agar tidak dianggap 0 cm (STOP)!
  if (durasi == 0) {
    return 999.0f;
  }

  return (durasi * 0.0343f) / 2.0f;
}

void updateFSM(float jarak_cm) {
  switch (currentState) {
    case STATE_JALAN:
      // Dari JALAN hanya boleh turun ke STOP (TIDAK BOLEH masuk SIAGA)
      if (jarak_cm <= DIST_STOP_CM) {
        currentState = STATE_STOP;
      }
      break;

    case STATE_STOP:
      // Dari STOP, jika menjauh ke 50 - 65 cm baru boleh masuk SIAGA
      if (jarak_cm > DIST_JALAN_CM) {
        currentState = STATE_JALAN;
      } else if (jarak_cm > DIST_STOP_CM && jarak_cm <= DIST_JALAN_CM) {
        currentState = STATE_SIAGA;
      }
      break;

    case STATE_SIAGA:
      // Dari SIAGA: kalau mendekat lagi -> STOP, kalau menjauh > 65 cm -> JALAN
      if (jarak_cm <= DIST_STOP_CM) {
        currentState = STATE_STOP;
      } else if (jarak_cm > DIST_JALAN_CM) {
        currentState = STATE_JALAN;
      }
      break;
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);

  pixels.begin();
  pixels.clear();
  pixels.show();

  Serial.println("\n=======================================================");
  Serial.println("   SIMULASI HC-SR04 (JALAN -> STOP -> SIAGA -> JALAN)  ");
  Serial.println("=======================================================");
  Serial.println("Aturan:");
  Serial.println(" - Mendekat : JALAN (>65 & 50-65) -> STOP (<=50) [LED MERAH]");
  Serial.println(" - Menjauh  : STOP -> SIAGA (50-65) [LED KUNING] -> JALAN (>65) [LED MATI]");
  Serial.println("-------------------------------------------------------\n");
}

void loop() {
  float jarak = bacaJarakCm();
  updateFSM(jarak);
  setLEDByState(currentState);

  const char* namaState = "JALAN";
  const char* statusLED = "MATI";
  if (currentState == STATE_STOP) {
    namaState = "STOP ";
    statusLED = "NYALA (MERAH)";
  } else if (currentState == STATE_SIAGA) {
    namaState = "SIAGA";
    statusLED = "NYALA (KUNING)";
  }

  if (jarak >= 900.0f) {
    Serial.printf("Jarak: >400 cm (Kosong) | State: %s | LED: %s\n", namaState, statusLED);
  } else {
    Serial.printf("Jarak: %6.1f cm        | State: %s | LED: %s\n", jarak, namaState, statusLED);
  }

  delay(80);
}
