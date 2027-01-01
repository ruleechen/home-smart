#ifndef OppleFE6300Log_h
#define OppleFE6300Log_h

#include <Arduino.h>
#include "./OppleFE6300.h"
#include "./OppleFE6300State.h"

class OppleFE6300Log {
 public:
  OppleFE6300Log(OppleFE6300& radio, const OppleFE6300State& heater);

  void printRadioReady();
  void printNoCommands();
  void printUnknownCommand(const char* name);
  void printRadioFailed();
  void printSent(const String& command, OppleFE6300::TxResult result);
  void printStatus();
  void setReceived(const OppleFE6300::RxPacket& packet);
  void printReceived(const OppleFE6300::RxPacket& packet);
  void setStateChanged();
  void loop();

 private:
  static constexpr uint32_t KEEP_QUIET_MS = 300;
  static constexpr size_t RECEIVED_LOG_SIZE = 8;

  OppleFE6300& _radio;
  const OppleFE6300State& _heater;
  OppleFE6300::RxPacket _received[RECEIVED_LOG_SIZE] = {};
  size_t _receivedCount = 0;
  uint16_t _receivedDropped = 0;
  uint32_t _previousPressMs = 0;
  bool _statePending = false;
  bool _tracePending = false;
  uint32_t _traceSinceMs = 0;
  uint16_t _skippedSequenceTotal = 0;
  bool _skippedSequenceOwn = false;
  bool _skippedSequenceOther = false;

  void _logTrace(uint32_t sinceMs);
  void _logPendingReceived();
  void _logReceivedDropped();
  void _logSkippedSequence();
  void _logPendingState();
  void _logPendingTrace();
};

#endif  // OppleFE6300Log_h
