#include "fs_storage.h"
#include "startup_sound.h"
#include <SD.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>

static StorageStatus gFsStatus;

static bool tryMountLittleFS() {
    // Launcher may create a data partition labeled "littlefs" or "spiffs".
    // Probe safely BEFORE calling LittleFS.begin so we never panic/reboot-loop.
    const char* labels[] = { "littlefs", "spiffs" };
    for (const char* lbl : labels) {
        const esp_partition_t* part = esp_partition_find_first(
            ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, lbl);
        if (part) {
            if (LittleFS.begin(true, "/littlefs", 8, lbl)) {
                gFsStatus.littleFsMounted = true;
                gFsStatus.lfsTotalKB = (uint32_t)(LittleFS.totalBytes() / 1024);
                gFsStatus.lfsUsedKB  = (uint32_t)(LittleFS.usedBytes() / 1024);
                return true;
            }
        }
    }
    return false;
}

void fsInit(bool sdAlreadyMounted) {
    // Identify active OTA partition (useful to confirm Launcher boot slot)
    const esp_partition_t* running = esp_ota_get_running_partition();
    if (running) {
        gFsStatus.runningPart = String(running->label);
    }

    gFsStatus.sdMounted = sdAlreadyMounted;
    if (gFsStatus.sdMounted) {
        gFsStatus.sdTotalMB = (uint32_t)(SD.totalBytes() / (1024ULL * 1024ULL));
        gFsStatus.sdUsedMB  = (uint32_t)(SD.usedBytes() / (1024ULL * 1024ULL));
        if (!SD.exists(INTERMESH_SD_DIR)) {
            SD.mkdir(INTERMESH_SD_DIR);
        }
    }

    tryMountLittleFS();
    if (gFsStatus.littleFsMounted && !LittleFS.exists(INTERMESH_LFS_DIR)) {
        LittleFS.mkdir(INTERMESH_LFS_DIR);
    }

    if (gFsStatus.sdMounted && gFsStatus.littleFsMounted) {
        gFsStatus.activeLabel = "SD + LittleFS";
    } else if (gFsStatus.sdMounted) {
        gFsStatus.activeLabel = "SD (/INTERmesh)";
    } else if (gFsStatus.littleFsMounted) {
        gFsStatus.activeLabel = "LittleFS";
    } else {
        gFsStatus.activeLabel = "NVS Only";
    }
}

const StorageStatus& fsGetStatus() {
    return gFsStatus;
}

static bool parseJsonFile(File& f, AppConfig& cfg) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    if (err) return false;
    if (doc["nodeName"].is<const char*>())     cfg.nodeName       = doc["nodeName"].as<String>();
    if (doc["wifiSsid"].is<const char*>())     cfg.wifiSsid       = doc["wifiSsid"].as<String>();
    if (doc["wifiPass"].is<const char*>())     cfg.wifiPass       = doc["wifiPass"].as<String>();
    if (doc["tcpHost"].is<const char*>())      cfg.tcpHost        = doc["tcpHost"].as<String>();
    if (doc["tcpPort"].is<uint16_t>())         cfg.tcpPort        = doc["tcpPort"].as<uint16_t>();
    if (doc["localTcpServer"].is<bool>())      cfg.localTcpServer = doc["localTcpServer"].as<bool>();
    if (doc["blePeerEnabled"].is<bool>())      cfg.blePeerEnabled = doc["blePeerEnabled"].as<bool>();
    if (doc["audioMuted"].is<bool>())          cfg.audioMuted     = doc["audioMuted"].as<bool>();
    if (doc["brightness"].is<uint8_t>())       cfg.brightness     = doc["brightness"].as<uint8_t>();
    return true;
}

static bool writeJsonFile(File& f, const AppConfig& cfg) {
    JsonDocument doc;
    doc["nodeName"]       = cfg.nodeName;
    doc["wifiSsid"]       = cfg.wifiSsid;
    doc["wifiPass"]       = cfg.wifiPass;
    doc["tcpHost"]        = cfg.tcpHost;
    doc["tcpPort"]        = cfg.tcpPort;
    doc["localTcpServer"] = cfg.localTcpServer;
    doc["blePeerEnabled"] = cfg.blePeerEnabled;
    doc["audioMuted"]     = cfg.audioMuted;
    doc["brightness"]     = cfg.brightness;
    return serializeJsonPretty(doc, f) > 0;
}

