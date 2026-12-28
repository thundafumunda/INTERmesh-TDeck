#pragma once
#include <Arduino.h>
#include <vector>
#include "app_config.h"

// Official Ratspeak 1.1+ Bluetooth Peer GATT Service UUID
#define RATSPEAK_BLE_PEER_SERVICE_UUID "13370001-c7cb-4de2-98de-5d87fa06443d"
#define RATSPEAK_BLE_PEER_RX_CHAR_UUID "13370002-c7cb-4de2-98de-5d87fa06443d"
#define RATSPEAK_BLE_PEER_TX_CHAR_UUID "13370003-c7cb-4de2-98de-5d87fa06443d"

struct ReticulumPeer {
    String destHash;      // 32-char hex Reticulum destination hash
    String displayName;   // Parsed announce label or short hash
    uint8_t hops = 0;
    String via;           // "TCP", "TCP-LAN", or "BLE"
    uint32_t lastSeenMs = 0;
};

struct PublicChannel {
    const char* name;
    const char* host;
    uint16_t port;
};
extern const PublicChannel PUBLIC_CHANNELS[];
extern const size_t PUBLIC_CHANNEL_COUNT;

struct WifiNetwork {
    String ssid;
    int32_t rssi = 0;
    bool secured = true;
};

struct ChatMessage {
    String peerHash;
    String senderLabel;
    String body;
    bool outgoing = false;
    bool delivered = false;
    uint32_t timestampMs = 0;
};

struct TransportStats {
    bool wifiConnected      = false;
    String localIp          = "0.0.0.0";
    int32_t wifiRssi        = 0;
    bool tcpClientUp        = false;
    bool tcpServerListening = false;
    int  tcpServerClients   = 0;
    bool bleAdvertising     = false;
    int  bleConnectedPeers  = 0;
    bool setupPortalActive  = false;
    uint32_t rxPackets      = 0;
    uint32_t txPackets      = 0;
    String localAddressHex  = "";
};

class ReticulumTransport {
public:
    void begin(const AppConfig& cfg);
    void reconfigure(const AppConfig& cfg);
    void loop();

    void setBleEnabled(bool enabled);
    void startWifiScan();
    bool wifiScanReady();
    const std::vector<WifiNetwork>& wifiNetworks() const { return _wifiNetworks; }
    bool wifiScanning() const { return _wifiScanning; }
    void connectWifi(const String& ssid, const String& pass);
    void startSetupPortal();
    void stopSetupPortal();

    bool sendAnnounce();
    bool sendMessage(const String& peerHash, const String& text);

    const TransportStats& stats() const { return _stats; }
    const std::vector<ReticulumPeer>& peers() const { return _peers; }
    const std::vector<ChatMessage>& messages() const { return _messages; }

    bool consumeUiDirty();
    bool consumeNewIncomingAlert();

    void handleIncomingRawPacket(const uint8_t* data, size_t len, const char* via);

private:
    AppConfig _cfg;
    TransportStats _stats;
    std::vector<ReticulumPeer> _peers;
    std::vector<ChatMessage> _messages;
    bool _uiDirty = true;
    bool _incomingAlert = false;
    std::vector<WifiNetwork> _wifiNetworks;
    bool _wifiScanning = false;

    void initLocalIdentity();
    void initWiFi();
    void initBLE();
    void stopBLE();
    void pollTcpClient();
    void pollTcpServer();
    void sendHdlcFrameOverTcp(const uint8_t* payload, size_t len);
    void sendFrameOverBle(const uint8_t* payload, size_t len);
    void parseReticulumPacket(const uint8_t* pkt, size_t len, const char* via);
    void upsertPeer(const String& hashHex, const String& name, uint8_t hops, const char* via);
};

extern ReticulumTransport transport;
