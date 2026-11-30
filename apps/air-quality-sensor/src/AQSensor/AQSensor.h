#ifndef AQSensor_h
#define AQSensor_h

#include <Arduino.h>

#include <SparkFun_SGP30_Arduino_Library.h>
#include <Victor/Timer/IntervalOverAuto.h>
#include <Victor/Timer/IntervalOver.h>
#include "../ClimateStorage/ClimateStorage.h"

namespace Victor::Components {

  class AQSensor {
   public:
    AQSensor();
    ~AQSensor();
    bool begin();
    void reset();
    MeasureState measure();
    float getCO2();
    float getTVOC();
    void setRelHumidity(float relHumidity, float temperature);
    static double getAbsoluteHumidity(float relativeHumidity, float temperature);
    static uint16_t doubleToFixedPoint(double number);

   private:
    void _init();
    IntervalOverAuto* _measureInterval = nullptr;
    IntervalOverAuto* _resetInterval = nullptr;
    IntervalOver* _storeInterval = nullptr;
    SGP30* _sgp30 = nullptr;
  };

} // namespace Victor::Components

#endif // AQSensor_h
