#ifndef OppleFE6300Command_h
#define OppleFE6300Command_h

// Names of the remote's commands. They are the keys of the packet's keys in
// opple-fe6300.json: the same names are used to send a command, to look up
// its key code and to keep the inferred state.
//
// Defined once here, so a rename in the code cannot miss a spot. The config
// file carries the same names and has to be renamed with it; the firmware
// checks that at startup.
//
// Plain string literals: on ESP8266 they live in flash, so no F() is needed.
namespace OppleFE6300Command {

  inline constexpr const char* PowerOff  = "powerOff";
  inline constexpr const char* Bath      = "bath";
  inline constexpr const char* Blow      = "blow";
  inline constexpr const char* Light     = "light";
  inline constexpr const char* Dry       = "dry";
  inline constexpr const char* Heat      = "heat";
  inline constexpr const char* Ventilate = "ventilate";

  // Every command of the remote, to check the config file against.
  inline constexpr const char* ALL[] = {
    PowerOff,
    Bath,
    Blow,
    Light,
    Dry,
    Heat,
    Ventilate,
  };

} // namespace OppleFE6300Command

#endif  // OppleFE6300Command_h
