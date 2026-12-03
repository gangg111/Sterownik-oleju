/*
 * Sterownik pompki oleju (silnik wycieraczki 12 V) sterowany wyjsciem
 * "Dmuchawa" sterownika kotla YETI.
 *
 * Plytka : Arduino Nano / Pro Mini 5 V (ATmega328P, 16 MHz)
 * Ekran  : OLED 128x64 I2C (SSD1306 0.96" lub SH1106 1.3")
 * Wejscia: enkoder z przyciskiem (KY-040), transoptor 230 V (YETI),
 *          czujnik plomienia (termostat bimetaliczny lub termopara K + MAX6675),
 *          pomiar napiecia 12 V za stykiem przekaznika.
 * Wyjscia: klucz high-side (P-MOSFET + driver TC4426, PWM 20 kHz - niesłyszalny) -> silnik
 *          pompki, przekaznik bezpieczenstwa, buzzer, diody stanu (Praca / Pompa / Awaria).
 *
 * Dawkowanie: co ustawiony INTERWAL (od poczatku dawki do poczatku nastepnej)
 * pompka podaje jedna dawke. Dawka = czas pracy silnika albo N obrotow liczonych
 * krancowka (stykiem parkowania) wycieraczki. Interwal ustawia sie enkoderem
 * bezposrednio na ekranie glownym.
 *
 * Biblioteka: U8g2 (Menedzer bibliotek Arduino: "U8g2" by oliver).
 * Opis podlaczenia: firmware/README.md
 *
 * Odpornosc na zawieszenia: watchdog 250 ms od pierwszej instrukcji, licznik restartow
 * w pamieci .noinit (3 restarty bez 10 min stabilnej pracy = blokada), pierwsza dawka po
 * starcie dopiero po pelnym interwale, timeout I2C z ponowna inicjalizacja OLED, kontrola
 * sumy ustawien w RAM, straznik maksymalnego czasu pracy pompy.
 */

#include <Arduino.h>
#include <EEPROM.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <avr/wdt.h>
#include <stddef.h>
#include "ikony_pompy.h"
#include "czcionka_pl.h"    // 6x10 z polskimi literami (tools/czcionka/generuj.sh)   // animowane ikony 24x24 (tools/ikony_pompy.py)

// ============================================================================
//  KONFIGURACJA SPRZETU - dopasuj do swojego ukladu
// ============================================================================
#define OLED_SH1106          0      // 0 = SSD1306 (0.96"), 1 = SH1106 (1.3")
#define ENC_STEPS_PER_DETENT 4      // KY-040 zwykle 4, niektore enkodery 2
#define ENC_REVERSE          0      // 1 = odwroc kierunek enkodera
#define VSENSE_RATIO         ((10.0f + 3.3f) / 3.3f)  // dzielnik 10k / 3.3k
#define V12_PRESENT          8.0f   // [V] powyzej = 12 V za przekaznikiem jest
#define CHECK_RELAY          1      // 1 = blokada gdy 12 V jest, a YETI nie zalacza
#define BUZZER_ACTIVE_HIGH   1
#define PARK_ACTIVE_LEVEL    LOW
#define SAFETY_ACTIVE_HIGH   0      // przekaznik bezpieczenstwa: 0 = modul sterowany stanem niskim (LOW),
                                    // 1 = stanem wysokim (HIGH)
#define V_MOTOR_ON           6.0f   // [V] powyzej = na silniku jest napiecie    // stan pinu krancowki w pozycji parkowania

// Piny
const uint8_t PIN_ENC_A    = 2;   // INT0
const uint8_t PIN_ENC_B    = 3;   // INT1
const uint8_t PIN_ENC_SW   = 4;
const uint8_t PIN_YETI     = 5;   // wyjscie modulu transoptora 230 V (aktywne LOW)
const uint8_t PIN_FLAME_IN = 6;   // termostat spalin NO do GND (zwarty = plomien)
const uint8_t PIN_BUZZER   = 7;
const uint8_t PIN_PARK     = 8;   // krancowka wycieraczki (31b), PCINT0
const uint8_t PIN_PUMP     = 9;   // OC1A -> NPN -> bramka P-MOSFET (HIGH = pompa)
const uint8_t PIN_TC_CS    = 10;  // MAX6675 CS
const uint8_t PIN_TC_SO    = 12;  // MAX6675 SO
const uint8_t PIN_TC_SCK   = 13;  // MAX6675 SCK
const uint8_t PIN_VSENSE   = A0;  // dzielnik z +12 V (za przekaznikiem YETI)
const uint8_t PIN_SAFETY   = A2;  // przekaznik bezpieczenstwa (w szereg z kluczem pompy)
const uint8_t PIN_MSENSE   = A6;  // dzielnik z wyjscia klucza (napiecie na silniku)
const uint8_t PIN_LED_WORK = 11;  // dioda zielona "Praca" (dioda 5 V z rezystorem, do GND)
const uint8_t PIN_LED_PUMP = A1;  // dioda zolta "Pompa"
const uint8_t PIN_LED_FAULT= A3;  // dioda czerwona "Awaria"
// OLED: A4 = SDA, A5 = SCL

// Stale czasowe
const uint16_t PWM_TOP            = 400;   // 16 MHz / (2 * 1 * 400) = 20 kHz (poza zakresem slyszenia)
const uint16_t YETI_DEBOUNCE_MS   = 150;
const uint16_t YETI_EDGE_TIMEOUT  = 40;    // brak zboczy dluzej = brak 230 V
const uint16_t RELAY_FAULT_MS     = 3000;
const uint16_t BTN_LONG_MS        = 1500;
const uint16_t DISPLAY_PERIOD_MS  = 100;   // 10 klatek/s - plynne animacje ikon
const uint16_t ANIM_STEP_MS       = 100;   // czas jednej klatki animacji
const uint16_t TC_PERIOD_MS       = 300;   // MAX6675 potrzebuje ~220 ms na pomiar
const uint8_t  TC_FAULT_COUNT     = 3;
const uint8_t  FLAME_HYST_C       = 10;
const uint32_t UI_TIMEOUT_MS      = 60000;
const uint32_t PRIME_MAX_MS       = 60000;
const uint16_t QUICK_SAVE_MS      = 3000;
const uint8_t  LW                 = 48;    // bufor linii tekstu (pelne nazwy, bez skrotow)
const uint8_t  LINE_CHARS         = 21;    // tyle znakow czcionki 6x10 miesci sie w linii (tytuly)
const uint8_t  ROW_CHARS          = 25;    // tyle znakow czcionki 5x8 miesci sie w wierszu menu
const uint8_t  ROWS               = 5;     // wierszy tekstu pod tytulem (menu: 5 pozycji)
const uint16_t MARQUEE_STEP_MS    = 300;   // przesuw napisu o 1 znak
const uint16_t MARQUEE_PAUSE_MS   = 1200;  // postoj na poczatku i na koncu napisu
const uint32_t STABLE_MS          = 600000UL; // 10 min pracy bez restartu = licznik zawieszen zerowany
const uint8_t  WDT_STREAK_LIMIT   = 3;     // tyle restartow watchdoga z rzedu = blokada
const uint32_t PUMP_MAX_ON_MS     = 32000; // dluzej niz najdluzsza dawka (30 s) = blad logiki
const uint32_t OLED_REINIT_MS     = 600000UL; // okresowe odswiezenie konfiguracji OLED (zaklocenia)
const uint32_t I2C_TIMEOUT_US     = 5000;  // zawieszona magistrala I2C nie zablokuje programu
const uint16_t CFG_CHECK_MS       = 5000;  // kontrola sumy ustawien w RAM
const uint16_t PARK_MIN_GAP_MS    = 200;   // krotszy obrot = drgania styku
const uint32_t REV_TIMEOUT_MS     = 8000;  // brak obrotu w tym czasie = blokada
const uint32_t JAM_MS             = 3000;  // praca (przeliczona na 100 % PWM) bez obrotu = zablokowana pompa
const uint32_t SAFETY_RETEST_MS   = 300000UL; // test przekaznika bezpieczenstwa takze co 5 min w pracy

// ============================================================================
//  PARAMETRY (zapisywane w EEPROM)
// ============================================================================
enum ParamId : uint8_t {
  P_INTERVAL, P_DOSE_MODE, P_SPEED, P_FLOW100, P_DOSE_TIME, P_DOSE_REVS, P_DOSE_ML,
  P_PARK_CHK, P_POWER, P_KICK,
  P_FLAME_MODE, P_FLAME_TEMP, P_IGN_TIME, P_LOSS_TIME,
  P_COUNT
};

