#include <SPI.h>
#include <Wire.h>
#include <MFRC522.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "USB.h"
#include "USBHIDKeyboard.h"
#include "config.h"

// ===== Konfigurasi Pin (ESP32-S3) =====
namespace Pins {
  // MFRC522 (SPI)
  constexpr uint8_t RFID_SS   = 7;
  constexpr uint8_t RFID_RST  = 8;
  constexpr uint8_t RFID_SCK  = 15;
  constexpr uint8_t RFID_MOSI = 16;
  constexpr uint8_t RFID_MISO = 17;

  // OLED SSD1306 (I2C)
  constexpr uint8_t OLED_SDA  = 4;
  constexpr uint8_t OLED_SCL  = 5;
  constexpr uint8_t OLED_ADDR = 0x3C;

  // Buzzer pasif
  constexpr uint8_t BUZZER    = 18;
}

// ===== Konfigurasi Timing =====
namespace Timing {
  constexpr unsigned long POLL_MS          = 250;
  constexpr unsigned long HEALTH_CHECK_MS  = 5000;
  constexpr unsigned long WAKE_DELAY_MS    = 1000;
  constexpr unsigned long DISMISS_DELAY_MS = 1500;
  constexpr unsigned long CHAR_DELAY_MS    = 30;
  constexpr unsigned long COOLDOWN_MS      = 3000;
  constexpr unsigned long DENIED_COOLDOWN  = 3000;
  constexpr unsigned long RELEASE_MS       = 1500;
  constexpr unsigned long AUTO_LOCK_MS     = 0; // 0 = nonaktif, contoh: 600000 (10 menit)
}

MFRC522 rfid(Pins::RFID_SS, Pins::RFID_RST);
Adafruit_SSD1306 oled(128, 64, &Wire, -1);
USBHIDKeyboard Keyboard;

bool oledReady    = false;
bool isUnlocked   = false;
bool cardHeld     = false;

unsigned long lastSeenMs   = 0;
unsigned long lastPollMs   = 0;
unsigned long lastCheckMs  = 0;
unsigned long lastActionMs = 0;
unsigned long unlockedAtMs = 0;
unsigned long lastDeniedMs = 0;

// ===== Buzzer =====
void initBuzzer() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(Pins::BUZZER, 2000, 8);
#else
  ledcSetup(0, 2000, 8);
  ledcAttachPin(Pins::BUZZER, 0);
#endif
}

void playTone(int freq, int durationMs) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWriteTone(Pins::BUZZER, freq);
  delay(durationMs);
  ledcWriteTone(Pins::BUZZER, 0);
#else
  ledcWriteTone(0, freq);
  delay(durationMs);
  ledcWriteTone(0, 0);
#endif
}

void beepAccepted() { playTone(1800, 90); delay(40); playTone(2400, 130); }
void beepLocked()   { playTone(1200, 100); delay(40); playTone(700, 200); }
void beepDenied()   { playTone(400, 450); }

// ===== OLED =====
void drawOled(const char *title, const char *mainLine, const char *subLine = "") {
  if (!oledReady) return;
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);

  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.println(title);

  oled.setTextSize(2);
  oled.setCursor(0, 20);
  oled.println(mainLine);

  oled.setTextSize(1);
  oled.setCursor(0, 54);
  oled.println(subLine);

  oled.display();
}

void showLockState() {
  if (isUnlocked) drawOled("Status", "TERBUKA", "tap lagi = kunci");
  else            drawOled("Status", "TERKUNCI", "tap = buka");
}

void checkOledConnection() {
  Wire.beginTransmission(Pins::OLED_ADDR);
  const bool present = (Wire.endTransmission() == 0);
  if (!present) {
    oledReady = false;
  } else if (!oledReady) {
    oledReady = oled.begin(SSD1306_SWITCHCAPVCC, Pins::OLED_ADDR);
    if (oledReady) showLockState();
  }
}

// ===== Utilitas RFID =====
void formatUid(const MFRC522::Uid &uid, char *out, size_t outSize) {
  size_t pos = 0;
  for (byte i = 0; i < uid.size && pos + 3 < outSize; i++) {
    int written = snprintf(
      out + pos,
      outSize - pos,
      (i < uid.size - 1) ? "%02X:" : "%02X",
      uid.uidByte[i]
    );
    if (written > 0) pos += static_cast<size_t>(written);
  }
  out[pos] = '\0';
}

