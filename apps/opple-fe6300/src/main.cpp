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
#include "./OppleFE6300/OppleFE6300State.h"
#include "./OppleHelper/OppleHelper.h"

using namespace Victor;
using namespace Victor::Components;
using OppleHelper::hex;
using OppleHelper::hex16;
using OppleHelper::hex32;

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
    const auto d = radio.diagnostics();
    const auto hasSentSequence = result != OppleFE6300::TxResult::NotReady &&
      result != OppleFE6300::TxResult::UnknownCommand && d.hasTxSequence;
    console.log()
      .bracket(F("send"))
      .section(command)
      .section(F("result"), OppleFE6300::describe(result))
      .section(F("sequence"), hasSentSequence ? hex16(d.txSequence) : String(F("-")));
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

  void onPressed(const __FlashStringHelper* source, const String& command) {
    if (heater.apply(command)) {
      console.log()
        .bracket(F("state"))
        .section(source, heater.describe());
      syncHomeKit();
    }
  }

  void logStatus() {
    const auto d = radio.diagnostics();
    console.log()
      .bracket(F("status"))
      .section(F("ready"),    String(d.ready))
      .section(F("pkt"),      String(d.pktPin))
      .section(F("r7"),       hex16(d.channelRegister))
      .section(F("r41"),      hex16(d.packetConfig))
      .section(F("r48"),      hex16(d.status))
      .section(F("r52"),      hex16(d.fifoControl))
      .section(F("rssi"),     String(d.rssi))
      .section(F("rx"),       String(d.rx.packets))
      .section(F("copies"),   String(d.rx.lastCopies))
      .section(F("crc"),      String(d.rx.crcErrors))
      .section(F("empty"),    String(d.rx.empty))
      .section(F("oversize"), String(d.rx.oversize))
      .section(F("sequence"), d.hasTxSequence ? hex16(d.txSequence) : String(F("-")))
      .section(F("state"),    heater.describe());
  }

  // One line per trace run that ended at or after sinceMs, e.g.
  // "[trace] 76762+39ms: rx 01D0 x19 rssi: 34" or "[trace] 76810+950ms: rearm x20 stuck 0 rssi: 5".
  void logTrace(uint32_t sinceMs) {
    for (size_t i = 0; i < radio.traceCount(); i++) {
      const auto& e = radio.traceAt(i);
      if (static_cast<int32_t>(e.lastMs - sinceMs) < 0) {
        continue;
      }
      using Kind = OppleFE6300::TraceEvent::Kind;
      String what;
      switch (e.kind) {
        case Kind::Packets:  what = String(F("rx ")) + hex16(e.sequence); break;
        case Kind::CrcError: what = F("crc"); break;
        case Kind::Empty:    what = F("empty"); break;
        case Kind::Oversize: what = F("oversize"); break;
        case Kind::Rearm:    what = F("rearm"); break;
        default:             what = F("unknown"); break;
      }
      what += String(F(" x")) + String(e.count);
      if (e.kind == Kind::Rearm) {
        what += String(F(" stuck ")) + String(e.stuck);
      }
      console.log()
        .bracket(F("trace"))
        .section(String(e.firstMs) + '+' + String(e.lastMs - e.firstMs) + F("ms"), what)
        .section(F("rssi"), String(e.rssiMax));
    }
  }

  // When the latest press was reported, for the trace of a gap.
  uint32_t previousPressMs = 0;

  // The serial port blocks once its 128-byte FIFO is full, and the receiver
  // is only re-armed from loop(): a trace of dozens of lines printed right
  // away would deafen it for the rest of the burst and any press right after.
  // So a gap's trace waits until nothing has been received for this long.
  constexpr uint32_t TRACE_QUIET_MS = 300;
  constexpr uint8_t MAX_RX_ATTEMPTS_PER_SERVICE = 8;
  bool tracePending = false;
  uint32_t traceSinceMs = 0;  // Start of the earliest gap not printed yet.

  void logPendingTrace() {
    if (tracePending && millis() - radio.lastPacketMs() >= TRACE_QUIET_MS) {
      tracePending = false;
      logTrace(traceSinceMs);
    }
  }

  void handleReceived(const OppleFE6300::RxPacket& packet) {
    const uint32_t sinceMs = previousPressMs;
    previousPressMs = millis();
    const auto known = packet.key != nullptr;
    auto line = console.log()
      .bracket(F("rx"))
      .section(known ? packet.key->name : String(F("unknown")))
      .section(F("remote"), packet.remoteFormat ? hex32(packet.address()) : String(F("-")))
      .section(F("sequence"), packet.remoteFormat ? hex16(packet.sequence()) : String(F("-")))
      .section(F("prev copies"), String(packet.previousCopies));
    if (!known) {
      // The raw bytes only matter for a key code not in opple-fe6300.json yet.
      line.section(F("payload"), hex(packet.payload, packet.length));
    }
    if (packet.skipped > 0) {
      // Not an error: mostly the remote skipping values on rapid presses. The
      // sequence and the trace show whether this side missed presses instead.
      const auto& rx = radio.rxStats();
      console.log()
        .bracket(F("rx"))
        .section(F("sequence skipped"), String(packet.skipped))
        .section(F("crc"), String(rx.crcErrors))
        .section(F("empty"), String(rx.empty))
        .section(F("oversize"), String(rx.oversize))
        .section(packet.own ? F("own remote") : F("other remote"));
      // From the previous press on: did its burst stop early, was anything
      // loud on air meanwhile, did re-arms find the chip stuck in a packet.
      // Printed by logPendingTrace() once the air is quiet; gaps in a row
      // share one trace from the earliest.
      if (!tracePending) {
        tracePending = true;
        traceSinceMs = sinceMs;
      }
    }
    if (known && packet.own) {
      onPressed(F("remote"), packet.key->name);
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
    console.log()
      .bracket(F("radio"))
      .section(F("ready"))
      .section(F("channel"), String(radio.channel()))
      .section(F("commands"), String(radio.commandCount()))
      .section(F("listening"));
    // Commands live in the filesystem image, not in the firmware.
    if (radio.commandCount() == 0) {
      console.error()
        .bracket(F("radio"))
        .section(F("no commands loaded; upload the filesystem image: pio run -e opple-fe6300 -t uploadfs"));
    }
    // The names in the firmware and in the config file have to match; a
    // command that was renamed on one side only is reported here.
    for (const auto* name : OppleFE6300Command::ALL) {
      if (!radio.hasCommand(name)) {
        console.error()
          .bracket(F("radio"))
          .section(F("unknown command"))
          .section(name)
          .section(F("hint"), F("update opple-fe6300.json and upload the filesystem"));
      }
    }
  } else {
    console.error()
      .bracket(F("radio"))
      .section(F("register check failed; radio disabled"));
  }
  logStatus();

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
  logPendingTrace();
  // Button handling
  if (button != nullptr) {
    button->loop();
  }
}
