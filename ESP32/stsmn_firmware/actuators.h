// Relay, LEDs and buzzer. The relay takes a LOGICAL value:
//   allow = true  -> supply allowed
//   allow = false -> cutoff
// and maps it to the real GPIO level using RELAY_ACTIVE_LOW from config.h.
#pragma once
#include <Arduino.h>
#include "config.h"
#include "risk_engine.h"

class Actuators {
 public:
  // Call FIRST in setup(): put the relay into cutoff before anything else.
  void begin(bool activeLow = RELAY_ACTIVE_LOW) {
    activeLow_ = activeLow;
    if (useRelease()) {
      pinMode(PIN_RELAY, INPUT);   // released = cutoff: truly floating (no pull-up), so a 5V module's own pull-up/opto sees no current and the relay drops
    } else {
      // Latch the CUT level into the output register BEFORE the pin becomes an output, so the relay never
      // sees a pulse of the "energised" level during boot (relevant for active-low modules).
      digitalWrite(PIN_RELAY, activeLow_ ? HIGH : LOW);
      pinMode(PIN_RELAY, OUTPUT);
    }
    relayAllowed_ = false;
    pinMode(PIN_LED_GREEN, OUTPUT);
    pinMode(PIN_LED_YELLOW, OUTPUT);
    pinMode(PIN_LED_RED, OUTPUT);
    pinMode(PIN_BUZZER, OUTPUT);
    setBuzzer(false);
    allLeds(false);
  }

  void setRelayAllowed(bool allow) {
    if (useRelease()) {
      if (allow && !relayAllowed_) { pinMode(PIN_RELAY, OUTPUT); digitalWrite(PIN_RELAY, LOW); }   // coil energised
      else if (!allow) { pinMode(PIN_RELAY, INPUT); }          // released (floating) = cutoff; no 3.3V pull-up that could keep the opto LED half on
    } else {
      const int onLevel  = activeLow_ ? LOW : HIGH;   // coil energized = supply allowed
      const int offLevel = activeLow_ ? HIGH : LOW;
      digitalWrite(PIN_RELAY, allow ? onLevel : offLevel);
    }
    relayAllowed_ = allow;
  }
  bool relayAllowed() const { return relayAllowed_; }
  bool activeLow() const { return activeLow_; }

  // True if the relay pin no longer reads back the level we commanded.
  bool relayMismatch() const {
    if (useRelease()) return relayAllowed_ && digitalRead(PIN_RELAY) != LOW;   // a released pin has no level to compare
    const int onLevel  = activeLow_ ? LOW : HIGH;
    const int offLevel = activeLow_ ? HIGH : LOW;
    return digitalRead(PIN_RELAY) != (relayAllowed_ ? onLevel : offLevel);
  }

  // Green = SAFE, Yellow = WARNING, Red (blinking) + buzzer = EMERGENCY.
  void applyStatus(Status s, bool alarm, uint32_t now) {
    bool blink = ((now / 250) % 2) == 0;
    digitalWrite(PIN_LED_GREEN,  s == Status::SAFE ? (relayAllowed_ ? HIGH : (blink ? HIGH : LOW)) : LOW);   // solid green = relay ON, blinking green = SAFE but relay still arming
    digitalWrite(PIN_LED_YELLOW, s == Status::WARNING ? HIGH : LOW);
    digitalWrite(PIN_LED_RED,    s == Status::EMERGENCY ? (blink ? HIGH : LOW) : LOW);
    setBuzzer(alarm && blink);  // pulsing alarm tone
  }

 private:
  bool useRelease() const { return activeLow_ && RELAY_OPEN_DRAIN_OFF; }
  bool activeLow_ = RELAY_ACTIVE_LOW;
  void setBuzzer(bool on) { digitalWrite(PIN_BUZZER, (on == BUZZER_ACTIVE_HIGH) ? HIGH : LOW); }
  void allLeds(bool on) {
    digitalWrite(PIN_LED_GREEN, on); digitalWrite(PIN_LED_YELLOW, on); digitalWrite(PIN_LED_RED, on);
  }
  bool relayAllowed_ = false;
};