// Napisy trzymane we Flash (PROGMEM) - ATmega328P ma tylko 2 KB RAM
struct ParamDef {
  char name[34];      // pelna nazwa (bez skrotow); za dluga przesuwa sie na ekranie
  uint16_t minV, maxV;
  uint8_t  step;      // 0 = krok zalezny od wartosci (1 / 5 / 10)
  uint8_t  dec;       // miejsca po przecinku przy wyswietlaniu
  uint16_t defV;
  char unit[4];
};

const ParamDef PARAMS[P_COUNT] PROGMEM = {
  // nazwa         min   max  krok dec domysl. jedn.
  // nazwa                           min   max  krok dec domysl. jedn.
  {"Interwał dawek",                   5, 1200,   0,  1,   60, "s"},    // 0.5 .. 120.0 s
  {"Tryb dawkowania",                  0,    2,   1,  0,    2, ""},     // czas / obroty / ciągły
  {"Prędkość pompy (ciągła)",         10,  100,   1,  0,   40, "%"},    // jak potencjometr MIN-MAX
  {"Wydajność pompy przy 100%",        0,  600,   0,  1,    0, "l/h"},  // 0 = nie zmierzono
  {"Czas jednej dawki",                1,  300,   0,  1,    5, "s"},    // 0.1 .. 30.0 s
  {"Obroty na jedną dawkę",            1,   20,   1,  0,    1, "obr"},
  {"Ilość oleju w jednej dawce",       0, 2000,   0,  2,    0, "ml"},   // 0 = nie skalibrowano
  {"Kontrola obrotu pompy",            0,    1,   1,  0,    1, ""},     // krancowka pilnuje obrotu
  {"Moc pompy",                       20,  100,   5,  0,  100, "%"},
  {"Kopnięcie przy starcie",           0, 2000, 100,  0,  200, "ms"},
  {"Czujnik płomienia",                0,    2,   1,  0,    0, ""},     // domyslnie brak (pilnuje YETI)
  {"Próg temperatury płomienia",      40,  600,   5,  0,  120, "C"},
  {"Czas na zapłon",                   1,   30,   1,  0,    5, "min"},
  {"Dopuszczalny zanik płomienia",     5,  300,   5,  0,   60, "s"},
};

enum FlameMode : uint8_t { FM_NONE, FM_THERMOSTAT, FM_THERMOCOUPLE };
const char FLAME_MODE_NAMES[][10] PROGMEM = {"brak", "termostat", "termopara"};
enum DoseMode : uint8_t { DM_TIME, DM_REVS, DM_CONT };
const char DOSE_MODE_NAMES[][9] PROGMEM = {"czas", "obroty", "ciągły"};

// odczyt pol definicji parametru z Flash
uint16_t pMin(uint8_t i)  { return pgm_read_word(&PARAMS[i].minV); }
uint16_t pMax(uint8_t i)  { return pgm_read_word(&PARAMS[i].maxV); }
uint8_t  pStep(uint8_t i) { return pgm_read_byte(&PARAMS[i].step); }
uint8_t  pDec(uint8_t i)  { return pgm_read_byte(&PARAMS[i].dec); }
uint16_t pDef(uint8_t i)  { return pgm_read_word(&PARAMS[i].defV); }
const char *pName(uint8_t i) { return PARAMS[i].name; }  // wskaznik do Flash
const char *pUnit(uint8_t i) { return PARAMS[i].unit; }  // wskaznik do Flash

struct Settings {
  uint8_t  magic;
  uint8_t  version;
  uint16_t v[P_COUNT];
  uint8_t  checksum;
};

const uint8_t CFG_MAGIC   = 0xA5;
const uint8_t CFG_VERSION = 5;   // 5: czujnik plomienia domyslnie "brak"
const int     EE_CFG      = 0;
const int     EE_LOCK     = 64;

Settings cfg;

// ============================================================================
//  STAN
// ============================================================================
enum State : uint8_t { ST_IDLE, ST_IGNITION, ST_RUN, ST_LOCKOUT };
const char STATE_NAMES[][11] PROGMEM = {"CZUWANIE", "ROZPALANIE", "PRACA", "BLOKADA"};

enum LockReason : uint8_t {
  L_NONE, L_NO_IGNITION, L_FLAME_LOSS, L_SENSOR, L_RELAY, L_PUMP, L_WATCHDOG, L_PUMP_TIME, L_MOSFET, L_SAFETY, L_COUNT
};
const char LOCK_NAMES[][40] PROGMEM = {
  "",
  "Brak zapłonu",
  "Zanik płomienia",
  "Błąd czujnika płomienia",
  "Napięcie 12 V przy wyłączonym YETI",
  "Pompa zablokowana lub krańcówka",
  "Ciągłe restarty sterownika",
  "Pompa pracowała za długo",
  "Zwarty tranzystor pompy",
  "Sklejony przekaźnik bezpieczeństwa"};

// ============================================================================
//  ODPORNOSC NA ZAWIESZENIA
//  Zmienne w sekcji .noinit nie sa zerowane przy restarcie (watchdog, przycisk RESET),
//  tylko traca wartosc przy zaniku zasilania. Dzieki temu program wie, ze restartowal
//  sie przez watchdoga i ile razy z rzedu.
// ============================================================================
uint8_t  bootFlags   __attribute__((section(".noinit")));  // MCUSR z chwili startu
uint16_t noinitMagic __attribute__((section(".noinit")));
uint8_t  wdtStreak   __attribute__((section(".noinit")));  // restarty WDT bez 10 min stabilnej pracy
uint16_t wdtTotal    __attribute__((section(".noinit")));  // restarty WDT od wlaczenia zasilania
const uint16_t NOINIT_MAGIC = 0xB007;

// Wykonywane przed main(): zapamietaj przyczyne resetu i wylacz watchdoga, zanim
// zdazy ponownie zresetowac procesor (inaczej moze powstac petla restartow).
// Optiboot ("nowy bootloader") przekazuje MCUSR w rejestrze r2.
void earlyInit() __attribute__((naked, used, section(".init3")));
void earlyInit() {
  uint8_t r2;
  __asm__ __volatile__("mov %0, r2" : "=r"(r2));
  bootFlags = MCUSR | r2;
  MCUSR = 0;
  wdt_disable();
}

State      state      = ST_IDLE;
LockReason lockReason = L_NONE;

// wejscia
volatile uint32_t yetiEdgeMs = 0;
bool     yetiOn = false, yetiRaw = false;
uint32_t yetiChangeMs = 0;
float    v12 = 0.0f;
bool     v12ok = false;
uint32_t relayFaultMs = 0;

bool     flamePresent = false;
int16_t  flueTempC = 0;
bool     flueValid = false;
uint8_t  tcFaults = 0;
uint32_t tcLastMs = 0;

// dawkowanie
volatile uint16_t parkCount = 0;   // liczba wejsc w pozycje parkowania
volatile uint32_t parkLastMs = 0;
bool     doseActive = false;
uint32_t cycleStartMs = 0;         // poczatek ostatniej dawki
uint32_t doseRunMs = 0;            // czas faktycznej pracy w biezacej dawce
uint16_t doseParkBase = 0;
uint32_t doseCount = 0;            // dawki od wlaczenia zasilania

// pompa
bool     pumpWasOn = false;
uint32_t pumpStartMs = 0;
uint8_t  pumpDuty = 0;
uint32_t ignElapsedMs = 0;
uint32_t flameLossMs = 0;
uint32_t runStartMs = 0;
uint16_t jamParkSeen = 0;     // ostatnio widziany licznik krancowki
uint32_t jamRunMs = 0;        // praca silnika bez obrotu

// UI
enum UiMode : uint8_t { UI_MAIN, UI_MENU, UI_EDIT, UI_PRIME, UI_INFO };
const uint8_t MENU_INFO  = P_COUNT;
const uint8_t MENU_PRIME = P_COUNT + 1;
const uint8_t MENU_EXIT  = P_COUNT + 2;
// Menu pokazuje tylko to, co ma znaczenie w wybranym trybie:
//  - predkosc pompy i interwal ustawia sie enkoderem na ekranie glownym -> nie ma ich w menu
//  - ustawienia dawek tylko w trybach impulsowych, wydajnosc przy 100 % tylko w ciaglym
//  - ustawienia plomienia tylko, gdy jest czujnik (prog temperatury tylko dla termopary)
bool paramVisible(uint8_t id);
uint8_t menuCount();
uint8_t menuItem(uint8_t pos);

UiMode   ui = UI_MAIN;
uint8_t  menuIdx = 0, menuTop = 0;
uint8_t  editId = 0;                              // edytowany parametr
uint16_t editVal = 0;
uint32_t uiActivityMs = 0;
uint32_t quickSaveMs = 0;
bool     quickSavePending = false;
bool     priming = false;
uint32_t primeStartMs = 0;
bool     buzzerMuted = false;
uint32_t lastDisplayMs = 0;