bool fsLoadConfigJson(AppConfig& cfg) {
    if (gFsStatus.sdMounted && SD.exists(INTERMESH_SD_CFG)) {
        File f = SD.open(INTERMESH_SD_CFG, FILE_READ);
        if (f) {
            bool ok = parseJsonFile(f, cfg);
            f.close();
            if (ok) return true;
        }
    }
    if (gFsStatus.littleFsMounted && LittleFS.exists(INTERMESH_LFS_CFG)) {
        File f = LittleFS.open(INTERMESH_LFS_CFG, FILE_READ);
        if (f) {
            bool ok = parseJsonFile(f, cfg);
            f.close();
            if (ok) return true;
        }
    }
    return false;
}

bool fsSaveConfigJson(const AppConfig& cfg) {
    bool anyOk = false;
    if (gFsStatus.sdMounted) {
        if (!SD.exists(INTERMESH_SD_DIR)) SD.mkdir(INTERMESH_SD_DIR);
        File f = SD.open(INTERMESH_SD_CFG, FILE_WRITE);
        if (f) {
            anyOk |= writeJsonFile(f, cfg);
            f.close();
        }
    }
    if (gFsStatus.littleFsMounted) {
        if (!LittleFS.exists(INTERMESH_LFS_DIR)) LittleFS.mkdir(INTERMESH_LFS_DIR);
        File f = LittleFS.open(INTERMESH_LFS_CFG, FILE_WRITE);
        if (f) {
            anyOk |= writeJsonFile(f, cfg);
            f.close();
        }
    }
    return anyOk;
}

void fsEnsureDefaultAssets(const AppConfig& cfg) {
    // Export editable config.json and default startup.mp3 to SD (for Launcher WUI)
    if (gFsStatus.sdMounted) {
        if (!SD.exists(INTERMESH_SD_DIR)) SD.mkdir(INTERMESH_SD_DIR);
        if (!SD.exists(INTERMESH_SD_CFG)) {
            File f = SD.open(INTERMESH_SD_CFG, FILE_WRITE);
            if (f) {
                writeJsonFile(f, cfg);
                f.close();
            }
        }
        if (!SD.exists(INTERMESH_SD_SOUND)) {
            File f = SD.open(INTERMESH_SD_SOUND, FILE_WRITE);
            if (f) {
                f.write(STARTUP_SOUND_MP3, STARTUP_SOUND_MP3_LEN);
                f.close();
            }
        }
    }
}

void fsAppendChatLog(const String& sender, const String& peerHash, const String& body, bool outgoing) {
    String line = String("[") + String(millis() / 1000) + "s] " +
                  (outgoing ? "OUT " : "IN  ") + sender + " (" + peerHash.substring(0, 8) + "): " + body + "\n";

    if (gFsStatus.sdMounted) {
        File f = SD.open(INTERMESH_SD_CHATLOG, FILE_APPEND);
        if (f) {
            f.print(line);
            f.close();
            return;
        }
    }
    if (gFsStatus.littleFsMounted) {
        File f = LittleFS.open(INTERMESH_LFS_CHATLOG, FILE_APPEND);
        if (f) {
            f.print(line);
            f.close();
        }
    }
}

bool fsHasSdStartupMp3() {
    return gFsStatus.sdMounted && SD.exists(INTERMESH_SD_SOUND);
}

bool fsHasLfsStartupMp3() {
    return gFsStatus.littleFsMounted && LittleFS.exists(INTERMESH_LFS_SOUND);
}

void fsRebootToLauncher() {
    // bmorcelli/Launcher typically resides in app0/ota_0 or factory partition.
    // Find a valid Launcher app partition other than our current running slot if available.
    const esp_partition_t* running = esp_ota_get_running_partition();
    const esp_partition_t* target  = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);

    if (!target || target == running) {
        const esp_partition_t* ota0 = esp_partition_find_first(
            ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr);
        if (ota0 && ota0 != running) {
            target = ota0;
        }
    }
    if (target && target != running) {
        esp_ota_set_boot_partition(target);
    }
    delay(150);
    esp_restart();
}
