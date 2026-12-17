#include <Arduino.h>

#include <Victor/Console/Console.h>
#include <Victor/BuiltinLed/BuiltinLed.h>

#include <Victor/OTA/VictorOTA.h>
#include <Victor/WiFi/VictorWiFi.h>
#include "./WebPortal.h"

using namespace Victor;
using namespace Victor::Components;

namespace {
  WebPortal webPortal(80);
} // namespace

void setup(void) {
  console.begin(115200);
  if (!LittleFS.begin()) {
    console.error()
      .bracket(F("fs"))
      .section(F("mount failed"));
  }

  // bind to the generic fs layer
  victorFS.begin(LittleFS);

  builtinLed.setup("/led.json");
  builtinLed.turnOn();

  victorOTA.setup("/ota.json");
  victorWiFi.setup("/wifi.json");

  webPortal.onRequestStart = []() { builtinLed.toggle(); };
  webPortal.onRequestEnd = []() { builtinLed.toggle(); };
  webPortal.setup();

  console.log()
    .bracket(F("setup"))
    .section(F("complete"));
}

void loop(void) {
  webPortal.loop();
}
