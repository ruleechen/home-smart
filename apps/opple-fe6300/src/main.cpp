#include <Arduino.h>
#include <LittleFS.h>
#include <arduino_homekit_server.h>

#include <Victor/AppMain/AppMain.h>
#include <Victor/WiFi/VictorWiFi.h>
#include <Victor/Console/Console.h>
#include <Victor/BuiltinLed/BuiltinLed.h>
#include <Victor/Button/ActionButtonInterrupt.h>
#include <Victor/Storage/PinStorage/PinStorage.h>
#include <Victor/VictorHelpers.h>

#include "./OppleFE6300/OppleFE6300.h"
#include "./OppleFE6300/OppleFE6300Command.h"
#include "./OppleFE6300/OppleFE6300Log.h"
#include "./OppleFE6300/OppleFE6300State.h"
#include "./OppleHelper/OppleHelper.h"

using namespace Victor;
using namespace Victor::Components;
using OppleHelper::hex16;

extern "C" homekit_characteristic_t powerOnState;
extern "C" homekit_characteristic_t lightOnState;
extern "C" homekit_characteristic_t ventilateOnState;
extern "C" homekit_characteristic_t blowOnState;
extern "C" homekit_characteristic_t dryOnState;
extern "C" homekit_characteristic_t bathOnState;
extern "C" homekit_characteristic_t heatOnState;
extern "C" homekit_characteristic_t accessorySerialNumber;
extern "C" homekit_characteristic_t accessoryNameInfo;
extern "C" homekit_server_config_t serverConfig;
extern "C" void onAccessoryIdentify(
  void (*callback)(const homekit_value_t value)
);

namespace {

  AppMain* appMain = nullptr;
  ActionButtonInterrupt* button = nullptr;
  String hostName;
  String serialNumber;

  bool isIdentified = false;
  void identify(const homekit_value_t value) {
    isIdentified = !isIdentified;
    builtinLed.toggle();
  }

  // ESP-12F / NodeMCU Hardware SPI (HSPI):
  //   CLK  = GPIO14 / NodeMCU D5
  //   MISO = GPIO12 / NodeMCU D6
  //   MOSI = GPIO13 / NodeMCU D7
  constexpr OppleFE6300::Pins RF_PINS = {
    4,   // SS  = GPIO4  / NodeMCU D2
    5,   // PKT = GPIO5  / NodeMCU D1
    16,  // RST = GPIO16 / NodeMCU D0
  };

  OppleFE6300 radio(RF_PINS);

  // Inferred from presses on the own remote and from here; starts all off.
  // Presses of other remotes are logged but do not count: they drive other
  // heaters (A3BF5701 belongs to the second bathroom heater).
  OppleFE6300State heater;
  OppleFE6300Log oppleLog(radio, heater);

  // Maximum number of receive attempts per loop.
  constexpr uint8_t MAX_RX_ATTEMPTS_PER_SERVICE = 8;

  // One HomeKit switch per function. The command is the name of the key in
  // opple-fe6300.json; the switch carries the state of that function.
  struct SwitchBinding {
    const char* command;
    homekit_characteristic_t* on;
  };

  // The order follows the commands in OppleFE6300Command.h: power (handled
  // apart), bath, blow, light, dry, heat, ventilate. accessory.c keeps its own
  // order, the numbers of the switch names.
  SwitchBinding switchBindings[] = {
    { OppleFE6300Command::Bath,      &bathOnState },
    { OppleFE6300Command::Blow,      &blowOnState },
    { OppleFE6300Command::Light,     &lightOnState },
    { OppleFE6300Command::Dry,       &dryOnState },
    { OppleFE6300Command::Heat,      &heatOnState },
    { OppleFE6300Command::Ventilate, &ventilateOnState },
  };

  // Home reads the state of a switch; only a changed one is notified.
  void setSwitchState(homekit_characteristic_t* on, const bool state) {
    if (on->value.bool_value == state) {
      return;
    }
    on->value.bool_value = state;
    homekit_characteristic_notify(on, on->value);
  }

