#pragma once
#include <Arduino.h>

// Salin file ini menjadi "config.h", lalu isi sesuai kebutuhan Anda.
// File "config.h" otomatis diabaikan oleh Git (.gitignore).

namespace Config {
  // Password / PIN layar kunci PC
  constexpr const char *LOCK_PASSWORD = "YOUR_PASSWORD_HERE";

  // Daftar UID kartu yang diizinkan (4 byte untuk MIFARE Classic, 7 byte untuk e-KTP / Ultralight)
  struct Card {
    byte len;
    byte uid[7];
    const char *label;
  };

  constexpr Card AUTHORIZED_CARDS[] = {
    {4, {0xAA, 0xBB, 0xCC, 0xDD}, "Kartu Contoh 1"},
    {7, {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07}, "Kartu Contoh 2"},
  };

  constexpr size_t CARD_COUNT = sizeof(AUTHORIZED_CARDS) / sizeof(AUTHORIZED_CARDS[0]);
}
