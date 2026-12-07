#include <homekit/homekit.h>
#include <homekit/characteristics.h>

typedef void (*IdentifyCallback)(homekit_value_t value);
IdentifyCallback _identifyCallback = NULL;
void onAccessoryIdentify(IdentifyCallback callback) {
  _identifyCallback = callback;
}
void accessoryIdentifyHandler(homekit_value_t value) {
  if (_identifyCallback != NULL) {
    _identifyCallback(value);
  }
}

// format: string; max length 64
homekit_characteristic_t accessoryManufacturer = HOMEKIT_CHARACTERISTIC_(MANUFACTURER, VICTOR_ACCESSORY_INFORMATION_MANUFACTURER);
homekit_characteristic_t accessorySerialNumber = HOMEKIT_CHARACTERISTIC_(SERIAL_NUMBER, VICTOR_ACCESSORY_INFORMATION_SERIAL_NUMBER);
homekit_characteristic_t accessoryModel        = HOMEKIT_CHARACTERISTIC_(MODEL, VICTOR_ACCESSORY_INFORMATION_MODEL);
homekit_characteristic_t accessoryVersion      = HOMEKIT_CHARACTERISTIC_(FIRMWARE_REVISION, VICTOR_FIRMWARE_VERSION);
homekit_characteristic_t accessoryIdentify     = HOMEKIT_CHARACTERISTIC_(IDENTIFY, accessoryIdentifyHandler);
homekit_characteristic_t accessoryNameInfo     = HOMEKIT_CHARACTERISTIC_(NAME, VICTOR_ACCESSORY_SERVICE_NAME);

homekit_service_t informationService = HOMEKIT_SERVICE_(ACCESSORY_INFORMATION,
  .primary = false,
  .characteristics = (homekit_characteristic_t*[]) {
    &accessoryManufacturer,
    &accessorySerialNumber,
    &accessoryModel,
    &accessoryVersion,
    &accessoryIdentify,
    &accessoryNameInfo,
    NULL,
  },
);

// The heater reports one switch per function: the light on its own, and the
// modes heat, blow, dry, ventilate and bath, of which at most one runs at a
// time. Every switch carries the state of its function, so Home reads the
// state back; the firmware writes it after every change.
//
// The power switch is the one of the remote that turns every mode off and
// leaves the light alone. It is not a function of its own: its state says
// whether a mode runs.
//
// Every service has two names: Name (HAP section 9.62) and Configured Name
// (HAP section 9.10). Home.app names the services of an accessory after
// Configured Name; without it, switches of one accessory show up as "Switch",
// "Switch 2", ... Name stays for controllers that use it.
//
// Home.app orders the controls of an accessory by the bytes of that name, with
// the primary service first: the array order of the services does not matter.
// The names carry a number in front, so the order is the number and stays that
// way when a name changes: the digits are ASCII and sort before every Chinese
// name, and the primary service has to be the first one. The services below
// follow that order as well.

// format: bool; HAP section 9.70; true = On, false = Off
homekit_characteristic_t powerOnState = HOMEKIT_CHARACTERISTIC_(ON, false);
// format: string; HAP section 9.62; maximum length 64
homekit_characteristic_t powerNameState = HOMEKIT_CHARACTERISTIC_(NAME, "1 电源");
// format: string; HAP section 9.10; maximum length 64
homekit_characteristic_t powerConfiguredName = HOMEKIT_CHARACTERISTIC_(CONFIGURED_NAME, "1 电源");

homekit_service_t powerService = HOMEKIT_SERVICE_(SWITCH,
  .primary = true,
  .characteristics = (homekit_characteristic_t*[]) {
    &powerNameState,
    &powerConfiguredName,
    &powerOnState,
    NULL,
  },
);

// format: bool; HAP section 9.70; true = On, false = Off
homekit_characteristic_t lightOnState = HOMEKIT_CHARACTERISTIC_(ON, false);
// format: string; HAP section 9.62; maximum length 64
homekit_characteristic_t lightNameState = HOMEKIT_CHARACTERISTIC_(NAME, "2 照明");
// format: string; HAP section 9.10; maximum length 64
homekit_characteristic_t lightConfiguredName = HOMEKIT_CHARACTERISTIC_(CONFIGURED_NAME, "2 照明");

homekit_service_t lightService = HOMEKIT_SERVICE_(SWITCH,
  .primary = false,
  .characteristics = (homekit_characteristic_t*[]) {
    &lightNameState,
    &lightConfiguredName,
    &lightOnState,
    NULL,
  },
);