// enkoder
volatile int16_t encCount = 0;
volatile uint8_t encState = 0;
const int8_t ENC_TABLE[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};

// przycisk
enum BtnEvent : uint8_t { EV_NONE, EV_CLICK, EV_LONG };
struct Button {
  bool stable = false, longFired = false;
} btn;
// Przycisk obslugiwany w przerwaniu: krotkie klikniecie nie zginie, nawet gdy petla
// glowna jest chwilowo zajeta (rysowanie ekranu, zapis EEPROM, test przekaznika).
volatile bool     btnDown = false, btnReleased = false;
volatile uint32_t btnDownMs = 0, btnEdgeMs = 0, btnHeldMs = 0;
volatile uint8_t  pindLast = 0xFF;

#if OLED_SH1106
U8G2_SH1106_128X64_NONAME_1_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
#else
U8G2_SSD1306_128X64_NONAME_1_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
#endif

// ============================================================================
//  EEPROM
// ============================================================================
uint8_t calcChecksum(const Settings &s) {
  const uint8_t *p = reinterpret_cast<const uint8_t *>(&s);
  uint8_t c = 0x5A;
  for (size_t i = 0; i < offsetof(Settings, checksum); i++) c = (uint8_t)((c << 1) | (c >> 7)) ^ p[i];
  return c;
}

void loadDefaults() {
  cfg.magic = CFG_MAGIC;
  cfg.version = CFG_VERSION;
  for (uint8_t i = 0; i < P_COUNT; i++) cfg.v[i] = pDef(i);
}

void saveSettings() {
  cfg.checksum = calcChecksum(cfg);
  EEPROM.put(EE_CFG, cfg);  // put() zapisuje tylko zmienione bajty
}

void loadSettings() {
  EEPROM.get(EE_CFG, cfg);
  if (cfg.magic != CFG_MAGIC || cfg.version != CFG_VERSION || cfg.checksum != calcChecksum(cfg)) {
    loadDefaults();
    saveSettings();
  }
  for (uint8_t i = 0; i < P_COUNT; i++) cfg.v[i] = constrain(cfg.v[i], pMin(i), pMax(i));
  cfg.checksum = calcChecksum(cfg);  // suma po ewentualnym przycieciu wartosci (kontrola RAM)

  uint8_t r = EEPROM.read(EE_LOCK);
  if (r >= L_COUNT) { r = L_NONE; EEPROM.update(EE_LOCK, r); }
  lockReason = (LockReason)r;
}

void lockout(LockReason r) {
  if (lockReason != L_NONE) return;
  lockReason = r;
  state = ST_LOCKOUT;
  buzzerMuted = false;
  EEPROM.update(EE_LOCK, r);  // blokada przetrwa zanik zasilania
}

void clearLockout() {
  lockReason = L_NONE;
  jamRunMs = 0;
  wdtStreak = 0;
  state = ST_IDLE;
  relayFaultMs = 0;
  tcFaults = 0;
  EEPROM.update(EE_LOCK, L_NONE);
}

// ============================================================================
//  PRZERWANIA
// ============================================================================
void encoderIsr() {
  encState = (uint8_t)(((encState << 2) | (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B)) & 0x0F);
  encCount += ENC_TABLE[encState];
}

ISR(PCINT2_vect) {  // D4 = PCINT20 (przycisk), D5 = PCINT21 (transoptor YETI)
  uint8_t pind = PIND;
  uint8_t changed = pind ^ pindLast;
  pindLast = pind;
  uint32_t t = millis();
  if (changed & _BV(5)) yetiEdgeMs = t;
  if (changed & _BV(4)) {
    if (!(pind & _BV(4))) {                     // wcisniety (LOW)
      if (!btnDown && t - btnEdgeMs > 15) { btnDown = true; btnDownMs = t; }
    } else if (btnDown && t - btnDownMs > 20) {  // puszczony; krotsze = drgania styku
      btnDown = false;
      btnReleased = true;
      btnHeldMs = t - btnDownMs;
    }
    btnEdgeMs = t;
  }
}

ISR(PCINT0_vect) {  // D8 = PCINT0: krancowka wycieraczki
  if (digitalRead(PIN_PARK) == PARK_ACTIVE_LEVEL) {
    uint32_t t = millis();
    if (t - parkLastMs >= PARK_MIN_GAP_MS) {  // odrzuca drgania styku
      parkCount++;
      parkLastMs = t;
    }
  }
}

uint16_t readParkCount() {
  noInterrupts();
  uint16_t c = parkCount;
  interrupts();
  return c;
}

int8_t readEncoder() {
  noInterrupts();
  int16_t c = encCount;
  int8_t steps = c / ENC_STEPS_PER_DETENT;
  encCount = c % ENC_STEPS_PER_DETENT;
  interrupts();
  return ENC_REVERSE ? -steps : steps;
}

// ============================================================================
//  WYJSCIA
// ============================================================================
void pumpPwmInit() {
  digitalWrite(PIN_PUMP, LOW);
  pinMode(PIN_PUMP, OUTPUT);
  // Timer1, tryb 10: phase-correct PWM, TOP = ICR1, preskaler 1 -> 20 kHz.
  // Bramke P-MOSFET-a laduje driver TC4426 (1,5 A), wiec zbocza trwaja ~100 ns
  // i tranzystor sie nie grzeje; silnik nie piszczy (20 kHz jest poza zakresem slyszenia).
  TCCR1A = _BV(COM1A1) | _BV(WGM11);
  TCCR1B = _BV(WGM13) | _BV(CS10);
  ICR1 = PWM_TOP;
  OCR1A = 0;
}

void setPumpDuty(uint8_t pct) {
  pumpDuty = pct;
  OCR1A = (uint16_t)((uint32_t)pct * PWM_TOP / 100);
}

void setBuzzer(bool on) {
  digitalWrite(PIN_BUZZER, (on == (bool)BUZZER_ACTIVE_HIGH) ? HIGH : LOW);
}

// ============================================================================
//  WEJSCIA
// ============================================================================
void updateYeti(uint32_t now) {
  noInterrupts();
  uint32_t e = yetiEdgeMs;
  interrupts();
  // Modul z impulsami 50 Hz -> sa zbocza; modul z filtrem -> stale LOW.
  bool raw = (now - e < YETI_EDGE_TIMEOUT) || digitalRead(PIN_YETI) == LOW;
  if (raw != yetiRaw) {
    yetiRaw = raw;
    yetiChangeMs = now;
  } else if (raw != yetiOn && now - yetiChangeMs >= YETI_DEBOUNCE_MS) {
    yetiOn = raw;
  }
}

float vMotor = 0.0f;

float readMotorVolts() {
  return analogRead(PIN_MSENSE) * (5.0f / 1023.0f) * VSENSE_RATIO;
}


void updateVoltage() {
  vMotor += (readMotorVolts() - vMotor) * 0.3f;
  float raw = analogRead(PIN_VSENSE) * (5.0f / 1023.0f) * VSENSE_RATIO;
  v12 += (raw - v12) * 0.2f;
  v12ok = v12 > V12_PRESENT;
}

// Odczyt MAX6675 (programowe SPI). Zwraca false przy bledzie.
bool readThermocouple(int16_t &tempC) {
  uint16_t v = 0;
  digitalWrite(PIN_TC_SCK, LOW);
  digitalWrite(PIN_TC_CS, LOW);
  delayMicroseconds(10);
  for (int8_t i = 15; i >= 0; i--) {
    digitalWrite(PIN_TC_SCK, LOW);
    delayMicroseconds(10);
    if (digitalRead(PIN_TC_SO)) v |= (1u << i);
    digitalWrite(PIN_TC_SCK, HIGH);
    delayMicroseconds(10);
  }
  digitalWrite(PIN_TC_SCK, LOW);
  digitalWrite(PIN_TC_CS, HIGH);
  // D15 i D1 zawsze 0, D2 = 1 przy przerwanej termoparze
  if (v & 0x8006) return false;
  tempC = (int16_t)((v >> 3) / 4);
  return true;
}

void updateFlame(uint32_t now) {
  switch (cfg.v[P_FLAME_MODE]) {
    case FM_THERMOSTAT:
      flueValid = false;
      tcFaults = 0;
      flamePresent = digitalRead(PIN_FLAME_IN) == LOW;  // przerwany przewod = brak plomienia
      break;

    case FM_THERMOCOUPLE:
      if (now - tcLastMs >= TC_PERIOD_MS) {
        tcLastMs = now;
        int16_t t;
        if (readThermocouple(t)) {
          tcFaults = 0;
          flueTempC = t;
          flueValid = true;
          int16_t thr = (int16_t)cfg.v[P_FLAME_TEMP];
          if (t >= thr) flamePresent = true;
          else if (t < thr - FLAME_HYST_C) flamePresent = false;
        } else {
          flueValid = false;
          flamePresent = false;
          if (++tcFaults >= TC_FAULT_COUNT) lockout(L_SENSOR);
        }
      }
      break;

    default:
      flueValid = false;
      tcFaults = 0;
      flamePresent = false;
      break;
  }
}