int findAuthorizedCard(const MFRC522::Uid &uid) {
  for (size_t i = 0; i < Config::CARD_COUNT; i++) {
    const auto &card = Config::AUTHORIZED_CARDS[i];
    if (uid.size == card.len && memcmp(uid.uidByte, card.uid, card.len) == 0) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

bool initRfidReader() {
  rfid.PCD_Init();
  const byte version = rfid.PCD_ReadRegister(rfid.VersionReg);
  Serial.printf("MFRC522 VersionReg: 0x%02X\n", version);
  return version != 0x00 && version != 0xFF;
}

// Return: 1 = terdaftar, -1 = tidak dikenal, 0 = tidak ada kartu
int pollCard(int &cardIndex, char *uidBuffer, size_t uidBufferSize) {
  byte atqa[2];
  byte size = sizeof(atqa);
  if (rfid.PICC_WakeupA(atqa, &size) != MFRC522::STATUS_OK) return 0;
  if (!rfid.PICC_ReadCardSerial()) return 0;

  formatUid(rfid.uid, uidBuffer, uidBufferSize);
  cardIndex = findAuthorizedCard(rfid.uid);
  rfid.PICC_HaltA();
  return cardIndex >= 0 ? 1 : -1;
}

// ===== Aksi USB HID Keyboard =====
void pressKey(uint8_t key) {
  Keyboard.press(key);
  delay(80);
  Keyboard.releaseAll();
}

void lockPc() {
  Keyboard.press(KEY_LEFT_GUI);
  Keyboard.press('l');
  delay(100);
  Keyboard.releaseAll();
}

void unlockPc() {
  pressKey(KEY_LEFT_SHIFT);
  delay(Timing::WAKE_DELAY_MS);
  pressKey(' ');
  delay(Timing::DISMISS_DELAY_MS);

  for (const char *c = Config::LOCK_PASSWORD; *c; c++) {
    Keyboard.write(*c);
    delay(Timing::CHAR_DELAY_MS);
  }
  Keyboard.write(KEY_RETURN);
}

void performUnlock(const char *label, const char *uidStr) {
  Serial.printf("TERBUKA oleh %s (%s)\n", label, uidStr);
  drawOled("DITERIMA", label, uidStr);
  beepAccepted();
  unlockPc();
  isUnlocked = true;
  unlockedAtMs = millis();
}

void performLock(const char *reason) {
  Serial.printf("TERKUNCI (%s)\n", reason);
  lockPc();
  beepLocked();
  isUnlocked = false;
}

// ===== Task Berkala =====
void handleHealthCheck(unsigned long now) {
  if (now - lastCheckMs <= Timing::HEALTH_CHECK_MS) return;
  lastCheckMs = now;

  const byte version = rfid.PCD_ReadRegister(rfid.VersionReg);
  if (version == 0x00 || version == 0xFF) {
    Serial.println("Reader tidak merespons, inisialisasi ulang...");
    initRfidReader();
  }
  checkOledConnection();
}

void handleAutoLock(unsigned long now) {
  if (Timing::AUTO_LOCK_MS == 0 || !isUnlocked) return;
  if (now - unlockedAtMs > Timing::AUTO_LOCK_MS) {
    performLock("auto-lock");
    lastActionMs = now;
    showLockState();
  }
}

void handleCardEvent(unsigned long now) {
  if (now - lastPollMs < Timing::POLL_MS) return;
  lastPollMs = now;

  int cardIndex = -1;
  char uidStr[24] = {0};
  const int result = pollCard(cardIndex, uidStr, sizeof(uidStr));

  if (result == 1) {
    lastSeenMs = now;
    if (!cardHeld) {
      cardHeld = true;
      if (now - lastActionMs > Timing::COOLDOWN_MS) {
        if (!isUnlocked) performUnlock(Config::AUTHORIZED_CARDS[cardIndex].label, uidStr);
        else             performLock("tap kedua");
        lastActionMs = now;
        lastSeenMs = now;
        showLockState();
      }
    }
  } else if (result == -1) {
    if (now - lastDeniedMs > Timing::DENIED_COOLDOWN) {
      lastDeniedMs = now;
      Serial.printf("DITOLAK: %s (tidak terdaftar)\n", uidStr);
      drawOled("DITOLAK", "Tidak\nterdaftar", uidStr);
      beepDenied();
      delay(1000);
      showLockState();
    }
  } else if (cardHeld && (now - lastSeenMs > Timing::RELEASE_MS)) {
    cardHeld = false;
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  Keyboard.begin();
  USB.begin();
  delay(2000);

  initBuzzer();

  Wire.begin(Pins::OLED_SDA, Pins::OLED_SCL);
  for (int i = 0; i < 5 && !oledReady; i++) {
    oledReady = oled.begin(SSD1306_SWITCHCAPVCC, Pins::OLED_ADDR);
    if (!oledReady) delay(200);
  }

  SPI.begin(Pins::RFID_SCK, Pins::RFID_MISO, Pins::RFID_MOSI, Pins::RFID_SS);
  if (!initRfidReader()) {
    drawOled("ERROR", "RFID\nmati", "");
    beepDenied();
  }

  isUnlocked = false;
  lockPc();
  lastActionMs = millis();
  showLockState();
  Serial.println("Siap. Tap kartu = buka, tap lagi = kunci.");
}

void loop() {
  const unsigned long now = millis();
  handleHealthCheck(now);
  handleAutoLock(now);
  handleCardEvent(now);
}
