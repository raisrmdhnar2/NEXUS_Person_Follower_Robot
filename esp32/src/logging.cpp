#include "main.h"

// =============================================================================
// INDIKATOR VISUAL WS2812 NEOPIXEL (GPIO 48)
// =============================================================================

void setStatusLED(uint8_t r, uint8_t g, uint8_t b) {
    pixels.setPixelColor(0, pixels.Color(r, g, b));
    pixels.show();
}

void updateLEDByState() {
    static unsigned long last_blink_ms = 0;
    static bool blink_toggle = false;
    unsigned long now = millis();

    switch (current_state) {
        case STATE_STANDBY:
            // Biru Tenang (Standby / Nexus OFF)
            setStatusLED(0, 40, 180);
            break;

        case STATE_FOLLOWING:
            // Indikator Visual Gerak & Belok (Disesuaikan dengan Arah Nyata Robot)
            if (target_dx > X_MIN_LIMIT) {
                // Belok (Sesuai koreksi sudut pandang kamera): Amber / Oranye Terang
                setStatusLED(255, 160, 0);
            } else if (target_dx < -X_MIN_LIMIT) {
                // Belok (Sesuai koreksi sudut pandang kamera): Cyan / Biru Muda Terang
                setStatusLED(0, 200, 255);
            } else {
                // Maju Lurus: Hijau Solid
                setStatusLED(0, 220, 40);
            }
            break;

        case STATE_SIAGA:
            // Kuning / Oranye Solid (Zona Siaga 50-65 cm setelah STOP)
            setStatusLED(255, 160, 0);
            break;

        case STATE_EMERGENCY_BRAKE:
            // Merah Berkedip Cepat (Bahaya / Jarak < 50 cm)
            if (now - last_blink_ms >= 100) {
                last_blink_ms = now;
                blink_toggle = !blink_toggle;
                if (blink_toggle) setStatusLED(255, 0, 0);
                else setStatusLED(0, 0, 0);
            }
            break;

        case STATE_LOST_SIGNAL:
            // Oranye Berkedip (Sinyal Raspberry Pi Terputus)
            if (now - last_blink_ms >= 250) {
                last_blink_ms = now;
                blink_toggle = !blink_toggle;
                if (blink_toggle) setStatusLED(255, 120, 0);
                else setStatusLED(0, 0, 0);
            }
            break;

        case STATE_ERROR:
            // Merah Terang Solid (Sensor / Hardware Error)
            setStatusLED(255, 0, 0);
            break;

        case STATE_INIT:
        default:
            // Cyan saat Booting
            setStatusLED(0, 150, 150);
            break;
    }
}
