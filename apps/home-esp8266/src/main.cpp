#include <Arduino.h>

#include <Victor/Console/Console.h>
#include <Victor/BuiltinLed/BuiltinLed.h>
#include <Victor/Button/ActionButtonInterrupt.h>
#include <Victor/Timer/IntervalOverAuto.h>

#include "./Victor/AppMain/AppMain.h"
#include "./Victor/WiFi/VictorWiFi.h"

using namespace Victor;
using namespace Victor::Components;

namespace {

  AppMain* appMain = nullptr;
  // ActionButtonInput* button = nullptr;
  ActionButtonInterrupt* button = nullptr;
  IntervalOverAuto twoSeconds(2000);

} // namespace

void setup(void) {
  appMain = new AppMain();
  appMain->setup();

  // setup radio
  #if VICTOR_FEATURES_RADIO
    appMain->radioPortal->onEmit = [](const RadioEmit* emit) {
      builtinLed.flash();
      console.log()
        .bracket(F("radio"))
        .section(F("sent"), emit->value)
        .section(F("via channel"), String(emit->channel));
    };
  #endif

  // setup web
  #if VICTOR_FEATURES_WEB
    appMain->webPortal->onServiceGet = [](std::vector<TextValueModel>& states, std::vector<TextValueModel>& buttons) {
      states.push_back({  .text = F("Text1"),   .value = F("value1") });
      buttons.push_back({ .text = F("Button1"), .value = F("action1") });
    };
    appMain->webPortal->onServicePost = [](const String& value) {
      console.log()
        .bracket(F("service"))
        .section(F("post"), value);
    };
  #endif

  // input button
  // button = new ActionButtonInput(0, 0);
  button = new ActionButtonInterrupt(new PinConfig({
    .pin = 0,
    .effectiveValue = 0,
  }));
  button->onAction = [](const ButtonAction action) {
    console.log()
      .bracket(F("button"))
      .section(F("action"), String(action));
    if (action == BUTTON_ACTION_PRESSED) {
      builtinLed.flash();
    } else if (action == BUTTON_ACTION_DOUBLE_PRESSED) {
      builtinLed.flash(500);
      const auto enable = victorWiFi.isLightSleepMode();
      victorWiFi.enableAP(enable); // toggle enabling ap
    } else if (action == BUTTON_ACTION_PRESSED_HOLD_L1) {
      ESP.restart();
    } else if (action == BUTTON_ACTION_PRESSED_HOLD_L2) {
      ESP.eraseConfig();
      ESP.restart();
    }
  };

  // done
  console.log()
    .bracket(F("setup"))
    .section(F("complete"));
}

void loop(void) {
  if (twoSeconds.isOver()) {
    console.log("over");
  }
  appMain->loop();
  button->loop();
  // loop radio
  #if VICTOR_FEATURES_RADIO
  if (false) {
    auto value = String(F(""));
    uint8_t channel = 1;
    appMain->radioPortal->receive(value, channel);
    builtinLed.flash();
    console.log()
      .bracket(F("radio"))
      .section(F("received"), value)
      .section(F("from channel"), String(channel));
  }
  #endif
}