BtnEvent pollButton(uint32_t) {
  noInterrupts();
  // swiezy czas odczytany razem ze stanem przycisku: gdyby uzyc czasu z poczatku petli,
  // wcisniecie zarejestrowane w przerwaniu chwile pozniej dawaloby ujemna roznice czasu,
  // ktora po "przekreceniu" licznika wygladalaby jak dlugie przytrzymanie
  uint32_t now = millis();
  // zabezpieczenie przed "zawieszonym" wcisnieciem: pin od dawna HIGH, a flaga mowi "wcisniety"
  if (btnDown && (PIND & _BV(4)) && now - btnEdgeMs > 60) btnDown = false;
  bool down = btnDown, released = btnReleased;
  uint32_t downMs = btnDownMs, heldMs = btnHeldMs;
  btnReleased = false;
  interrupts();

  btn.stable = down;
  if (released) {
    bool wasLong = btn.longFired;
    btn.longFired = false;
    if (!wasLong && heldMs < BTN_LONG_MS) return EV_CLICK;
    return EV_NONE;
  }
  if (down && !btn.longFired && now - downMs >= BTN_LONG_MS) {
    btn.longFired = true;
    return EV_LONG;
  }
  return EV_NONE;
}

// ============================================================================
//  LOGIKA
// ============================================================================
bool contMode() { return cfg.v[P_DOSE_MODE] == DM_CONT; }

bool paramVisible(uint8_t id) {
  uint8_t m = cfg.v[P_DOSE_MODE], f = cfg.v[P_FLAME_MODE];
  switch (id) {
    case P_INTERVAL: case P_SPEED:  return false;               // enkoder na ekranie glownym
    case P_FLOW100:                 return m == DM_CONT;
    case P_DOSE_TIME:               return m == DM_TIME;
    case P_DOSE_REVS:               return m == DM_REVS;
    case P_DOSE_ML: case P_POWER:   return m != DM_CONT;
    case P_FLAME_TEMP:              return f == FM_THERMOCOUPLE;
    case P_IGN_TIME: case P_LOSS_TIME: return f != FM_NONE;
    default:                        return true;
  }
}

uint8_t menuCount() {                       // widoczne parametry + Informacje, Odpowietrzanie, Wyjscie
  uint8_t n = 3;
  for (uint8_t id = 0; id < P_COUNT; id++) if (paramVisible(id)) n++;
  return n;
}

// pozycja na liscie menu -> numer parametru albo MENU_INFO / MENU_PRIME / MENU_EXIT
uint8_t menuItem(uint8_t pos) {
  for (uint8_t id = 0; id < P_COUNT; id++)
    if (paramVisible(id) && pos-- == 0) return id;
  return P_COUNT + pos;
}

uint16_t effectivePower() {
  // podczas edycji zmiana dziala od razu - wygodne przy regulacji palnika
  uint8_t id = contMode() ? P_SPEED : P_POWER;
  if (ui == UI_EDIT && editId == id) return editVal;
  return cfg.v[id];
}

uint32_t intervalMs() {
  uint16_t v = (ui == UI_EDIT && editId == P_INTERVAL) ? editVal : cfg.v[P_INTERVAL];
  return (uint32_t)v * 100UL;
}

void resetCycle(uint32_t now) {
  doseActive = false;
  // pierwsza dawka dopiero po pelnym interwale: restart sterownika (np. przez watchdoga)
  // nie moze dawac dodatkowej dawki oleju przy kazdym uruchomieniu
  cycleStartMs = now;
  ignElapsedMs = 0;
  flameLossMs = 0;
  runStartMs = now;
}

// Zwraca true, gdy pompka ma teraz pracowac.
bool updateDosing(uint32_t now, uint32_t dt) {
  // Praca ciagla (jak potencjometr w fabrycznym zestawie): pompa kreci sie bez przerw,
  // ilosc oleju ustawia predkosc (PWM). Pompa zebata podaje olej proporcjonalnie do obrotow.
  if (contMode()) {
    doseActive = true;
    return true;
  }
  if (!doseActive && now - cycleStartMs >= intervalMs()) {
    doseActive = true;
    cycleStartMs = now;
    doseRunMs = 0;
    doseParkBase = readParkCount();
  }
  if (!doseActive) return false;

  if (v12ok) doseRunMs += dt;  // przy braku 12 V dawka czeka, a nie "przepada"

  if (cfg.v[P_DOSE_MODE] == DM_REVS) {
    uint16_t revs = readParkCount() - doseParkBase;
    if (revs >= cfg.v[P_DOSE_REVS]) {
      doseActive = false;
      doseCount++;
      return false;
    }
    // silnik pracuje, a krancowka nie daje obrotu = zablokowana pompa / zerwany przewod
    if (doseRunMs > (uint32_t)(revs + 1) * REV_TIMEOUT_MS) lockout(L_PUMP);
  } else if (doseRunMs >= (uint32_t)cfg.v[P_DOSE_TIME] * 100UL) {
    doseActive = false;
    doseCount++;
    return false;
  }
  return true;
}

void updateState(uint32_t now, uint32_t dt) {
#if CHECK_RELAY
  // 12 V za stykiem przy wylaczonym YETI = sklejony styk lub zle podlaczenie
  if (!yetiOn && v12ok) {
    relayFaultMs += dt;
    if (relayFaultMs >= RELAY_FAULT_MS) lockout(L_RELAY);
  } else {
    relayFaultMs = 0;
  }
#endif

  if (lockReason != L_NONE) { state = ST_LOCKOUT; return; }
  if (!yetiOn) { state = ST_IDLE; return; }

  bool useFlame = cfg.v[P_FLAME_MODE] != FM_NONE;

  switch (state) {
    case ST_IDLE:
    case ST_LOCKOUT:
      resetCycle(now);
      state = (!useFlame || flamePresent) ? ST_RUN : ST_IGNITION;
      break;

    case ST_IGNITION:
      if (!useFlame || flamePresent) {
        state = ST_RUN;
        flameLossMs = 0;
        break;
      }
      if (v12ok) ignElapsedMs += dt;  // liczy sie tylko czas, gdy pompka ma zasilanie
      if (ignElapsedMs >= (uint32_t)cfg.v[P_IGN_TIME] * 60000UL) lockout(L_NO_IGNITION);
      break;

    case ST_RUN:
      if (useFlame && !flamePresent) {
        flameLossMs += dt;
        if (flameLossMs >= (uint32_t)cfg.v[P_LOSS_TIME] * 1000UL) lockout(L_FLAME_LOSS);
      } else {
        flameLossMs = 0;
      }
      break;
  }
}

// ============================================================================
//  DRUGI KANAL BEZPIECZENSTWA
//  12 V do silnika idzie przez: przekaznik YETI -> PRZEKAZNIK BEZPIECZENSTWA -> klucz (MOSFET).
//  - Przekaznik bezpieczenstwa jest zamkniety tylko w pracy, bez blokady i po udanym tescie.
//    Zawieszenie/reset Arduino = pin w stanie wysokiej impedancji = przekaznik otwarty.
//  - Test przed kazdym uruchomieniem: przekaznik otwarty, klucz na chwile zalaczony -> na silniku
//    musi byc 0 V. Napiecie = sklejony styk przekaznika -> blokada (pompa nie ruszy).
//  - W pracy: klucz wylaczony, a na silniku napiecie = zwarty tranzystor -> otwarcie przekaznika
//    i blokada. Najczestsza awaria tranzystora (zwarcie) nie konczy sie ciaglym podawaniem oleju.
// ============================================================================
bool     safetyOn = false, safetyTested = false;
uint32_t lastSafetyTestMs = 0;
uint32_t mosfetFaultMs = 0;

void setSafety(bool on) {
  safetyOn = on;
  digitalWrite(PIN_SAFETY, (on == (bool)SAFETY_ACTIVE_HIGH) ? HIGH : LOW);
}


// Test styku przekaznika bezpieczenstwa (blokujacy, ~250 ms, z karmieniem watchdoga):
// przekaznik otwarty, klucz zalaczony -> na silniku musi byc 0 V.
bool safetyRelayTest() {
  setSafety(false);
  setPumpDuty(0);
  delay(60);                       // czas na odpadniecie styku
  wdt_reset();
  setPumpDuty(100);
  delay(60);
  float vmax = 0;
  for (uint8_t i = 0; i < 8; i++) {  // 8 pomiarow w ciagu ~40 ms
    float v = readMotorVolts();
    if (v > vmax) vmax = v;
    delay(5);
  }
  setPumpDuty(0);
  wdt_reset();
  delay(60);                       // wybieg silnika, gdyby jednak ruszyl
  wdt_reset();
  vMotor = 0;
  return vmax < V_MOTOR_ON;
}

