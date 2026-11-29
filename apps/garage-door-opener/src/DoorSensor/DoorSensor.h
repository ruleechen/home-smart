#ifndef DoorSensor_h
#define DoorSensor_h

#include <Arduino.h>
#include <FunctionalInterrupt.h>
#include <Victor/Storage/PinStorage/PinStorage.h>
#include <Victor/Pin/DigitalInput.h>
#include <Victor/Sensor/StateSensor.h>
#include "../DoorStorage/DoorStorage.h"

namespace Victor::Components {
  class DoorSensor : public StateSensor<CurrentDoorState> {
   public:
    DoorSensor();
    ~DoorSensor();
    CurrentDoorState readState() override;

   private:
    DigitalInput* _openSensor = nullptr;
    DigitalInput* _closedSensor = nullptr;
    void _interruptHandler(const InterruptInfo info);
  };

} // namespace Victor::Components

#endif // DoorSensor_h
