#ifndef MAIN_H
#define MAIN_H

#include <Arduino.h>
#include "core/config_manager.h"
#include "network/network_manager.h"
#include "NUTServer.h"
#include "DiagnosticLED.h"

// Definizioni globali ed intestazioni del firmware
#define MONITOR_BAUD_RATE 115200

// Calcola lo stato diagnostico del sistema a partire dallo stato Wi-Fi e UPS.
// Base state only (no UPS status): the LED shown in loop() comes from ledComputeState()
// in LedPolicy.h, which also uses the UPS status and the user settings.
LedState computeSystemState(bool wifiConnected, bool upsConnected);

#endif // MAIN_H


