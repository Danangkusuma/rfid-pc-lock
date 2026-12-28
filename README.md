# Prototipe Kunci Layar Komputer Berbasis RFID dan ESP32-S3

Repositori ini berisi dokumentasi dan kode sumber (*firmware*) prototipe sistem pengunci serta pembuka layar komputer otomatis menggunakan kartu RFID/e-KTP. Perangkat bekerja sebagai keyboard virtual (**USB HID**) sehingga tidak memerlukan aplikasi tambahan di sisi sistem operasi.

## Tujuan
Mempercepat proses buka dan kunci layar komputer dengan autentikasi berbasis perangkat keras tanpa mengetik kata sandi secara manual.

## Kompatibilitas Sistem Operasi
- **Windows** (`Win + L` untuk mengunci; `Shift` + `Spasi` + kata sandi + `Enter` untuk membuka).
- **Linux / Ubuntu (GNOME)** (`Super + L` untuk mengunci; pola pembukaan yang sama).

## Komponen dan Skema Wiring

![Skema Wiring ESP32-S3 RFID PC Lock](assets/wiring.svg)

| Komponen | Pin Modul | Pin ESP32-S3 | Keterangan |
| :--- | :--- | :--- | :--- |
| MFRC522 | SDA / SS | GPIO 7 | SPI Chip Select |
| MFRC522 | RST | GPIO 8 | Reset |
| MFRC522 | SCK | GPIO 15 | SPI Clock |
| MFRC522 | MOSI | GPIO 16 | SPI MOSI |
| MFRC522 | MISO | GPIO 17 | SPI MISO |
| MFRC522 | 3.3V / GND | 3V3 / GND | Tegangan kerja 3.3V |
| OLED SSD1306 | SDA | GPIO 4 | I2C Data (`0x3C`) |
| OLED SSD1306 | SCL | GPIO 5 | I2C Clock |
| OLED SSD1306 | VCC / GND | 3V3 / GND | Catu daya OLED |
| Buzzer Pasif | SIG (+) / GND | GPIO 18 / GND | Indikator suara (PWM) |

## Alur Kerja Sistem

```mermaid
flowchart TD
    A([Boot ESP32-S3]) --> B[Inisialisasi USB HID, OLED, Buzzer, MFRC522]
    B --> C[Kunci layar awal: Super/Win + L]
    C --> D[Polling kartu tiap 250 ms & cek koneksi tiap 5 detik]
    D --> E{Kartu terdeteksi?}
    E -- Tidak --> F{Kartu dilepas > 1,5 detik?}
    F -- Ya --> G[Reset penanda kartu] --> D
    F -- Tidak --> D
    E -- Ya --> H{UID terdaftar di config.h?}
    H -- Tidak --> I[Tampilkan DITOLAK + bunyi buzzer rendah] --> D
    H -- Ya --> J{Lewat masa jeda?}
    J -- Tidak --> D
    J -- Ya --> K{Status saat ini?}
    K -- TERKUNCI --> L[Tampilkan DITERIMA + ketik kata sandi + Enter] --> M[Status: TERBUKA] --> D
    K -- TERBUKA --> N[Kirim Super/Win + L + bunyi buzzer kunci] --> O[Status: TERKUNCI] --> D
```

## Dependensi dan Konfigurasi
Install pustaka berikut melalui **Arduino IDE -> Library Manager**:
- `MFRC522` (GithubCommunity)
- `Adafruit GFX Library`
- `Adafruit SSD1306`

Langkah penggunaan:
1. Salin `config.example.h` menjadi `config.h`.
2. Masukkan kata sandi layar kunci dan UID kartu yang diizinkan ke dalam `config.h`.
3. Pada Arduino IDE, pilih board **ESP32S3 Dev Module** dengan pengaturan **USB CDC On Boot: Enabled** dan **USB Mode: USB-OTG (TinyUSB)**.
4. Unggah `rfid_pc_lock.ino` ke ESP32-S3.

## Catatan Keamanan
- File `config.h` dikecualikan melalui `.gitignore` agar kata sandi dan UID kartu asli tidak terunggah ke repositori publik.
- Fitur *auto-lock* tersedia melalui konstanta `Timing::AUTO_LOCK_MS` (default `0` / nonaktif).
- Perangkat ini hanya digunakan pada komputer milik pribadi atau dengan izin pemilik.

## Lisensi
Proyek ini menggunakan lisensi [MIT](LICENSE).
