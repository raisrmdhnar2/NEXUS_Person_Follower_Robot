# Implementation Plan — Tampilan `dx` di Kanan Bawah & Wajah Responsif Fullscreen

## 1. Tujuan
1. **Mode Kamera (`camera_hud`)**: Menampilkan nilai offset horizontal **`dx`** di **pojok kanan bawah** layar (bersama `AI FPS` & `Jarak` yang sudah ada di kiri atas).
2. **Tampilan Wajah (`face_only` & `face_pip`)**: Membuat kanvas wajah otomatis menyesuaikan dan **memenuhi seluruh layar pada resolusi monitor berapa pun** (misalnya 800×480, 1024×600, 1280×720, 1366×768, hingga 1920×1080) tanpa bingkai hitam (*letterbox*) dan tanpa distorsi bentuk mata.

---

## 2. Rincian Perubahan per File

### A. Tampilan `dx` di Kanan Bawah (`top_module.py` & `top_module_remote_v2.py`)
1. **`top_module.py` (`draw_top_module_hud`)**:
   * Tambahkan parameter opsional `dx: Optional[float] = None`.
   * Gambar panel semi-transparan gelap di **pojok kanan bawah** (`x = w - panel_w - 16`, `y = h - panel_h - 16`):
     * Jika robot aktif (`is_on` dan `dx is not None`):
       * Tampilkan teks **`dx: +0.18`** (2 desimal dengan tanda `+`/`-`).
       * Warna teks indikator arah:
         * `-0.15 <= dx <= 0.15`: **Hijau** (Lurus)
         * `dx > 0.15`: **Amber/Oranye** (Belok)
         * `dx < -0.15`: **Cyan** (Belok)
     * Jika robot `OFF` / belum mengunci target: tampilkan **`dx: --`** (abu-abu).
2. **`top_module.py` & `top_module_remote_v2.py`**:
   * Oper `dx=target_dx if is_active else None` (dari `self.follow_controller.last_dx`) saat memanggil `draw_top_module_hud()`.

---

### B. Tampilan Wajah Memenuhi Layar Berapa Pun (`raspberry_pi/ui/face_display.py`)
1. **Auto-Deteksi Resolusi Layar (`_detect_screen_resolution`)**:
   * Saat `FaceDisplayManager.__init__()` (jika `fullscreen=True`), deteksi resolusi monitor asli secara otomatis menggunakan:
     1. `tkinter` (`root.winfo_screenwidth()`, `root.winfo_screenheight()`),
     2. Fallback `xrandr` (parsing resolusi aktif `*`) jika `tkinter` tidak tersedia.
   * Langsung atur `self.width` dan `self.height` ke ukuran monitor asli sejak frame pertama.
2. **Sinkronisasi Ukuran Jendela Secara Dinamis (`_sync_window_size`)**:
   * Pada `show()`, setelah `setup_window()`, panggil `cv2.getWindowImageRect(self.window_name)` untuk membaca dimensi area tampilan jendela aktual `(win_w, win_h)`.
   * Jika `win_w >= 320` dan `win_h >= 240`, perbarui `self.width = win_w` dan `self.height = win_h` secara *real-time* (sehingga saat toggle fullscreen dengan tombol `F`, atau saat window di-drag/resize, ukuran kanvas langsung mengikuti layar penuh).
3. **Skala Proporsional Elemen Wajah (`_render_procedural_face`)**:
   * Gunakan skala seragam `base_unit = min(w, h)` untuk ukuran mata (`eye_rx`, `eye_ry`), ketebalan garis, serta skala font pill status `NEXUS // ON/OFF`, agar ekspresi wajah tetap proporsional baik di layar kecil (800×480) maupun layar lebar Full HD (1920×1080).

---

## 3. Verifikasi
* Jalankan `python3 -m py_compile top_module.py top_module_remote_v2.py raspberry_pi/ui/face_display.py`.
* Uji `--display-mode camera_hud`: pastikan kotak **`dx`** muncul rapi di pojok kanan bawah.
* Uji `--display-mode face_only --face-fullscreen`: pastikan wajah langsung memenuhi 100% layar tanpa garis hitam di pinggir.
