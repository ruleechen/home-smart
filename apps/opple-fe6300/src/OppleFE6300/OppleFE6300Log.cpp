#include "./OppleFE6300Log.h"

#include <Victor/Console/Console.h>
#include "../OppleHelper/OppleHelper.h"

using Victor::console;
using OppleHelper::hex;
using OppleHelper::hex16;
using OppleHelper::hex32;

OppleFE6300Log::OppleFE6300Log(OppleFE6300& radio, const OppleFE6300State& heater)
  : _radio(radio), _heater(heater) {}

void OppleFE6300Log::printRadioReady() {
  console.log()
    .bracket(F("radio"))
    .section(F("ready"))
    .section(F("channel"), String(_radio.channel()))
    .section(F("commands"), String(_radio.commandCount()))
    .section(F("listening"));
}

void OppleFE6300Log::printNoCommands() {
  console.error()
    .bracket(F("radio"))
    .section(F("no commands loaded; upload the filesystem image: pio run -e opple-fe6300 -t uploadfs"));
}

void OppleFE6300Log::printUnknownCommand(const char* name) {
  console.error()
    .bracket(F("radio"))
    .section(F("unknown command"))
    .section(name)
    .section(F("hint"), F("update opple-fe6300.json and upload the filesystem"));
}

void OppleFE6300Log::printRadioFailed() {
  console.error()
    .bracket(F("radio"))
    .section(F("register check failed; radio disabled"));
}

void OppleFE6300Log::printSent(const String& command, OppleFE6300::TxResult result) {
  const auto d = _radio.diagnostics();
  const auto hasSentSequence = result != OppleFE6300::TxResult::NotReady &&
    result != OppleFE6300::TxResult::UnknownCommand && d.hasTxSequence;
  console.log()
    .bracket(F("send"))
    .section(command)
    .section(F("result"), OppleFE6300::describe(result))
    .section(F("sequence"), hasSentSequence ? hex16(d.txSequence) : String(F("-")));
}

void OppleFE6300Log::printStatus() {
  const auto d = _radio.diagnostics();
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
    .section(F("state"),    _heater.describe());
}

void OppleFE6300Log::setReceived(const OppleFE6300::RxPacket& packet) {
  if (_receivedCount < RECEIVED_LOG_SIZE) {
    _received[_receivedCount++] = packet;
  } else {
    _receivedDropped++;
  }
  const uint32_t sinceMs = _previousPressMs;
  _previousPressMs = millis();
  if (packet.skipped == 0) {
    return;
  }
  if (!_tracePending) {
    _tracePending = true;
    _traceSinceMs = sinceMs;
  }
  _skippedSequenceTotal += packet.skipped;
  _skippedSequenceOwn = _skippedSequenceOwn || packet.own;
  _skippedSequenceOther = _skippedSequenceOther || !packet.own;
}

void OppleFE6300Log::printReceived(const OppleFE6300::RxPacket& packet) {
  const auto known = packet.key != nullptr;
  auto line = console.log()
    .bracket(F("rx"))
    .section(known ? packet.key->name : String(F("unknown")))
    .section(F("remote"), packet.remoteFormat ? hex32(packet.address()) : String(F("-")))
    .section(F("sequence"), packet.remoteFormat ? hex16(packet.sequence()) : String(F("-")))
    .section(F("prev copies"), String(packet.previousCopies));
  if (!known) {
    line.section(F("payload"), hex(packet.payload, packet.length));
  }
}

void OppleFE6300Log::setStateChanged() {
  _statePending = true;
}

void OppleFE6300Log::loop() {
  if (millis() - _radio.lastPacketMs() < KEEP_QUIET_MS) {
    return;
  }
  if (_receivedCount > 0) {
    _logPendingReceived();
  }
  if (_receivedDropped > 0) {
    _logReceivedDropped();
  }
  if (_statePending) {
    _logPendingState();
  }
  if (_tracePending) {
    _logPendingTrace();
  }
}

void OppleFE6300Log::_logPendingReceived() {
  for (size_t i = 0; i < _receivedCount; i++) {
    printReceived(_received[i]);
  }
  _receivedCount = 0;
}

void OppleFE6300Log::_logReceivedDropped() {
  console.log()
    .bracket(F("rx"))
    .section(F("logs dropped"), String(_receivedDropped));
  _receivedDropped = 0;
}

void OppleFE6300Log::_logTrace(uint32_t sinceMs) {
  for (size_t i = 0; i < _radio.traceCount(); i++) {
    const auto& e = _radio.traceAt(i);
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

void OppleFE6300Log::_logSkippedSequence() {
  if (_skippedSequenceTotal == 0) {
    return;
  }
  const auto& rx = _radio.rxStats();
  const auto source = _skippedSequenceOwn && _skippedSequenceOther
    ? String(F("mixed remotes"))
    : String(_skippedSequenceOwn ? F("own remote") : F("other remote"));
  console.log()
    .bracket(F("rx"))
    .section(F("sequence skipped"), String(_skippedSequenceTotal))
    .section(F("crc"), String(rx.crcErrors))
    .section(F("empty"), String(rx.empty))
    .section(F("oversize"), String(rx.oversize))
    .section(source);
  _skippedSequenceTotal = 0;
  _skippedSequenceOwn = false;
  _skippedSequenceOther = false;
}

void OppleFE6300Log::_logPendingState() {
  _statePending = false;
  console.log()
    .bracket(F("state"))
    .section(F("remote"), _heater.describe());
}

void OppleFE6300Log::_logPendingTrace() {
  _tracePending = false;
  _logSkippedSequence();
  _logTrace(_traceSinceMs);
}