  // Pushes the inferred state to Home.
  void syncHomeKit() {
    setSwitchState(&powerOnState, heater.anyModeOn());
    for (auto& binding : switchBindings) {
      setSwitchState(binding.on, heater.isOn(binding.command));
    }
  }

  // The command of the switch Home wrote to.
  const char* commandOf(homekit_characteristic_t* on) {
    for (auto& binding : switchBindings) {
      if (binding.on == on) {
        return binding.command;
      }
    }
    return nullptr;
  }

  // Commit the inferred state only after the heater acknowledges the packet.
  OppleFE6300::TxResult sendAndApply(const String& command) {
    const auto result = radio.send(command);
    oppleLog.printSent(command, result);
    if (result == OppleFE6300::TxResult::Ok) {
      heater.apply(command);
    }
    // Also pushes the old state back to Home after a failed transmission.
    syncHomeKit();
    return result;
  }

  // The keys of the heater are toggles: a press only goes out when the
  // function is not in the wanted state yet.
  void setFunctionState(const char* command, const bool wantOn) {
    if (heater.isOn(command) == wantOn) {
      console.log()
        .bracket(F("homekit"))
        .section(command)
        .section(F("state"), VictorHelpers::toOnOffName(wantOn))
        .section(F("action"), F("already"));
      return;
    }
    sendAndApply(String(command));
  }

  // The power switch turns every mode off and leaves the light alone, like
  // the power key of the remote. Turning it on does nothing: the heater has
  // no way to resume a mode on its own.
  void setPower(const bool wantOn) {
    // always send power off command on all power toggle
    const String command(OppleFE6300Command::PowerOff);
    sendAndApply(command);
    if (wantOn) {
      // The characteristic may still hold the old false value in the setter,
      // so syncHomeKit() cannot notify it. Force the rejected "on" request
      // back to off in HomeKit.
      homekit_characteristic_notify(&powerOnState, powerOnState.value);
    }
  }

  void handleReceived(const OppleFE6300::RxPacket& packet) {
    oppleLog.setReceived(packet);
    oppleLog.printReceived(packet);
    if (
      packet.key != nullptr &&
      packet.own &&
      heater.apply(packet.key->name)
    ) {
      oppleLog.setStateChanged();
      syncHomeKit();
    }
  }

  void serviceRadioRx() {
    OppleFE6300::RxPacket packet;
    for (uint8_t attempt = 0; attempt < MAX_RX_ATTEMPTS_PER_SERVICE; attempt++) {
      const auto result = radio.receive(packet);
      if (result == OppleFE6300::RxResult::None) {
        break;
      }
      if (result == OppleFE6300::RxResult::Press) {
        handleReceived(packet);
      }
      // Give the receiver time to catch the next copy in the current burst.
      delay(1);
    }
  }

} // namespace