// true = kanal bezpieczenstwa pozwala na prace pompy; w trakcie testu sam steruje kluczem
bool updateSafety(uint32_t now, uint32_t dt, bool wantPower) {
  (void)now;
  if (lockReason != L_NONE || !wantPower) {
    setSafety(false);
    safetyTested = false;
    mosfetFaultMs = 0;
    return false;
  }
  if (!safetyTested) {
    setSafety(false);
    setPumpDuty(0);
    if (!v12ok) return false;                 // test tylko przy obecnym 12 V
    if (!safetyRelayTest()) { lockout(L_SAFETY); return false; }
    safetyTested = true;
    lastSafetyTestMs = millis();
    setSafety(true);
    return false;                             // pompa od nastepnego obiegu petli
  }
  // co 5 min w pracy powtorz test styku (sklejenie w trakcie pracy nie moze czekac do jutra);
  // tylko w przerwie miedzy dawkami, gdy do nastepnej zostalo > 0,6 s
  // (w pracy ciaglej: krotka przerwa ~0,5 s, w ktorej sprawdzany jest tez tranzystor:
  //  klucz wylaczony przy zamknietym przekazniku -> na silniku musi byc 0 V)
  if (!priming && now - lastSafetyTestMs >= SAFETY_RETEST_MS) {
    bool cont = contMode();
    if (cont || (!doseActive && pumpDuty == 0 && (now - cycleStartMs) + 600 < intervalMs())) {
      if (cont) {
        setPumpDuty(0);
        delay(120);                    // wybieg silnika (przekladnia slimakowa staje szybko)
        wdt_reset();
        delay(80);
        wdt_reset();
        if (readMotorVolts() > V_MOTOR_ON) { setSafety(false); lockout(L_MOSFET); return false; }
        pumpWasOn = false;             // po przerwie znowu kopniecie przy starcie
      }
      if (!safetyRelayTest()) { lockout(L_SAFETY); return false; }
      lastSafetyTestMs = millis();
    }
  }
  setSafety(true);
  if (pumpDuty == 0 && vMotor > V_MOTOR_ON) {
    mosfetFaultMs += dt;
    if (mosfetFaultMs >= 300) { setSafety(false); lockout(L_MOSFET); return false; }
  } else {
    mosfetFaultMs = 0;
  }
  return true;
}

void updatePump(uint32_t now, uint32_t dt) {
  bool cycling = state == ST_IGNITION || state == ST_RUN;
  if (!updateSafety(now, dt, cycling || ui == UI_PRIME)) {
    setPumpDuty(0);
    pumpWasOn = false;
    doseActive = false;
    return;
  }
  bool run = false;
  if (priming) {
    run = true;
  } else if (cycling) {
    run = updateDosing(now, dt);
  } else {
    doseActive = false;
  }
  run = run && v12ok;

  if (!run) {
    pumpWasOn = false;
    setPumpDuty(0);
    return;
  }
  if (!pumpWasOn) {
    pumpWasOn = true;
    pumpStartMs = now;
  }
  // niezalezny straznik: pojedyncze zalaczenie pompy nigdy nie trwa dluzej niz najdluzsza
  // dawka; dluzej = uszkodzony stan programu (np. zaklocenia w RAM) -> twarde zatrzymanie
  if (!priming && !contMode() && now - pumpStartMs > PUMP_MAX_ON_MS) {
    setPumpDuty(0);
    lockout(L_PUMP_TIME);
    return;
  }
  // "kopniecie": pelna moc na starcie, zeby ruszyc zimny olej / zatarty silnik
  setPumpDuty(now - pumpStartMs < cfg.v[P_KICK] ? 100 : (uint8_t)effectivePower());

  // Zablokowana pompa (w kazdym trybie dawki): silnik ma prad, a krancowka nie zglasza obrotu.
  // Czas pracy liczony z wagi PWM (wolniej = dluzej na obrot), sumowany przez kolejne dawki.
  // Zablokowany silnik bierze 15-20 A i grzeje sie - trzeba go zatrzymac.
  if (cfg.v[P_PARK_CHK]) {
    uint16_t pc = readParkCount();
    if (pc != jamParkSeen) {
      jamParkSeen = pc;
      jamRunMs = 0;
    } else {
      jamRunMs += dt * pumpDuty / 100;
      if (jamRunMs > JAM_MS) {
        setPumpDuty(0);
        lockout(L_PUMP);
      }
    }
  }
}

void updateBuzzer(uint32_t now) {
  bool on = false;
  if (state == ST_LOCKOUT && !buzzerMuted) on = (now % 2000) < 400;
  setBuzzer(on);
}

// Diody stanu. Zielona miga zawsze (bicie serca programu): bez sygnalu YETI krotki blysk co 1 s,
// z sygnalem YETI swieci z krotka przerwa co 1 s - zamarzniety stan diody = zawieszony program.
// Zolta = pompa pracuje. Czerwona = blokada (miga z buzzerem, po wyciszeniu swieci stale).
void updateLeds(uint32_t now) {
  bool blip = (now % 1000) < 100;
  digitalWrite(PIN_LED_WORK, (yetiOn ? !blip : blip) ? HIGH : LOW);
  digitalWrite(PIN_LED_PUMP, pumpDuty > 0 ? HIGH : LOW);
  bool fault = state == ST_LOCKOUT && (buzzerMuted || (now % 2000) < 400);
  digitalWrite(PIN_LED_FAULT, fault ? HIGH : LOW);
}

// ============================================================================
//  INTERFEJS
// ============================================================================
// krok zalezny od wartosci: drobny przy malych wartosciach, wiekszy przy duzych
uint8_t autoStep(uint16_t v, bool up) {
  if (v < 100 || (v == 100 && !up)) return 1;
  if (v < 300 || (v == 300 && !up)) return 5;
  return 10;
}

uint16_t clampStep(uint8_t id, uint16_t val, int8_t delta) {
  int32_t n = val;
  uint8_t st = pStep(id);
  if (st) {
    n += (int32_t)delta * st;
  } else {
    for (int8_t i = 0; i < abs(delta); i++) n += delta > 0 ? autoStep(n, true) : -(int16_t)autoStep(n, false);
  }
  return (uint16_t)constrain(n, (int32_t)pMin(id), (int32_t)pMax(id));
}

void handleUi(uint32_t now) {
  int8_t d = readEncoder();
  BtnEvent ev = pollButton(now);
  if (d != 0 || ev != EV_NONE) uiActivityMs = now;

  if (ui != UI_MAIN && now - uiActivityMs > UI_TIMEOUT_MS && !btn.stable) ui = UI_MAIN;

  switch (ui) {
    case UI_MAIN:
      if (d != 0) {  // regulacja z ekranu glownego: predkosc (ciagly) albo interwal dawek
        uint8_t id = contMode() ? P_SPEED : P_INTERVAL;
        cfg.v[id] = clampStep(id, cfg.v[id], d);
        quickSavePending = true;
        quickSaveMs = now;
      }
      if (ev == EV_CLICK) {
        if (state == ST_LOCKOUT && !buzzerMuted) {
          buzzerMuted = true;
        } else {
          ui = UI_MENU;
          menuIdx = 0;
          menuTop = 0;
        }
      } else if (ev == EV_LONG && state == ST_LOCKOUT) {
        clearLockout();
      }
      break;

    case UI_MENU:
      if (d != 0) menuIdx = (uint8_t)constrain((int)menuIdx + d, 0, menuCount() - 1);
      if (ev == EV_CLICK) {
        uint8_t it = menuItem(menuIdx);
        if (it < P_COUNT) {
          editId = it;
          editVal = cfg.v[it];
          ui = UI_EDIT;
        } else if (it == MENU_PRIME) {
          ui = UI_PRIME;
        } else if (it == MENU_INFO) {
          ui = UI_INFO;
        } else {
          ui = UI_MAIN;
        }
      } else if (ev == EV_LONG) {
        ui = UI_MAIN;
      }
      break;

    case UI_EDIT:
      if (d != 0) editVal = clampStep(editId, editVal, d);
      if (ev == EV_CLICK) {
        cfg.v[editId] = editVal;
        saveSettings();
        ui = UI_MENU;
      } else if (ev == EV_LONG) {
        ui = UI_MENU;  // anuluj
      }
      break;

    case UI_PRIME:
      if (d != 0) ui = UI_MENU;
      break;

    case UI_INFO:
      if (d != 0 || ev != EV_NONE) ui = UI_MENU;
      break;
  }

  // odpowietrzanie: pompa pracuje tylko gdy przycisk jest trzymany
  bool wantPrime = (ui == UI_PRIME) && btn.stable;
  if (wantPrime && !priming) primeStartMs = now;
  priming = wantPrime && (now - primeStartMs < PRIME_MAX_MS);

  if (quickSavePending && now - quickSaveMs >= QUICK_SAVE_MS) {
    quickSavePending = false;
    saveSettings();
  }

  // lista mogla sie skrocic (zmiana trybu) - nie wychodz poza nia
  if (menuIdx >= menuCount()) menuIdx = menuCount() - 1;
  // przewijanie listy menu (ROWS widocznych pozycji)
  if (menuIdx < menuTop) menuTop = menuIdx;
  if (menuIdx >= menuTop + ROWS) menuTop = menuIdx - (ROWS - 1);
}

