// Watchy hardware probe
// =====================
//
// A deliberately tiny, assumption-free firmware that answers "what board is
// this, really?" over the serial port (115200 baud). It was written to settle
// claims that earlier notes made about the Watchy v2.0 without evidence.
//
// Every pin below is a raw GPIO number on purpose: the point is to observe the
// hardware, not to trust a header file.
//
// What it does, in order, on every boot or wake:
//   1. Prints chip info, reset reason and the deep-sleep wake cause, including
//      exactly which GPIO woke it (esp_sleep_get_ext1_wakeup_status()).
//   2. Scans the I2C bus (RTC, accelerometer).
//   3. Prints the idle level of every candidate button pin, and checks whether
//      GPIO32 is floating (it is the UP button on v1.0/v1.5, unused on v2.0).
//   4. Reads millivolts on every candidate battery ADC pin (33, 34, 35).
//   5. Shows a prompt on the e-paper, logs button presses for a while, then
//      deep-sleeps with ext1 wake on GPIO 4/25/26/35 so that the *next* press
//      proves (or disproves) that each button can wake the watch.

#include <Arduino.h>
#include <Wire.h>
#include <GxEPD2_BW.h>
#include <Fonts/FreeMonoBold9pt7b.h>
#include <Display.h>  // WatchyDisplay from the Watchy library
#include "esp_sleep.h"
#include "esp_chip_info.h"
#include "esp_mac.h"

static GxEPD2_BW<WatchyDisplay, WatchyDisplay::HEIGHT> display(WatchyDisplay{});

// Survives deep sleep, so we can count wake cycles.
RTC_DATA_ATTR static uint32_t bootCount = 0;

struct NamedPin { uint8_t gpio; const char *name; };
// Watchy v2.0 schematic names, to be confirmed by this probe.
static const NamedPin kButtons[] = {
    {26, "MENU (bottom-left)"},
    {25, "BACK (top-left)"},
    {35, "UP   (top-right, v2.0)"},
    {4,  "DOWN (bottom-right)"},
    {32, "UP   (v1.0/v1.5 only)"},
};

static void printWakeCause() {
  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  Serial.printf("boot #%lu, reset reason %d, wake cause %d", (unsigned long)bootCount,
                (int)esp_reset_reason(), (int)cause);
  if (cause == ESP_SLEEP_WAKEUP_EXT1) {
    uint64_t bits = esp_sleep_get_ext1_wakeup_status();
    Serial.print(" (EXT1, GPIO bits:");
    for (int i = 0; i < 40; i++)
      if (bits & (1ULL << i)) Serial.printf(" %d", i);
    Serial.print(")");
  } else if (cause == ESP_SLEEP_WAKEUP_EXT0) {
    Serial.print(" (EXT0 = RTC interrupt on GPIO27)");
  } else if (cause == ESP_SLEEP_WAKEUP_UNDEFINED) {
    Serial.print(" (cold boot / reset)");
  }
  Serial.println();
}

static void scanI2C() {
  Wire.begin(21, 22);
  Serial.print("I2C devices:");
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      const char *what = a == 0x51 ? "PCF8563 RTC" : a == 0x68 ? "DS3231 RTC"
                       : (a == 0x18 || a == 0x19) ? "BMA423 accel" : "?";
      Serial.printf(" 0x%02X(%s)", a, what);
    }
  }
  Serial.println();

  // BMA423 chip id lives in register 0x00 and should read 0x13.
  for (uint8_t addr : {0x18, 0x19}) {
    Wire.beginTransmission(addr);
    Wire.write(0x00);
    if (Wire.endTransmission() == 0 && Wire.requestFrom(addr, (uint8_t)1) == 1)
      Serial.printf("BMA4xx @0x%02X chip id 0x%02X (BMA423 = 0x13)\n", addr, Wire.read());
  }

  // PCF8563: registers 0x00..0x08 = control1, control2, sec..year (BCD).
  Wire.beginTransmission(0x51);
  Wire.write(0x00);
  if (Wire.endTransmission() == 0 && Wire.requestFrom((uint8_t)0x51, (uint8_t)9) == 9) {
    uint8_t r[9];
    for (auto &b : r) b = Wire.read();
    auto bcd = [](uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); };
    Serial.printf("PCF8563 ctrl1=0x%02X ctrl2=0x%02X VL(low-voltage flag)=%d time 20%02d-%02d-%02d %02d:%02d:%02d\n",
                  r[0], r[1], r[2] >> 7, bcd(r[8]), bcd(r[7] & 0x1F), bcd(r[5] & 0x3F),
                  bcd(r[4] & 0x3F), bcd(r[3] & 0x7F), bcd(r[2] & 0x7F));
  }
}

