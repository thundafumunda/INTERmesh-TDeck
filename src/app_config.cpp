#include "app_config.h"
#include "fs_storage.h"
#include <Preferences.h>

static Preferences prefs;

void configLoad(AppConfig& cfg) {
    // 1. Load baseline from NVS (always works even without SD/LittleFS)
    prefs.begin("intermesh", true);
    cfg.nodeName       = prefs.getString("name", cfg.nodeName);
    cfg.wifiSsid       = prefs.getString("ssid", cfg.wifiSsid);
    cfg.wifiPass       = prefs.getString("pass", cfg.wifiPass);
    cfg.tcpHost        = prefs.getString("host", cfg.tcpHost);
    cfg.tcpPort        = prefs.getUShort("port", cfg.tcpPort);
    cfg.localTcpServer = prefs.getBool("srv", cfg.localTcpServer);
    cfg.blePeerEnabled = prefs.getBool("ble", cfg.blePeerEnabled);
    cfg.audioMuted     = prefs.getBool("mute", cfg.audioMuted);
    cfg.brightness     = prefs.getUChar("brt", cfg.brightness);
    prefs.end();

    // 2. If /INTERmesh/config.json exists on SD or LittleFS (e.g. edited via
    //    bmorcelli/Launcher WUI), let the filesystem config take priority!
    fsLoadConfigJson(cfg);
}

void configSave(const AppConfig& cfg) {
    prefs.begin("intermesh", false);
    prefs.putString("name", cfg.nodeName);
    prefs.putString("ssid", cfg.wifiSsid);
    prefs.putString("pass", cfg.wifiPass);
    prefs.putString("host", cfg.tcpHost);
    prefs.putUShort("port", cfg.tcpPort);
    prefs.putBool("srv", cfg.localTcpServer);
    prefs.putBool("ble", cfg.blePeerEnabled);
    prefs.putBool("mute", cfg.audioMuted);
    prefs.putUChar("brt", cfg.brightness);
    prefs.end();

    // Mirror to SD / LittleFS config.json so it is visible in Launcher WUI
    fsSaveConfigJson(cfg);
}