void formatFixed(uint16_t val, uint8_t dec, char *buf, size_t len) {
  if (dec == 1) snprintf_P(buf, len, PSTR("%u.%u"), val / 10, val % 10);
  else if (dec == 2) snprintf_P(buf, len, PSTR("%u.%02u"), val / 100, val % 100);
  else snprintf_P(buf, len, PSTR("%u"), val);
}

void formatValue(uint8_t id, uint16_t val, char *buf, size_t len) {
  if (id == P_FLAME_MODE) {
    snprintf_P(buf, len, PSTR("%S"), FLAME_MODE_NAMES[val]);
  } else if (id == P_PARK_CHK) {
    snprintf_P(buf, len, val ? PSTR("tak") : PSTR("nie"));
  } else if (id == P_DOSE_MODE) {
    snprintf_P(buf, len, PSTR("%S"), DOSE_MODE_NAMES[val]);
  } else if (id == P_DOSE_ML && val == 0) {
    snprintf_P(buf, len, PSTR("brak"));
  } else {
    char n[10];
    formatFixed(val, pDec(id), n, sizeof n);
    snprintf_P(buf, len, PSTR("%s%S"), n, pUnit(id));
  }
}

// przeplyw w setnych l/h; 0 gdy dawka nieskalibrowana
uint16_t flowLph100() {
  // ml/h = ml_dawki * 3600 / interwal_s  ->  (ml*100) * 36 / (interwal*10) = l/h * 100
  return (uint16_t)((uint32_t)cfg.v[P_DOSE_ML] * 36UL / cfg.v[P_INTERVAL]);
}

void formatDuration(uint32_t ms, char *buf, size_t len) {
  uint32_t s = ms / 1000;
  snprintf_P(buf, len, PSTR("%lu:%02lu:%02lu"), s / 3600, (s / 60) % 60, s % 60);
}

void formatV12(char *buf, size_t len) {
  int t = (int)(v12 * 10.0f + 0.5f);
  if (t < 0) t = 0;
  snprintf_P(buf, len, PSTR("%d.%dV"), t / 10, t % 10);
}

// ============================================================================
//  EKRAN: rysowanie bez blokowania petli
//  U8g2 w trybie stron rysuje ekran w 8 paskach po 8 wierszy. Zamiast rysowac cala klatke
//  naraz (~100 ms z duza czcionka), program przygotowuje dane klatki (Frame), a potem
//  rysuje JEDEN pasek na obieg petli (~12 ms). Petla glowna nigdy nie stoi dluzej.
// ============================================================================
enum FrameKind : uint8_t { FK_LINES, FK_MAIN, FK_EDIT };
struct Frame {
  FrameKind kind;
  char title[44];
  char l[ROWS][LW];
  uint8_t off[ROWS];
  uint8_t n;
  int8_t hl;
  char st[12], fl[10], big[10], info[24], val[16], foot[44];
  uint8_t flX, bigX, valX, bar, dropF, crankF;
  bool cont;
} fr;
bool rendering = false;

void drawStrP(uint8_t x, uint8_t y, const char *p) {
  char b[48];
  strncpy_P(b, p, sizeof b - 1);
  b[sizeof b - 1] = '\0';
  oled.drawUTF8(x, y, b);
}

// title: napis we Flash (PSTR / PROGMEM)
// Napis "plywajacy": tekst dluzszy niz okno przesuwa sie znak po znaku, z postojem na
// poczatku i na koncu. Zwraca indeks pierwszego widocznego znaku.
uint8_t marqueeStart(uint8_t len, uint8_t win) {
  if (len <= win) return 0;
  uint8_t steps = len - win;
  uint32_t cycle = 2UL * MARQUEE_PAUSE_MS + (uint32_t)steps * MARQUEE_STEP_MS;
  uint32_t t = millis() % cycle;
  if (t < MARQUEE_PAUSE_MS) return 0;
  t -= MARQUEE_PAUSE_MS;
  return t < (uint32_t)steps * MARQUEE_STEP_MS ? t / MARQUEE_STEP_MS : steps;
}

// Teksty sa w UTF-8 (polskie litery = 2 bajty), wiec liczymy znaki, a nie bajty.
uint8_t u8len(const char *t) {
  uint8_t n = 0;
  for (; *t; t++) if ((*t & 0xC0) != 0x80) n++;
  return n;
}
const char *u8skip(const char *t, uint8_t k) {
  while (*t && k--) {
    t++;
    while ((*t & 0xC0) == 0x80) t++;
  }
  return t;
}

// kopiuje widoczny fragment tekstu (okno win znakow) do dst o rozmiarze cap bajtow
void marqueeCopy(char *dst, const char *src, uint8_t win, uint8_t cap) {
  const char *a = u8skip(src, marqueeStart(u8len(src), win));
  uint8_t n = u8skip(a, win) - a;
  if (n > cap - 1) n = cap - 1;
  memcpy(dst, a, n);
  dst[n] = '\0';
}

// Wiersze tekstu sa skladane od razu w fr.l (bez kopii na stosie - RAM Nano to 2 KB).
// Tu ustawiany jest tylko tytul i przesuniecie "plywajacego" napisu dla kazdego wiersza.
void drawLines(const char *title, char lines[][LW], uint8_t n, int8_t highlight) {
  (void)lines;                                   // == fr.l
  fr.kind = FK_LINES;
  strncpy_P(fr.title, title, sizeof fr.title - 1);   // tytuly sa krotkie (ASCII)
  fr.title[sizeof fr.title - 1] = '\0';
  for (uint8_t i = 0; i < n; i++)
    fr.off[i] = u8skip(fr.l[i], marqueeStart(u8len(fr.l[i]), ROW_CHARS)) - fr.l[i];
  fr.n = n;
  fr.hl = highlight;
}

void renderLines() {
  oled.setFont(u8g2_font_6x10_pl);               // tytul wiekszy
  oled.drawUTF8(0, 9, fr.title);
  oled.drawHLine(0, 12, 128);
  oled.setFont(u8g2_font_5x8_pl);                // wiersze mniejsze: 5 pozycji, 25 znakow
  for (uint8_t i = 0; i < fr.n; i++) {
    uint8_t y = 22 + i * 9;
    if ((int8_t)i == fr.hl) {
      oled.drawBox(0, y - 7, 128, 9);
      oled.setDrawColor(0);
      oled.drawUTF8(2, y, fr.l[i] + fr.off[i]);
      oled.setDrawColor(1);
    } else {
      oled.drawUTF8(2, y, fr.l[i] + fr.off[i]);
    }
  }
}

