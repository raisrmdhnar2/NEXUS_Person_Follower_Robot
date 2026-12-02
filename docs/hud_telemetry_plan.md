# Implementation Plan — Tampilan AI Inference FPS & Jarak pada Camera HUD

## 1. Tujuan
Menampilkan **AI Inference FPS** (kecepatan aktual inferensi deteksi orang YOLO, baik lokal maupun remote server) dan **jarak sensor ultrasonik ESP32 (cm + zona)** langsung di layar monitor pada mode **`--display-mode camera_hud`**.

---

## 2. Pengukuran AI Inference FPS (Berbeda dari Loop Kamera Biasa)
* **Mode Lokal (`top_module.py`)**:
  * Mengukur waktu eksekusi murni **`self.person_detector.detect(frame)`** setiap kali YOLO benar-benar dijalankan (pada `need_yolo_sync` saat ON, dan `frame_idx % detect_interval == 0` saat OFF):
    $$\text{AI FPS} = \frac{1000.0}{\text{avg\_yolo\_ms}}$$
  * Menggunakan *moving average* (5–10 sampel terakhir) agar angka `AI FPS` di layar stabil dan mudah dibaca (serta tetap menampilkan `Cam FPS` / `avg_fps` di baris yang sama atau terpisah).
* **Mode Remote (`top_module_remote_v2.py` & `remote_person_detector.py`)**:
  * Dihitung dari waktu *round-trip* & inferensi server GPU (`last_rtt_ms`) atau laju pembaruan deteksi baru dari background worker:
    $$\text{AI FPS} = \frac{1000.0}{\text{avg\_rtt\_ms}}$$

---

## 3. Rincian Perubahan per File

### A. `raspberry_pi/communication/esp32_uart.py`
1. Tambahkan state telemetri di `Esp32UartBridge.__init__()`:
   * `self.last_distance_cm: Optional[float] = None`
   * `self.last_zone: str = ""`
   * `self.last_telemetry_time: float = 0.0`
   * `self._rx_buffer: str = ""`
2. Tambahkan method non-blocking **`read_telemetry()`**:
   * Mengecek `self.serial_conn.in_waiting > 0` (`0 ms` blocking).
   * Mem-parsing baris telemetri ESP32: `US:\s*([0-9.]+)\s*cm` dan `Zone:\s*(\w+)`.
   * Mengembalikan `(self.last_distance_cm, self.last_zone)` (otomatis kembali `None` jika data > 1,5 detik tidak terupdate).

### B. `top_module.py`
1. Perbarui `draw_top_module_hud(...)` dengan parameter opsional:
   * `ai_fps: float = 0.0`
   * `distance_cm: Optional[float] = None`
   * `distance_zone: str = ""`
2. Tambahkan panel telemetri semi-transparan di pojok kiri atas HUD:
   * **Baris 1 — AI Inference**: `AI FPS: 8.4 (Cam: 24.1)`
   * **Baris 2 — Jarak Sensor**:
     * `Jarak: 84.5 cm (JALAN)` — warna sesuai zona (`Hijau = JALAN`, `Kuning = SIAGA`, `Merah = STOP`).
     * `Jarak: >400 cm (JALAN)` jika di luar jangkauan / kosong.
     * `Jarak: -- cm` jika ESP32 belum terhubung.
3. Di `TopModule.run()`:
   * Catat durasi `self.person_detector.detect(frame)` setiap kali YOLO dieksekusi untuk menghitung `avg_ai_fps`.
   * Panggil `dist_cm, dist_zone = self.uart_bridge.read_telemetry()`.
   * Oper `ai_fps`, `distance_cm`, `distance_zone` ke `draw_top_module_hud()`.

### C. `top_module_remote_v2.py`
1. Di `TopModuleRemoteV2.run()`:
   * Hitung `ai_fps` dari rata-rata `self.person_detector.last_rtt_ms`.
   * Panggil `dist_cm, dist_zone = self.uart_bridge.read_telemetry()`.
   * Oper `ai_fps`, `distance_cm`, `distance_zone` ke `draw_top_module_hud()`.

---

## 4. Verifikasi
* Jalankan `python -m py_compile raspberry_pi/communication/esp32_uart.py top_module.py top_module_remote_v2.py`.
* Uji di Raspi 5 dengan `--display-mode camera_hud`: pastikan **AI FPS** dan **Jarak (cm)** tampil real-time di pojok kiri atas layar tanpa menurunkan performa.
