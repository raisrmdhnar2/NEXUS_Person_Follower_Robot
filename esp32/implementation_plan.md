# Implementation Plan — Integrasi HC-SR04 (FSM Histeresis) + Soft Start/Stop Ramping

## 1. Tujuan Perubahan
1. Mengganti pembacaan jarak pada low-level controller ESP32 dari ToF VL53L1X menjadi **Ultrasonik HC-SR04 / HC-SR04P** menggunakan pinout PCB yang sudah dicetak (**GPIO 11 = TRIG**, **GPIO 10 = ECHO**).
2. Menerapkan logika **FSM Histeresis 1-arah (`JALAN -> STOP -> SIAGA -> JALAN`)**:
   * **Mendekat**: Tetap `JALAN` hingga jarak $\le 50\text{ cm}$, baru masuk `STOP`.
   * **Menjauh**: Dari `STOP`, masuk `SIAGA` di rentang $50 - 65\text{ cm}$, lalu kembali `JALAN` saat $> 65\text{ cm}$.
3. Menerapkan **Soft Start & Soft Stop (Non-Blocking Ramping)** agar percepatan saat mulai jalan/belok dan perlambatan saat berhenti berlangsung bertahap dan halus (tidak menghentak).

---

## 2. Pemetaan Pin PCB Fisik (Tidak Mengubah Jalur PCB)
* **`TRIG_PIN` = GPIO 11** (pin `XSHUT` pada header PCB)
* **`ECHO_PIN` = GPIO 10** (pin `IRQ` pada header PCB)
* **Motor Kiri**: `DIR = GPIO 1`, `PWM = GPIO 5` (LEDC Chan 0, `HIGH = Maju`, `LOW = Mundur`)
* **Motor Kanan**: `DIR = GPIO 4`, `PWM = GPIO 6` (LEDC Chan 1, `HIGH = Maju`, `LOW = Mundur`)
* **LED Internal**: `WS2812PIN = GPIO 48`

---

## 3. Desain Subsistem Baru

### A. Pembacaan HC-SR04 Non-Blocking & Anti-Noise (`CoreZero.cpp`)
* **Interval Baca**: Setiap **60 ms** (via `millis()`), bukan setiap iterasi loop, agar gelombang pantul (*echo*) tidak saling bertabrakan dan loop kontrol motor tetap berjalan cepat.
* **Timeout Aman**: `pulseIn(ECHO_PIN, HIGH, 25000)` (batas ~4,2 meter). Jika `durasi == 0` (kosong), kembalikan `999.0f cm` agar tidak terbaca `0 cm`.
* **Filter Median 3-Sampel**: Mengambil nilai tengah dari 3 pembacaan terakhir agar 1 lonjakan noise ultrasonik tidak langsung memicu `STOP` palsu.

### B. FSM Jarak Histeresis (`main.h` & `main.cpp`)
Menambahkan `enum DistanceZone { ZONE_JALAN, ZONE_STOP, ZONE_SIAGA };`:
* `ZONE_JALAN`:
  * Jika `jarak <= 50.0 cm` $\rightarrow$ pindah ke `ZONE_STOP`.
  * Selain itu (termasuk `50–65 cm`) $\rightarrow$ **tetap `ZONE_JALAN`**.
* `ZONE_STOP`:
  * Jika `jarak > 65.0 cm` $\rightarrow$ `ZONE_JALAN`.
  * Jika `50.0 < jarak <= 65.0 cm` $\rightarrow$ `ZONE_SIAGA`.
* `ZONE_SIAGA`:
  * Jika `jarak <= 50.0 cm` $\rightarrow$ `ZONE_STOP`.
  * Jika `jarak > 65.0 cm` $\rightarrow$ `ZONE_JALAN`.

**Prioritas Gabungan dengan Kamera & Keamanan (`main.cpp`):**
1. Serial Timeout (> 500 ms) $\rightarrow$ `STATE_LOST_SIGNAL` (target PWM = `0, 0`).
2. Target OFF (`'X'`) $\rightarrow$ `STATE_STANDBY` (target PWM = `0, 0`).
3. `ZONE_STOP` ($\le 50\text{ cm}$) $\rightarrow$ `STATE_EMERGENCY_BRAKE` (target PWM = `0, 0`, LED Merah).
4. `ZONE_SIAGA` (50–65 cm setelah STOP) $\rightarrow$ `STATE_SIAGA` (target PWM = `0, 0`, LED Kuning/Oranye — menunggu orang menjauh $> 65\text{ cm}$).
5. `ZONE_JALAN` $\rightarrow$ `STATE_FOLLOWING` (target PWM mengikuti logika `dx` + `Rotation_PID`).

### C. Soft Start & Soft Stop / Velocity Ramping (`CoreOne.cpp`)
Menggunakan fungsi **non-blocking** `updateMotorRamp(target_left, target_right)` (tanpa `delay()`):
* Menyimpan nilai aktual terakhir `current_left_pwm` dan `current_right_pwm`.
* Diperbarui setiap **`RAMP_INTERVAL_MS = 15 ms`**:
  * **Saat Akselerasi (Mulai Jalan / Belok)**: Naik bertahap sebesar **`RAMP_UP_STEP = 15` PWM** per 15 ms (dari `0` ke `450` memakan waktu ~0,45 detik secara halus).
  * **Saat Deselerasi (Berhenti / Pindah Arah)**: Turun bertahap sebesar **`RAMP_DOWN_STEP = 25` PWM** per 15 ms (dari `450` ke `0` berhenti halus dalam ~0,27 detik tanpa hentakan mekanis).
* Semua kondisi berhenti (`STANDBY`, `EMERGENCY_BRAKE`, `SIAGA`, `LOST_SIGNAL`) memanggil `updateMotorRamp(0, 0)` sehingga motor melambat bertahap hingga berhenti total (bukan langsung memutus `ledcWrite(0)` seketika).

---

## 4. File Utama yang Akan Diedit
1. **`esp32/include/main.h`**: Hapus dependensi `Wire.h` & `Adafruit_VL53L1X.h`, ganti definisi pin menjadi `TRIG_PIN 11` & `ECHO_PIN 10`, tambah `STATE_SIAGA`, `DistanceZone`, serta konstanta ramp (`RAMP_INTERVAL_MS`, `RAMP_UP_STEP`, `RAMP_DOWN_STEP`).
2. **`esp32/src/CoreZero.cpp`**: Ganti `ToFSensorInit`/`ToFSensorRead` menjadi `UltrasonicInit()` dan `UltrasonicRead(float &distance_cm)` dengan interval 60 ms + filter median 3 sampel.
3. **`esp32/src/CoreOne.cpp`**: Tambahkan `updateMotorRamp(int target_left, int target_right)` untuk soft start & soft stop non-blocking, serta ubah `smoothStop()` agar tetap memakai ramp.
4. **`esp32/src/logging.cpp`**: Tambahkan warna LED **Kuning/Oranye Solid** untuk `STATE_SIAGA` dan pertahankan warna lainnya.
5. **`esp32/src/main.cpp`**: Integrasikan pembacaan ultrasonik, FSM `JALAN -> STOP -> SIAGA -> JALAN`, dan target PWM via `updateMotorRamp()`.
