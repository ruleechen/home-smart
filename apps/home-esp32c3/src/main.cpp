#include <Arduino.h>

namespace {

  bool ledOn = false;
  void turnLedOn() {
    digitalWrite(LED_BUILTIN, HIGH);
    ledOn = true;
  }
  void turnLedOff() {
    digitalWrite(LED_BUILTIN, LOW);
    ledOn = false;
  }

} // namespace

void setup(void) {
  Serial.begin(115200);
  // led
  pinMode(BUILTIN_LED, OUTPUT);
  turnLedOn();
}

void loop(void) {
}
