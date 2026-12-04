#pragma once

#include <Arduino.h>

void beepWifiConnected();
void startWifiPortal();
void stopWifiPortal();
void handleWifiPortalAndState();
void sendTelemetryAndPollBackend();
void telemetryNetworkTask(void* pvParameters);
void applyPendingNetworkResult();
