#include <Arduino.h>
#include <LittleFS.h>
#include <Victor/FS/VictorFS.h>
#include <Victor/Console/Console.h>

using namespace Victor;

namespace {

} // namespace

void setup(void) {
  console.begin(115200);

  // mount filesystem (ESP8266 / ESP32 both support LittleFS)
  if (!LittleFS.begin()) {
    console.error()
      .bracket(F("fs"))
      .section(F("mount failed"));
    return;
  }

  // bind to the generic filesystem abstraction layer
  victorFS.begin(LittleFS);

  const char* testPath = "/hello.txt";
  if (victorFS.exists(testPath)) {
    console.log()
      .bracket(F("fs"))
      .section(F("exists"), testPath);
  }

  console.log()
    .bracket(F("setup"))
    .section(F("complete"));
}

void loop(void) {
  delay(1000);
}