// format: bool; HAP section 9.70; true = On, false = Off
homekit_characteristic_t ventilateOnState = HOMEKIT_CHARACTERISTIC_(ON, false);
// format: string; HAP section 9.62; maximum length 64
homekit_characteristic_t ventilateNameState = HOMEKIT_CHARACTERISTIC_(NAME, "3 换气");
// format: string; HAP section 9.10; maximum length 64
homekit_characteristic_t ventilateConfiguredName = HOMEKIT_CHARACTERISTIC_(CONFIGURED_NAME, "3 换气");

homekit_service_t ventilateService = HOMEKIT_SERVICE_(SWITCH,
  .primary = false,
  .characteristics = (homekit_characteristic_t*[]) {
    &ventilateNameState,
    &ventilateConfiguredName,
    &ventilateOnState,
    NULL,
  },
);

// format: bool; HAP section 9.70; true = On, false = Off
homekit_characteristic_t blowOnState = HOMEKIT_CHARACTERISTIC_(ON, false);
// format: string; HAP section 9.62; maximum length 64
homekit_characteristic_t blowNameState = HOMEKIT_CHARACTERISTIC_(NAME, "4 吹风");
// format: string; HAP section 9.10; maximum length 64
homekit_characteristic_t blowConfiguredName = HOMEKIT_CHARACTERISTIC_(CONFIGURED_NAME, "4 吹风");

homekit_service_t blowService = HOMEKIT_SERVICE_(SWITCH,
  .primary = false,
  .characteristics = (homekit_characteristic_t*[]) {
    &blowNameState,
    &blowConfiguredName,
    &blowOnState,
    NULL,
  },
);

// format: bool; HAP section 9.70; true = On, false = Off
homekit_characteristic_t dryOnState = HOMEKIT_CHARACTERISTIC_(ON, false);
// format: string; HAP section 9.62; maximum length 64
homekit_characteristic_t dryNameState = HOMEKIT_CHARACTERISTIC_(NAME, "5 干燥");
// format: string; HAP section 9.10; maximum length 64
homekit_characteristic_t dryConfiguredName = HOMEKIT_CHARACTERISTIC_(CONFIGURED_NAME, "5 干燥");

homekit_service_t dryService = HOMEKIT_SERVICE_(SWITCH,
  .primary = false,
  .characteristics = (homekit_characteristic_t*[]) {
    &dryNameState,
    &dryConfiguredName,
    &dryOnState,
    NULL,
  },
);

// format: bool; HAP section 9.70; true = On, false = Off
homekit_characteristic_t bathOnState = HOMEKIT_CHARACTERISTIC_(ON, false);
// format: string; HAP section 9.62; maximum length 64
homekit_characteristic_t bathNameState = HOMEKIT_CHARACTERISTIC_(NAME, "6 沐浴");
// format: string; HAP section 9.10; maximum length 64
homekit_characteristic_t bathConfiguredName = HOMEKIT_CHARACTERISTIC_(CONFIGURED_NAME, "6 沐浴");

homekit_service_t bathService = HOMEKIT_SERVICE_(SWITCH,
  .primary = false,
  .characteristics = (homekit_characteristic_t*[]) {
    &bathNameState,
    &bathConfiguredName,
    &bathOnState,
    NULL,
  },
);

// format: bool; HAP section 9.70; true = On, false = Off
homekit_characteristic_t heatOnState = HOMEKIT_CHARACTERISTIC_(ON, false);
// format: string; HAP section 9.62; maximum length 64
homekit_characteristic_t heatNameState = HOMEKIT_CHARACTERISTIC_(NAME, "7 取暖");
// format: string; HAP section 9.10; maximum length 64
homekit_characteristic_t heatConfiguredName = HOMEKIT_CHARACTERISTIC_(CONFIGURED_NAME, "7 取暖");

homekit_service_t heatService = HOMEKIT_SERVICE_(SWITCH,
  .primary = false,
  .characteristics = (homekit_characteristic_t*[]) {
    &heatNameState,
    &heatConfiguredName,
    &heatOnState,
    NULL,
  },
);

homekit_accessory_t* accessories[] = {
  HOMEKIT_ACCESSORY(
    .id = 1,
    // The accessory changed: the Heater Cooler service became switches.
    .config_number = 11, // 1 ~ 65535
    .category = homekit_accessory_category_switch,
    .services = (homekit_service_t*[]) {
      &informationService,
      &powerService,
      &lightService,
      &ventilateService,
      &blowService,
      &dryService,
      &bathService,
      &heatService,
      NULL,
    },
  ),
  NULL,
};

homekit_server_config_t serverConfig = {
  .accessories = accessories,
  .password = VICTOR_ACCESSORY_SERVER_PASSWORD,
};