void drawMain(uint32_t now) {
  char big[10], info[24];

  if (state == ST_LOCKOUT) {
    char (*l)[LW] = fr.l;
    snprintf_P(l[0], LW, PSTR("%S"), LOCK_NAMES[lockReason]);  // dlugi opis sie przesuwa
    snprintf_P(l[1], LW, PSTR("Pompa zatrzymana"));
    snprintf_P(l[2], LW, PSTR("Przytrzymaj przycisk"));
    snprintf_P(l[3], LW, PSTR("aby skasować"));
    drawLines(PSTR("!! BLOKADA !!"), l, 4, -1);
    return;
  }

  // gorna linia: stan + plomien
  char st[12], fl[10];
  if (state != ST_IDLE && !v12ok) strcpy_P(st, PSTR("BRAK 12V"));
  else strcpy_P(st, STATE_NAMES[state]);
  switch (cfg.v[P_FLAME_MODE]) {
    case FM_THERMOCOUPLE:
      if (flueValid) snprintf_P(fl, sizeof fl, PSTR("%dC"), flueTempC);
      else strcpy_P(fl, PSTR("czujn?"));
      break;
    case FM_THERMOSTAT: strcpy_P(fl, flamePresent ? PSTR("płom.") : PSTR("brak")); break;
    default:            strcpy_P(fl, PSTR("!płom")); break;  // brak kontroli plomienia
  }

  // duza liczba: predkosc pompy [%] (tryb ciagly) albo interwal dawek [s]
  bool cont = contMode();
  uint16_t iv = cfg.v[P_INTERVAL];
  if (cont) formatFixed(effectivePower(), 0, big, sizeof big);
  else formatFixed(iv, 1, big, sizeof big);

  // dolna linia
  if (state == ST_IGNITION) {
    char b[12];
    uint32_t lim = (uint32_t)cfg.v[P_IGN_TIME] * 60000UL;
    formatDuration(lim > ignElapsedMs ? lim - ignElapsedMs : 0, b, sizeof b);
    snprintf_P(info, sizeof info, PSTR("Zapłon: %s"), b);
  } else if (state == ST_RUN && flameLossMs > 0) {
    snprintf_P(info, sizeof info, PSTR("Bez płomienia %lu s"), flameLossMs / 1000);
  } else if (cont) {
    // l/h ~ wydajnosc przy 100 % * predkosc (pompa zebata: liniowo, przy malych obrotach mniej)
    uint16_t lph = (uint16_t)((uint32_t)cfg.v[P_FLOW100] * effectivePower() / 10);
    if (lph) snprintf_P(info, sizeof info, PSTR("ok. %u.%02u l/h"), lph / 100, lph % 100);
    else snprintf_P(info, sizeof info, PSTR("praca ciągła"));
  } else {
    // dawek na minute z jednym miejscem po przecinku: 600 / interwal[0.1s]
    uint16_t dpm10 = (uint16_t)(6000UL / iv);
    uint16_t lph = flowLph100();
    if (lph) snprintf_P(info, sizeof info, PSTR("%u.%u/min %u.%02ul/h"), dpm10 / 10, dpm10 % 10, lph / 100, lph % 100);
    else snprintf_P(info, sizeof info, PSTR("%u.%u dawek/min"), dpm10 / 10, dpm10 % 10);
  }

  // pasek postepu do nastepnej dawki
  uint8_t bar = 0;
  if (state == ST_RUN || state == ST_IGNITION) {
    uint32_t iMs = intervalMs(), el = now - cycleStartMs;
    if (cont) bar = (uint8_t)(effectivePower() * 128UL / 100);
    else bar = doseActive ? 128 : (uint8_t)(min(el, iMs) * 128UL / iMs);
  }

  bool cycling = (state == ST_RUN || state == ST_IGNITION);

  // Ikona 2 (kropla) = dawkowanie: pelna animacja 8 klatek w petli (kropla rosnie, spada,
  // rozprysk, fala), 150 ms na klatke - tak jak w podgladzie docs/ikony/ikony_pompy.gif.
  // Bez pracy (YETI wylaczone, blokada) stoi pusta miseczka.
  uint8_t dropF = IKONA_KROPLA_KLATKI - 1;
  if (cycling) dropF = (now / 150) % IKONA_KROPLA_KLATKI;

  // Ikona 5 (korba) = praca pompy: szybko, gdy silnik podaje olej (10 kl/s),
  // wolno w przerwie miedzy dawkami (3 kl/s), stoi gdy pompa nie pracuje.
  static uint8_t crankF = 0;
  static uint32_t crankMs = 0;
  uint16_t crankStep = pumpDuty > 0 ? ANIM_STEP_MS : (cycling ? 3 * ANIM_STEP_MS : 0);
  if (crankStep && now - crankMs >= crankStep) {
    crankMs = now;
    crankF = (crankF + 1) % IKONA_KORBA_KLATKI;
  }

  fr.kind = FK_MAIN;
  strcpy(fr.st, st);
  strcpy(fr.fl, fl);
  strcpy(fr.big, big);
  strcpy(fr.info, info);
  oled.setFont(u8g2_font_6x10_pl);
  fr.flX = 100 - oled.getUTF8Width(fl);
  oled.setFont(u8g2_font_logisoso24_tn);
  fr.bigX = 100 - oled.getStrWidth(big);
  fr.bar = bar;
  fr.cont = cont;
  fr.dropF = dropF;
  fr.crankF = crankF;
}

void renderMain() {
  // gorny pasek: stan po lewej, plomien do x=100; prawy gorny rog = ikona pracy pompy
  oled.setFont(u8g2_font_6x10_pl);
  oled.drawUTF8(0, 9, fr.st);
  oled.drawUTF8(fr.flX, 9, fr.fl);
  oled.drawHLine(0, 11, 101);
  oled.drawXBMP(104, 0, IKONA_W, IKONA_H, IKONA_KORBA[fr.crankF]);
  // lewa strona: ikona dawkowania + podpis
  oled.drawXBMP(0, 14, IKONA_W, IKONA_H, IKONA_KROPLA[fr.dropF]);
  drawStrP(0, 47, fr.cont ? PSTR("MOC") : PSTR("DAWKA"));
  // srodek: interwal (do x=100, zeby nie wchodzic pod ikone w rogu)
  oled.setFont(u8g2_font_logisoso24_tn);
  oled.drawStr(fr.bigX, 46, fr.big);
  oled.setFont(u8g2_font_10x20_pl);
  drawStrP(104, 46, fr.cont ? PSTR("%") : PSTR("s"));
  oled.setFont(u8g2_font_6x10_pl);
  oled.drawUTF8(0, 56, fr.info);
  oled.drawFrame(0, 59, 128, 5);
  if (fr.bar) oled.drawBox(0, 59, fr.bar, 5);
}

void drawInfo(uint32_t now) {
  char (*l)[LW] = fr.l;
  char a[12], b[12];
  formatV12(a, sizeof a);
  snprintf_P(l[0], LW, PSTR("YETI: %S, zasilanie 12 V: %s"), yetiOn ? PSTR("załączony") : PSTR("wyłączony"),
             v12ok ? a : "brak");
  if (state == ST_RUN) formatDuration(now - runStartMs, b, sizeof b);
  else strcpy_P(b, PSTR("-"));
  snprintf_P(l[1], LW, PSTR("Czas pracy: %s"), b);
  uint32_t ml = doseCount * cfg.v[P_DOSE_ML] / 100;  // ml podane od wlaczenia
  if (cfg.v[P_DOSE_ML]) snprintf_P(l[2], LW, PSTR("Dawek: %lu, oleju: %lu.%lu litra"), doseCount, ml / 1000, (ml / 100) % 10);
  else snprintf_P(l[2], LW, PSTR("Dawek: %lu"), doseCount);
  snprintf_P(l[3], LW, PSTR("Krańcówka: %S, restarty: %u"),
             digitalRead(PIN_PARK) == PARK_ACTIVE_LEVEL ? PSTR("parkowanie") : PSTR("-"), wdtTotal);
  drawLines(PSTR("INFORMACJE"), l, 4, -1);
}

void drawMenu() {
  char (*l)[LW] = fr.l;
  char val[12];
  for (uint8_t i = 0; i < ROWS; i++) {
    uint8_t pos = menuTop + i;
    uint8_t idx = pos < menuCount() ? menuItem(pos) : 0xFF;
    if (idx < P_COUNT) {
      formatValue(idx, cfg.v[idx], val, sizeof val);
      char name[sizeof(PARAMS[0].name)], vis[44];
      strcpy_P(name, pName(idx));
      uint8_t win = ROW_CHARS - 1 - strlen(val);    // miejsce na nazwe obok wartosci
      marqueeCopy(vis, name, win, sizeof vis);
      uint8_t k = strlen(vis);
      memcpy(l[i], vis, k);
      for (uint8_t c = u8len(vis); c < win; c++) l[i][k++] = ' ';  // dopelnienie do szerokosci okna
      l[i][k++] = ' ';
      strcpy(l[i] + k, val);
    } else if (idx == MENU_INFO) {
      snprintf_P(l[i], LW, PSTR("Informacje"));
    } else if (idx == MENU_PRIME) {
      snprintf_P(l[i], LW, PSTR("Odpowietrzanie"));
    } else if (idx == MENU_EXIT) {
      snprintf_P(l[i], LW, PSTR("<< Wyjście"));
    } else {
      l[i][0] = '\0';
    }
  }
  drawLines(PSTR("USTAWIENIA"), l, ROWS, (int8_t)(menuIdx - menuTop));
}

void drawEdit() {
  fr.kind = FK_EDIT;
  formatValue(editId, editVal, fr.val, sizeof fr.val);
  char name[sizeof(PARAMS[0].name)];
  strcpy_P(name, pName(editId));
  marqueeCopy(fr.title, name, LINE_CHARS, sizeof fr.title);
  char foot[44];
  strcpy_P(foot, PSTR("klik = zapisz, przytrzymanie = anuluj"));
  marqueeCopy(fr.foot, foot, ROW_CHARS, sizeof fr.foot);
  oled.setFont(u8g2_font_10x20_pl);
  fr.valX = (128 - oled.getUTF8Width(fr.val)) / 2;
}

