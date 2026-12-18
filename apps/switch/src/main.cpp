#include <Arduino.h>
#include <arduino_homekit_server.h>

#include <Victor/AppMain/AppMain.h>
#include <Victor/WiFi/VictorWiFi.h>
#include <Victor/BuiltinLed/BuiltinLed.h>
#include <Victor/VictorHelpers.h>
#include <Victor/Timer/TimesCounter.h>
#include <Victor/BinaryIO/BinaryIO.h>
# if VICTOR_FEATURES_OCCUPANCY
  #include <Victor/Sensor/DigitalSensor.h>
# endif

using namespace Victor;
using namespace Victor::Components;

extern "C" homekit_characteristic_t onState;
# if VICTOR_FEATURES_OCCUPANCY
  extern "C" homekit_characteristic_t occupancyState;
# endif
extern "C" homekit_characteristic_t accessoryNameInfo;
extern "C" homekit_characteristic_t accessorySerialNumber;
extern "C" homekit_server_config_t serverConfig;
extern "C" void onAccessoryIdentify(
  void (*callback)(const homekit_value_t value)
);

namespace {

  AppMain* appMain = nullptr;
  String hostName;
  String serialNumber;
  bool connective = false;
  String lastActName;
  unsigned long lastActMillis = 0;

  bool isIdentified = false;
  void identify(const homekit_value_t value) {
    isIdentified = !isIdentified;
    builtinLed.toggle();
  }

  TimesCounter times(1000);
  BinaryIO* binaryIO = nullptr;

  # if VICTOR_FEATURES_OCCUPANCY
    DigitalSensor* sensor = nullptr;

    // format: uint8; HAP section 9.67; 0 = Occupancy is not detected, 1 = Occupancy is detected
    enum OccupancyDetected {
      OCCUPANCY_NOT_DETECTED = 0,
      OCCUPANCY_DETECTED     = 1,
    };

    OccupancyDetected boolToOccupancy(const bool value) {
      return value ? OCCUPANCY_DETECTED : OCCUPANCY_NOT_DETECTED;
    }

    String toOccupancyName(const uint8_t state) {
      return (
        state == OCCUPANCY_NOT_DETECTED ? F("Not Detected") :
        state == OCCUPANCY_DETECTED     ? F("Detected") : F("Unknown")
      );
    }

    void setOccupancyState(const OccupancyDetected occupancy, const bool notify) {
      occupancyState.value.uint8_value = occupancy;
      if (notify) {
        homekit_characteristic_notify(&occupancyState, occupancyState.value);
      }
      console.log()
        .section(F("occupancy"), toOccupancyName(occupancy))
        .section(F("notify"), VictorHelpers::toYesNoName(notify));
    }
  # endif

} // namespace

void setOnState(const String actName, const bool value, const bool notify) {
  lastActName = actName;
  lastActMillis = millis();
  ESP.wdtFeed();
  builtinLed.flash();
  onState.value.bool_value = value;
  if (notify) {
    homekit_characteristic_notify(&onState, onState.value);
  }
  binaryIO->setOutputState(value);
  console.log()
    .section(F("act"), actName)
    .section(F("state"), VictorHelpers::toOnOffName(value))
    .section(F("notify"), VictorHelpers::toYesNoName(notify));
}

void setup(void) {
  appMain = new AppMain();
  appMain->setup();

  // counter
  times.onCount = [](uint8_t count) {
    if (count == 20) {
      homekit_server_reset();
      ESP.restart();
    }
  };

  // setup web
  appMain->webPortal->onServiceGet = [](std::vector<TextValueModel>& states, std::vector<TextValueModel>& buttons) {
    // states
    states.push_back({ .text = F("Service"),    .value = VICTOR_ACCESSORY_SERVICE_NAME });
    states.push_back({ .text = F("Identified"), .value = VictorHelpers::toYesNoName(isIdentified) });
    states.push_back({ .text = F("Switch"),     .value = VictorHelpers::toOnOffName(onState.value.bool_value) });
    # if VICTOR_FEATURES_OCCUPANCY
      states.push_back({ .text = F("Occupancy"),  .value = toOccupancyName(occupancyState.value.uint8_value) });
    # endif
    states.push_back({ .text = F("Last Act"),   .value = VictorHelpers::toMillisAgo(millis() - lastActMillis) });
    states.push_back({ .text = F("Act Name"),   .value = lastActName });
    states.push_back({ .text = F("Paired"),     .value = VictorHelpers::toYesNoName(homekit_is_paired()) });
    states.push_back({ .text = F("Clients"),    .value = String(arduino_homekit_connected_clients_count()) });
    // buttons
    buttons.push_back({ .text = F("UnPair"), .value = F("UnPair") });
    buttons.push_back({ .text = F("Toggle"), .value = F("Toggle") });
  };
  appMain->webPortal->onServicePost = [](const String& value) {
    if (value == F("UnPair")) {
      homekit_server_reset();
      ESP.restart();
    } else if (value == F("Toggle")) {
      setOnState(F("post"), !onState.value.bool_value, connective);
    }
  };

  // setup homekit server
  hostName     = victorWiFi.getHostName();
  serialNumber = String(accessorySerialNumber.value.string_value) + "/" + victorWiFi.getHostId();
  accessoryNameInfo.value.string_value     = const_cast<char*>(hostName.c_str());
  accessorySerialNumber.value.string_value = const_cast<char*>(serialNumber.c_str());
  onState.setter = [](const homekit_value_t value) { setOnState(F("setter"), value.bool_value, connective); };
  arduino_homekit_setup(&serverConfig);
  onAccessoryIdentify(identify);

  // setup binary io
  binaryIO = new BinaryIO(new BinaryIOProps({
    .buttonJson  = "/button.json",
    .outputJson  = "/output.json",
    .outputJson2 = "/output2.json",
    .stateJson   = "/state.json",
  }));
  setOnState(F("setup"), binaryIO->getOutputState(), false);
  binaryIO->onButtonAction = [](const ButtonAction action) {
    console.log()
      .bracket(F("button"))
      .section(F("action"), String(action));
    if (action == BUTTON_ACTION_PRESSED) {
      setOnState(F("pressed"), !onState.value.bool_value, connective); // toggle
    } else if (action == BUTTON_ACTION_RELEASED) {
      times.count(); // count only for real button released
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

  # if VICTOR_FEATURES_OCCUPANCY
    // connect occupancy sensor
    sensor = new DigitalSensor("/occupancy.json");
    sensor->onStateChange = [](const bool state) {
      builtinLed.flash();
      setOccupancyState(boolToOccupancy(state), connective);
    };
    setOccupancyState(boolToOccupancy(sensor->readState()), connective);
  # endif

  // done
  console.log()
    .bracket(F("setup"))
    .section(F("complete"));
  builtinLed.flash(2000);
}

void loop(void) {
  arduino_homekit_loop();
  const auto server = arduino_homekit_get_running_server();
  const auto isPaired = server != nullptr && server->paired;
  connective = victorWiFi.isConnective() && isPaired;
  const auto isLightSleep = victorWiFi.isLightSleepMode() && isPaired;
  appMain->loop(isLightSleep);
  binaryIO->loop();
  # if VICTOR_FEATURES_OCCUPANCY
    sensor->loop();
  # endif
}
