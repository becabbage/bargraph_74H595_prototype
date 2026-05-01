#include <Arduino.h>

// ===== HW-040 / KY-040 Encoder Pins =====
// CLK -> D2
// DT  -> D3
// SW  -> D7 (optional)
// +   -> VCC
// GND -> GND
const uint8_t PIN_CLK = 2;
const uint8_t PIN_DT = 3;
const uint8_t PIN_SW = 7;

// ===== 74HC595 Shift Register Pins =====
// DS   (Data Serial) -> D4
// SHCP (Shift Clock) -> D5
// STCP (Store Clock/Latch) -> D6
const uint8_t PIN_DATA = 4;
const uint8_t PIN_CLOCK = 5;
const uint8_t PIN_LATCH = 6;

const uint8_t LED_COUNT = 20;
const uint8_t SHIFT_REGISTER_COUNT = 3;

// Debouncing für Encoder und Button
const unsigned long DEBOUNCE_TIME_MS = 5;

// Set to true for soldering test: keeps all LEDs on all the time.
const bool DEBUG_FORCE_ALL_LEDS_ON = false;

long encoderPosition = 0;
int lastClk = HIGH;
int lastDt = HIGH;
int lastSw = HIGH;
unsigned long edgeCount = 0;
unsigned long lastHeartbeatMs = 0;
unsigned long lastEncoderEventMs = 0;
unsigned long lastButtonEventMs = 0;

bool buttonPressed = false;

// Forward declarations
void updateLEDs(int pos);
void setAllLEDs(bool on);
bool applyDebugAllLedsMode();

void setup()
{
  Serial.begin(115200);
  while (!Serial && millis() < 2500)
  {
    // Warten auf USB-Serial (32U4), damit Startmeldungen nicht verloren gehen.
  }

  Serial.println("\n=== HW-040 Encoder + 74HC595 Bargraph (Pro Micro) ===");
  Serial.print("Encoder Pins: CLK=D");
  Serial.print(PIN_CLK);
  Serial.print(" DT=D");
  Serial.print(PIN_DT);
  Serial.print(" SW=D");
  Serial.println(PIN_SW);
  Serial.print("74HC595 Pins: DATA=D");
  Serial.print(PIN_DATA);
  Serial.print(" CLOCK=D");
  Serial.print(PIN_CLOCK);
  Serial.print(" LATCH=D");
  Serial.println(PIN_LATCH);

  // 74HC595 Pins als Ausgaenge
  pinMode(PIN_DATA, OUTPUT);
  pinMode(PIN_CLOCK, OUTPUT);
  pinMode(PIN_LATCH, OUTPUT);

  // Encoder Pins als Eingaenge mit Pull-Up
  pinMode(PIN_CLK, INPUT_PULLUP);
  pinMode(PIN_DT, INPUT_PULLUP);
  pinMode(PIN_SW, INPUT_PULLUP);

  lastClk = digitalRead(PIN_CLK);
  lastDt = digitalRead(PIN_DT);
  lastSw = digitalRead(PIN_SW);

  Serial.print("Initial Levels: CLK=");
  Serial.print(lastClk);
  Serial.print(" DT=");
  Serial.print(lastDt);
  Serial.print(" SW=");
  Serial.println(lastSw);
  Serial.println("Drehe den Encoder zur Kontrolle der Bargraph-LEDs.");

  // Initialisiere LEDs auf Position 0
  updateLEDs(encoderPosition);
}