void renderEdit() {
  oled.setFont(u8g2_font_6x10_pl);
  oled.drawUTF8(0, 9, fr.title);
  oled.drawHLine(0, 12, 128);
  oled.setFont(u8g2_font_5x8_pl);
  oled.drawUTF8(0, 63, fr.foot);
  oled.setFont(u8g2_font_10x20_pl);
  oled.drawUTF8(fr.valX, 40, fr.val);
}

void renderFrame() {
  switch (fr.kind) {
    case FK_LINES: renderLines(); break;
    case FK_MAIN:  renderMain(); break;
    case FK_EDIT:  renderEdit(); break;
  }
}

void drawPrime() {
  char (*l)[LW] = fr.l;
  char a[12];
  formatV12(a, sizeof a);
  snprintf_P(l[0], LW, PSTR("Trzymaj przycisk ="));
  snprintf_P(l[1], LW, PSTR("pompowanie (najwyżej 60 s)"));
  if (!v12ok) snprintf_P(l[2], LW, PSTR("Brak 12 V - czy YETI jest wyłączony?"));
  else snprintf_P(l[2], LW, PSTR("%S, zasilanie 12 V: %s"), priming ? PSTR("POMPUJE") : PSTR("stoi"), a);
  snprintf_P(l[3], LW, PSTR("Obrót pokrętła = wyjście"));
  drawLines(PSTR("ODPOWIETRZANIE"), l, 4, priming ? 2 : -1);
}

void oledInit() {
  oled.setBusClock(400000);
  // begin() = Wire.begin() + impuls resetu i czekanie na sterownik OLED (~200 ms),
  // wiec na ten czas watchdog dostaje 1 s, potem wraca do 250 ms
  wdt_enable(WDTO_1S);
  oled.begin();
  wdt_enable(WDTO_250MS);
  Wire.setWireTimeout(I2C_TIMEOUT_US, true); // przy zawieszeniu I2C: przerwij i zresetuj TWI
  Wire.clearWireTimeoutFlag();
}

void updateDisplay(uint32_t now) {
  static uint32_t lastReinitMs = 0;
  if (rendering) {                 // dokoncz biezaca klatke: jeden pasek na obieg petli
    renderFrame();
    rendering = oled.nextPage();
    return;
  }
  if (now - lastDisplayMs < DISPLAY_PERIOD_MS) return;
  lastDisplayMs = now;
  // blad magistrali I2C (zaklocenia od silnika / 230 V) albo okresowo: ponowna konfiguracja
  // OLED - zaklocenie potrafi rozkonfigurowac sterownik ekranu bez zadnego bledu na I2C
  // (tylko gdy pompa stoi - inicjalizacja trwa ~200 ms i nie moze wydluzac dawki)
  if (pumpDuty == 0 && (Wire.getWireTimeoutFlag() || now - lastReinitMs >= OLED_REINIT_MS)) {
    lastReinitMs = now;
    oledInit();
  }
  switch (ui) {
    case UI_MAIN:  drawMain(now); break;
    case UI_MENU:  drawMenu(); break;
    case UI_EDIT:  drawEdit(); break;
    case UI_PRIME: drawPrime(); break;
    case UI_INFO:  drawInfo(now); break;
  }
  oled.firstPage();
  renderFrame();
  rendering = oled.nextPage();
}

// ============================================================================
//  SETUP / LOOP
// ============================================================================
void setup() {
  pumpPwmInit();  // najpierw: pompa na pewno wylaczona
  // najpierw stan "wylaczony", dopiero potem wyjscie - modul sterowany stanem LOW nie moze
  // kliknac przy starcie (pin po resecie jest wejsciem, a PORT=0 dalby na chwile LOW = zalacz)
  setSafety(false);
  pinMode(PIN_SAFETY, OUTPUT);
  // Watchdog od samego poczatku (takze inicjalizacja ekranu moze sie zawiesic), z krotkim
  // czasem 250 ms: przy zawieszeniu w trakcie dawki pompa pracuje najwyzej 0,25 s dluzej,
  // bo reset procesora ustawia piny jako wejscia, a rezystor 10k zamyka klucz pompy.
  // Najdluzszy przebieg petli (rysowanie ekranu + zapis EEPROM) to ok. 100 ms.
  // Wymaga bootloadera Optiboot ("nowy bootloader") - stary wpada w petle restartow.
  wdt_enable(WDTO_250MS);

  // przyczyna startu: zimny start (zasilanie) zeruje liczniki, restart watchdoga je zwieksza
  bool cold = (bootFlags & _BV(PORF)) || noinitMagic != NOINIT_MAGIC;
  if (cold) {
    noinitMagic = NOINIT_MAGIC;
    wdtStreak = 0;
    wdtTotal = 0;
  } else if (bootFlags & _BV(WDRF)) {
    if (wdtStreak < 255) wdtStreak++;
    wdtTotal++;
  }

  pinMode(PIN_BUZZER, OUTPUT);
  setBuzzer(false);
  pinMode(PIN_LED_WORK, OUTPUT);
  pinMode(PIN_LED_PUMP, OUTPUT);
  pinMode(PIN_LED_FAULT, OUTPUT);

  pinMode(PIN_ENC_A, INPUT_PULLUP);
  pinMode(PIN_ENC_B, INPUT_PULLUP);
  pinMode(PIN_ENC_SW, INPUT_PULLUP);
  pinMode(PIN_YETI, INPUT_PULLUP);
  pinMode(PIN_FLAME_IN, INPUT_PULLUP);
  pinMode(PIN_PARK, INPUT_PULLUP);
  pinMode(PIN_TC_CS, OUTPUT);
  digitalWrite(PIN_TC_CS, HIGH);
  pinMode(PIN_TC_SCK, OUTPUT);
  pinMode(PIN_TC_SO, INPUT_PULLUP);  // brak modulu MAX6675 = same jedynki = blad czujnika

  loadSettings();                            // pierwszy start: zapis domyslnych do EEPROM ~90 ms
  wdt_reset();
  if (wdtStreak >= WDT_STREAK_LIMIT) lockout(L_WATCHDOG);  // ciagle zawieszenia = nie ufaj sobie
  if (lockReason != L_NONE) state = ST_LOCKOUT;

  // stan poczatkowy enkodera z pinow (w spoczynku zwykle 11) - inaczej pierwszy zabek po
  // wlaczeniu zasilania bylby liczony od falszywego stanu 00 i gubiony
  encState = (uint8_t)((digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B));
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), encoderIsr, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), encoderIsr, CHANGE);
  pindLast = PIND;
  PCMSK2 |= _BV(PCINT21) | _BV(PCINT20);  // D5 - YETI, D4 - przycisk enkodera
  PCMSK0 |= _BV(PCINT0);   // D8 - krancowka
  PCICR  |= _BV(PCIE2) | _BV(PCIE0);

  oledInit();
  oled.firstPage();
  do {
    oled.setFont(u8g2_font_6x10_pl);
    drawStrP(0, 24, PSTR("Sterownik oleju"));
    drawStrP(0, 44, PSTR("pompka 12V / YETI"));
  } while (oled.nextPage());
  for (uint8_t i = 0; i < 8; i++) {  // ekran powitalny 0.8 s, z karmieniem watchdoga
    delay(100);
    wdt_reset();
  }

  v12 = analogRead(PIN_VSENSE) * (5.0f / 1023.0f) * VSENSE_RATIO;
}

// Okresowe kontrole poprawnosci stanu programu
void selfCheck(uint32_t now) {
  static uint32_t lastCheckMs = 0;
  // po 10 min stabilnej pracy wczesniejsze restarty watchdoga nie licza sie do blokady
  if (wdtStreak && now >= STABLE_MS) wdtStreak = 0;
  if (now - lastCheckMs < CFG_CHECK_MS) return;
  lastCheckMs = now;
  // ustawienia w RAM uszkodzone (zaklocenia)? -> wczytaj ponownie z EEPROM
  if (!quickSavePending && ui != UI_EDIT && calcChecksum(cfg) != cfg.checksum) loadSettings();
}

void loop() {
  static uint32_t lastMs = millis();
  uint32_t now = millis();
  uint32_t dt = now - lastMs;
  lastMs = now;

  wdt_reset();
  selfCheck(now);
  updateYeti(now);
  updateVoltage();
  updateFlame(now);
  handleUi(now);
  updateState(now, dt);
  updatePump(now, dt);
  updateBuzzer(now);
  updateLeds(now);
  updateDisplay(now);
}