void setup(void) {
  appMain = new AppMain();
  appMain->setup();

  if (radio.begin()) {
    oppleLog.printRadioReady();
    // Commands live in the filesystem image, not in the firmware.
    if (radio.commandCount() == 0) {
      oppleLog.printNoCommands();
    }
    // The names in the firmware and in the config file have to match; a
    // command that was renamed on one side only is reported here.
    for (const auto* name : OppleFE6300Command::ALL) {
      if (!radio.hasCommand(name)) {
        oppleLog.printUnknownCommand(name);
      }
    }
  } else {
    oppleLog.printRadioFailed();
  }

  // Log the initial status
  oppleLog.printStatus();

  // Web: the buttons are key presses on the heater, so they go through the same
  // send path as the remote's; the heater ignores command names it does not know.
  appMain->webPortal->onServiceGet = [](std::vector<TextValueModel>& states, std::vector<TextValueModel>& buttons) {
    // states
    states.push_back({ .text = F("Bath"),      .value = VictorHelpers::toOnOffName(heater.isOn(OppleFE6300Command::Bath)) });
    states.push_back({ .text = F("Blow"),      .value = VictorHelpers::toOnOffName(heater.isOn(OppleFE6300Command::Blow)) });
    states.push_back({ .text = F("Light"),     .value = VictorHelpers::toOnOffName(heater.isOn(OppleFE6300Command::Light)) });
    states.push_back({ .text = F("Dry"),       .value = VictorHelpers::toOnOffName(heater.isOn(OppleFE6300Command::Dry)) });
    states.push_back({ .text = F("Heat"),      .value = VictorHelpers::toOnOffName(heater.isOn(OppleFE6300Command::Heat)) });
    states.push_back({ .text = F("Ventilate"), .value = VictorHelpers::toOnOffName(heater.isOn(OppleFE6300Command::Ventilate)) });
    states.push_back({ .text = F("Radio"),     .value = VictorHelpers::toReadyName(radio.ready()) });
    states.push_back({ .text = F("Sequence"),  .value = hex16(radio.sequence()) });
    // buttons
    buttons.push_back({ .text = F("Power Off"), .value = OppleFE6300Command::PowerOff });
    buttons.push_back({ .text = F("Bath"),      .value = OppleFE6300Command::Bath });
    buttons.push_back({ .text = F("Blow"),      .value = OppleFE6300Command::Blow });
    buttons.push_back({ .text = F("Light"),     .value = OppleFE6300Command::Light });
    buttons.push_back({ .text = F("Dry"),       .value = OppleFE6300Command::Dry });
    buttons.push_back({ .text = F("Heat"),      .value = OppleFE6300Command::Heat });
    buttons.push_back({ .text = F("Ventilate"), .value = OppleFE6300Command::Ventilate });
  };
  appMain->webPortal->onServicePost = [](const String& value) {
    console.log()
      .bracket(F("service"))
      .section(F("post"), value);
    if (radio.hasCommand(value.c_str())) {
      sendAndApply(value);
    }
  };

  // setup homekit server
  hostName     = victorWiFi.getHostName();
  serialNumber = String(accessorySerialNumber.value.string_value) + "/" + victorWiFi.getHostId();
  accessoryNameInfo.value.string_value     = const_cast<char*>(hostName.c_str());
  accessorySerialNumber.value.string_value = const_cast<char*>(serialNumber.c_str());
  // HomeKit: one switch per function, the power switch for all modes at
  // once. The state of a switch is the state of its function.
  for (auto& binding : switchBindings) {
    binding.on->setter_ex = [](homekit_characteristic_t* on, const homekit_value_t value) {
      const auto command = commandOf(on);
      if (command != nullptr) {
        setFunctionState(command, value.bool_value);
      }
    };
  }
  powerOnState.setter_ex = [](homekit_characteristic_t* on, const homekit_value_t value) {
    setPower(value.bool_value);
  };
  arduino_homekit_setup(&serverConfig);
  onAccessoryIdentify(identify);

  // button
  const auto buttonJson = new PinStorage("/button.json");
  const auto buttonPin = buttonJson->load();
  delete buttonJson;
  if (buttonPin != nullptr && buttonPin->enable) {
    button = new ActionButtonInterrupt(buttonPin);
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
        homekit_server_reset();
        ESP.restart();
      }
    };
  }
}

void loop(void) {
  // Read RF first so HomeKit, web handling and the idle delay cannot postpone a
  // pending packet for another full iteration.
  serviceRadioRx();
  // HomeKit loop
  arduino_homekit_loop();
  // App main loop
  const auto server = arduino_homekit_get_running_server();
  const auto isPaired = server != nullptr && server->paired;
  const auto isLightSleep = victorWiFi.isLightSleepMode() && isPaired;
  appMain->loop(isLightSleep);
  // Service a packet that arrived while HomeKit or the web server was busy.
  serviceRadioRx();
  oppleLog.loop();
  // Button handling
  if (button != nullptr) {
    button->loop();
  }
}
