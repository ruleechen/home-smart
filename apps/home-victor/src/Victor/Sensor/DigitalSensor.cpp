#include "./DigitalSensor.h"

#include "../Console/Console.h"
#include "../Storage/PinStorage/PinStorage.h"

namespace Victor::Components {

  DigitalSensor::DigitalSensor(const char* filePath) : StateSensor(false) {
    const auto storage = new PinStorage(filePath);
    const auto config = storage->load();
    delete storage;
    if (config != nullptr && config->enable) {
      _input = new DigitalInput(config);
      setDebounce(config->debounce);
      if (config->interruptMode > 0) {
        _changed = STATE_CHANGE_NO;
        const auto interruptPin = digitalPinToInterrupt(config->pin);
        Victor::HAL::attachScheduledInterrupt(interruptPin, [&](const Victor::HAL::InterruptInfo info) {
          this->_interruptHandler(info);
        }, config->interruptMode);
      }
    }
  }

  DigitalSensor::~DigitalSensor() {
    if (_input != nullptr) {
      delete _input;
      _input = nullptr;
    }
    // unregister interrupt
    // detachInterrupt(digitalPinToInterrupt(1));
  }

  bool DigitalSensor::isAvailable() {
    return _input != nullptr;
  }

  bool DigitalSensor::readState() {
    return _input != nullptr
      ? _input->getValue()
      : false;
  }

  void DigitalSensor::loop() {
    Victor::HAL::processScheduledInterrupts();
    StateSensor<bool>::loop();
  }

  void DigitalSensor::_interruptHandler(const Victor::HAL::InterruptInfo info) {
    _changed = STATE_CHANGE_YES;
    console.log()
      .bracket(F("interrupt"))
      .section(F("pin"), String(info.pin))
      .section(F("value"), String(info.value));
  }

} // namespace Victor::Components
