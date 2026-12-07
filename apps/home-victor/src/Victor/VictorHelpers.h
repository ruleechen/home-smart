#ifndef VictorHelpers_h
#define VictorHelpers_h

#include <vector>
#include <Arduino.h>

namespace Victor {

  namespace VictorHelpers {

    inline String randomString(uint8_t length) {
      auto result = String(F(""));
      result.reserve(length);
      uint8_t generated = 0;
      while (generated < length) {
        // .platformio/packages/framework-arduinoespressif8266/cores/esp8266/WMath.cpp
        const byte randomValue = random(0, 26);
        const char letter = static_cast<char>(randomValue + 'a');
        result += letter;
        generated++;
      }
      return result;
    }

    inline std::vector<String> splitString(const String& str, const String& delimiter) {
      std::vector<String> parts;
      const auto delimiterLength = delimiter.length();
      auto searchFrom = 0;
      while (true) {
        const auto index = str.indexOf(delimiter, searchFrom);
        if (index == -1) {
          parts.push_back(str.substring(searchFrom));
          break;
        }
        parts.push_back(str.substring(searchFrom, index));
        searchFrom = index + delimiterLength;
      }
      return parts;
    }

    inline String toYesNoName(bool state) {
      return state ? F("Yes") : F("No");
    }

    inline String toOnOffName(bool state) {
      return state ? F("On") : F("Off");
    }

    inline String toReadyName(bool state) {
      return state ? F("Ready") : F("Not Ready");
    }

    inline String toPercentage(float state) {
      return String(state) + F("%");
    }

    inline String appendFilter(const String& value, const String& filter) {
      return value + F("|") + filter;
    }

    inline String toMillisAgo(unsigned long state) {
      return appendFilter(String(state), F("ago"));
    }

  } // namespace VictorHelpers

} // namespace Victor

#endif // VictorHelpers_h