static void probePins() {
  for (const auto &p : kButtons) {
    pinMode(p.gpio, INPUT);
    delay(2);
    Serial.printf("GPIO%-2d %-24s idle=%d\n", p.gpio, p.name, digitalRead(p.gpio));
  }
  // A floating pin follows whichever internal pull we apply; a pin held by an
  // external resistor does not. (GPIO34-39 have no internal pulls at all.)
  pinMode(32, INPUT_PULLUP);   delay(5); int up = digitalRead(32);
  pinMode(32, INPUT_PULLDOWN); delay(5); int dn = digitalRead(32);
  pinMode(32, INPUT);
  Serial.printf("GPIO32 with pull-up=%d pull-down=%d -> %s\n", up, dn,
                (up == 1 && dn == 0) ? "FLOATING (not wired to a button)" : "externally driven");

  analogReadResolution(12);
  for (uint8_t pin : {33, 34, 35}) {
    analogSetPinAttenuation(pin, ADC_11db);
    uint32_t mv = 0;
    for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(pin);
    mv /= 16;
    Serial.printf("ADC GPIO%d: %4lu mV at pin  -> x2 divider = %.3f V\n", pin,
                  (unsigned long)mv, mv * 2 / 1000.0f);
  }
}

static void showPrompt() {
  display.epd2.initWatchy();
  display.setFullWindow();
  display.fillScreen(GxEPD_WHITE);
  display.setTextColor(GxEPD_BLACK);
  display.setFont(&FreeMonoBold9pt7b);
  display.setCursor(4, 20);
  display.print("HARDWARE PROBE");
  display.setCursor(4, 50);
  display.printf("boot #%lu", (unsigned long)bootCount);
  display.setCursor(4, 90);
  display.print("Press buttons.");
  display.setCursor(4, 110);
  display.print("Each press is");
  display.setCursor(4, 130);
  display.print("logged on serial");
  display.setCursor(4, 170);
  display.print("Sleeps in 20 s");
  display.display(false);
  display.hibernate();
}

static void logPresses(uint32_t ms) {
  const uint8_t pins[] = {26, 25, 35, 4};
  int last[4];
  for (int i = 0; i < 4; i++) { pinMode(pins[i], INPUT); last[i] = digitalRead(pins[i]); }
  uint32_t start = millis();
  while (millis() - start < ms) {
    for (int i = 0; i < 4; i++) {
      int v = digitalRead(pins[i]);
      if (v != last[i]) {
        Serial.printf("[%6lu ms] GPIO%d -> %d\n", (unsigned long)(millis() - start), pins[i], v);
        last[i] = v;
      }
    }
    delay(2);
  }
}

void setup() {
  bootCount++;
  Serial.begin(115200);
  delay(300);  // give the USB bridge a moment so the first lines are not lost
  Serial.println("\n===== WATCHY HARDWARE PROBE =====");
  esp_chip_info_t chip;
  esp_chip_info(&chip);
  Serial.printf("chip model %d rev %d cores %d, cpu %lu MHz\n", chip.model, chip.revision,
                chip.cores, (unsigned long)getCpuFrequencyMhz());
  printWakeCause();
  scanI2C();
  probePins();
  if (bootCount == 1) showPrompt();  // only redraw on cold boot to save time
  Serial.println("Logging button edges for 20 s...");
  logPresses(20000);

  // Wake on any of the four v2.0 buttons going HIGH (they have pull-downs).
  const uint64_t mask = (1ULL << 26) | (1ULL << 25) | (1ULL << 35) | (1ULL << 4);
  esp_sleep_enable_ext1_wakeup(mask, ESP_EXT1_WAKEUP_ANY_HIGH);
  Serial.println("Deep sleep: press any button to wake (watch which GPIO woke us).");
  Serial.flush();
  esp_deep_sleep_start();
}

void loop() {}
