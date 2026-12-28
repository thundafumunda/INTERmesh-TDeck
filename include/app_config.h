#pragma once
#include <Arduino.h>

struct AppConfig {
    String nodeName     = "INTERmesh-User";
    String wifiSsid     = "";
    String wifiPass     = "";
    String tcpHost      = "rns.ratspeak.org";
    uint16_t tcpPort    = 4242;
    bool localTcpServer = true;   // Also listen on :4242 for Ratspeak Core on LAN
    bool blePeerEnabled = true;   // Ratspeak 1.1+ BLE Peer GATT transport
    bool audioMuted     = false;
    uint8_t brightness  = 215;    // 30..255
};

void configLoad(AppConfig& cfg);
void configSave(const AppConfig& cfg);
