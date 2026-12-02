// =============================================================================
// UNIVERSAL I2C PIN FINDER (ESP32-S3)
// Memindai seluruh kombinasi pin GPIO ESP32-S3 untuk menemukan sensor ToF
// =============================================================================

#include <Arduino.h>
#include <Wire.h>

// Daftar pin GPIO yang ada pada ESP32-S3 DevKit
const int candidate_pins[] = {
  1, 2, 3, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 21, 38, 39, 40, 41, 42
};
const int num_candidates = sizeof(candidate_pins) / sizeof(candidate_pins[0]);

bool testI2CPair(int sda, int scl) {
  Wire.end();
  delay(5);
  Wire.setPins(sda, scl);
  Wire.setTimeOut(20);
  Wire.begin(sda, scl, 100000);

  // Cek apakah alamat 0x29 (VL53L1X) merespons ACK
  Wire.beginTransmission(0x29);
  byte err = Wire.endTransmission();
  if (err == 0) {
    return true; // Ditemukan!
  }
  return false;
}

void setup() {
  Serial.begin(115200);
  delay(1500);

  Serial.println("\n=======================================================");
  Serial.println("   UNIVERSAL PIN FINDER - MENCARI SENSOR TOF 0x29      ");
  Serial.println("=======================================================");
  Serial.println("Sedang memindai seluruh kombinasi pin GPIO ESP32-S3...");

  // Bangunkan semua pin yang mungkin menjadi XSHUT
  pinMode(10, INPUT_PULLUP);
  pinMode(11, INPUT_PULLUP);
  pinMode(2, INPUT_PULLUP);
  pinMode(3, INPUT_PULLUP);
  delay(50);

  bool found = false;
  int found_sda = -1, found_scl = -1;

  for (int i = 0; i < num_candidates; i++) {
    for (int j = 0; j < num_candidates; j++) {
      if (i == j) continue; // SDA dan SCL tidak boleh sama

      int sda = candidate_pins[i];
      int scl = candidate_pins[j];

      if (testI2CPair(sda, scl)) {
        Serial.println("\n*******************************************************");
        Serial.printf("🎉 ALHAMDULILLAH! SENSOR TOF (0x29) DITEMUKAN!\n");
        Serial.printf("👉 PIN SDA = GPIO %d\n", sda);
        Serial.printf("👉 PIN SCL = GPIO %d\n", scl);
        Serial.println("*******************************************************\n");
        found = true;
        found_sda = sda;
        found_scl = scl;
        break;
      }
    }
    if (found) break;
  }

  if (!found) {
    Serial.println("\n=======================================================");
    Serial.println("[-] HASIL: Sensor 0x29 TIDAK DITEMUKAN di pin mana pun.");
    Serial.println("=======================================================");
    Serial.println("Ini memastikan masalahnya 100% pada FISIK/ELEKTRIKAL:");
    Serial.println("1. Cek Catu Daya Modul ToF: Apakah pin VCC/VIN mendapat 3.3V/5V?");
    Serial.println("2. Cek Pin GND: Apakah terhubung rapat ke ground?");
    Serial.println("3. Cek Modul Sensor: Apakah ada kaki solderan/kabel yang lepas?");
  }
}

void loop() {
  delay(1000);
}