void loop()
{
  if (applyDebugAllLedsMode())
  {
    return;
  }

  unsigned long now = millis();
  const int clk = digitalRead(PIN_CLK);
  const int dt = digitalRead(PIN_DT);
  const int sw = digitalRead(PIN_SW);
  int oldPosition = encoderPosition;

  // Debounce Encoder: Flanke nur akzeptieren, wenn seit der letzten Flanke genug Zeit vergangen ist.
  if (clk != lastClk && (now - lastEncoderEventMs) >= DEBOUNCE_TIME_MS)
  {
    lastEncoderEventMs = now;
    edgeCount++;

    // Richtung bei Flanke auf CLK bestimmen.
    if (dt != clk)
    {
      encoderPosition++;
      Serial.print("[ROT] CW ");
    }
    else
    {
      encoderPosition--;
      Serial.print("[ROT] CCW ");
    }

    // Begrenze Position auf 0..LED_COUNT-1
    if (encoderPosition > (LED_COUNT - 1))
      encoderPosition = LED_COUNT - 1;
    if (encoderPosition < 0)
      encoderPosition = 0;

    Serial.print("| pos=");
    Serial.print(encoderPosition);
    Serial.print(" | edges=");
    Serial.print(edgeCount);
    Serial.print(" | CLK=");
    Serial.print(clk);
    Serial.print(" DT=");
    Serial.println(dt);
  }

  // Debounce Button: Auch hier warten auf Stabilisierung (unabhängiger Timer).
  if (sw != lastSw && (now - lastButtonEventMs) >= DEBOUNCE_TIME_MS)
  {
    lastButtonEventMs = now;
    Serial.print("[BTN] ");
    if (sw == LOW)
    {
      Serial.println("PRESSED");
      buttonPressed = true;
      setAllLEDs(true);
    }
    else
    {
      Serial.println("RELEASED");
      buttonPressed = false;
      updateLEDs(encoderPosition);
    }
  }

  // Wenn Encoder-Position sich geändert hat, LEDs aktualisieren
  if (encoderPosition != oldPosition && !buttonPressed)
  {
    updateLEDs(encoderPosition);
    Serial.print("[LED] Bargraph updated to position ");
    Serial.println(encoderPosition);
  }

  if (millis() - lastHeartbeatMs >= 2000)
  {
    lastHeartbeatMs = millis();
    Serial.print("[HEARTBEAT] pos=");
    Serial.print(encoderPosition);
    Serial.print(" | CLK=");
    Serial.print(clk);
    Serial.print(" DT=");
    Serial.print(dt);
    Serial.print(" SW=");
    Serial.println(sw);
  }

  lastClk = clk;
  lastDt = dt;
  lastSw = sw;
}

// ===== 74HC595 Shift Register Update Function =====
void updateLEDs(int pos)
{
  if (pos < 0)
  {
    pos = 0;
  }
  if (pos > (LED_COUNT - 1))
  {
    pos = LED_COUNT - 1;
  }

  byte bytes[SHIFT_REGISTER_COUNT] = {0, 0, 0};
  const uint8_t lastRegisterLedCount = LED_COUNT - 16;
  const uint8_t thirdRegisterPartialStart = 24 - lastRegisterLedCount;

  // Gewuenschte Reihenfolge: letzte (teilweise) Register-LEDs -> Register 2 -> Register 1
  for (int led = 0; led <= pos; led++)
  {
    uint8_t physicalLed;

    if (led < lastRegisterLedCount)
    {
      // Zuerst die LEDs im letzten Register auf den hoechsten Ausgaengen (z. B. 20..23 bei 4 LEDs)
      physicalLed = thirdRegisterPartialStart + led;
    }
    else if (led < (lastRegisterLedCount + 8))
    {
      // Danach das mittlere Register (LED8..LED15)
      physicalLed = 8 + (led - lastRegisterLedCount);
    }
    else
    {
      // Zum Schluss das erste Register (LED0..LED7)
      physicalLed = led - (lastRegisterLedCount + 8);
    }

    const uint8_t registerIndex = physicalLed / 8;
    const uint8_t bitIndex = physicalLed % 8;
    bytes[registerIndex] |= (1U << bitIndex);
  }

  // Daten an die Shift Register senden
  digitalWrite(PIN_LATCH, LOW);  // Latch-Pin LOW: Chips lauschen

  // Erstes gesendetes Byte landet im letzten 74HC595 der Kette.
  for (int i = SHIFT_REGISTER_COUNT - 1; i >= 0; i--)
  {
    shiftOut(PIN_DATA, PIN_CLOCK, LSBFIRST, bytes[i]);
  }

  digitalWrite(PIN_LATCH, HIGH); // Latch-Pin HIGH: LEDs werden aktualisiert
}

void setAllLEDs(bool on)
{
  byte val = on ? 0xFF : 0x00;
  digitalWrite(PIN_LATCH, LOW);
  for (uint8_t i = 0; i < SHIFT_REGISTER_COUNT; i++)
  {
    shiftOut(PIN_DATA, PIN_CLOCK, LSBFIRST, val);
  }
  digitalWrite(PIN_LATCH, HIGH);
}

bool applyDebugAllLedsMode()
{
  if (!DEBUG_FORCE_ALL_LEDS_ON)
  {
    return false;
  }

  static bool announced = false;
  setAllLEDs(true);

  if (!announced)
  {
    Serial.println("[DEBUG] DEBUG_FORCE_ALL_LEDS_ON active");
    announced = true;
  }

  return true;
}
