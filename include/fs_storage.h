#pragma once
#include <Arduino.h>
#include <vector>
#include "app_config.h"

// =============================================================================
// Launcher-Safe Unified File System (microSD /INTERmesh + LittleFS + NVS)
// =============================================================================
// Designed to work seamlessly under bmorcelli/Launcher:
//  - Primary: FAT32 microSD (/INTERmesh/) — directly editable via Launcher WUI!
//  - Secondary: LittleFS (/intermesh/) — safely probes Launcher's data partition
//    ("littlefs" or "spiffs") without crashing if none exists.
//  - Fallback: ESP32 NVS Preferences (always available).
// =============================================================================

#define INTERMESH_SD_DIR       "/INTERmesh"
#define INTERMESH_SD_CFG       "/INTERmesh/config.json"
#define INTERMESH_SD_SOUND     "/INTERmesh/startup.mp3"
#define INTERMESH_SD_CHATLOG   "/INTERmesh/chatlog.txt"
#define INTERMESH_SD_PEERS     "/INTERmesh/peers.json"

#define INTERMESH_LFS_DIR      "/intermesh"
#define INTERMESH_LFS_CFG      "/intermesh/config.json"
#define INTERMESH_LFS_SOUND    "/intermesh/startup.mp3"
#define INTERMESH_LFS_CHATLOG  "/intermesh/chatlog.txt"

struct StorageStatus {
    bool sdMounted       = false;
    bool littleFsMounted = false;
    String activeLabel   = "NVS Only";
    uint32_t sdTotalMB   = 0;
    uint32_t sdUsedMB    = 0;
    uint32_t lfsTotalKB  = 0;
    uint32_t lfsUsedKB   = 0;
    String runningPart   = "unknown";
};

void fsInit(bool sdAlreadyMounted);
const StorageStatus& fsGetStatus();

// Config JSON persistence (SD -> LittleFS -> NVS)
bool fsLoadConfigJson(AppConfig& cfg);
bool fsSaveConfigJson(const AppConfig& cfg);

// Provision default /INTERmesh/ files (config.json + startup.mp3) for Launcher WUI editing
void fsEnsureDefaultAssets(const AppConfig& cfg);

// Append chat message to /INTERmesh/chatlog.txt (or LittleFS)
void fsAppendChatLog(const String& sender, const String& peerHash, const String& body, bool outgoing);

// Check custom startup MP3 availability on filesystem
bool fsHasSdStartupMp3();
bool fsHasLfsStartupMp3();

// Cleanly switch boot partition back to bmorcelli/Launcher and restart
void fsRebootToLauncher();
