#include "reticulum_transport.h"
#include "ratspeak_ffi.h"
#include "fs_storage.h"
#include <WiFi.h>
#include <WebServer.h>
#include <NimBLEDevice.h>
#include <esp_mac.h>
#include <HTTPClient.h>
#include <time.h>

ReticulumTransport transport;

// Public Reticulum / Ratspeak channels (TCP hubs) - tap-to-join in Setup
const PublicChannel PUBLIC_CHANNELS[] = {
    {"Ratspeak Emerald",   "2.ratspeak.org", 4242},
    {"Ratspeak Ruby",      "1.ratspeak.org", 4141},
    {"Ratspeak Diamond",   "3.ratspeak.org", 4343},
    {"Between The Borders","reticulum.betweentheborders.com", 4242},
    {"RMAP World",         "rmap.world", 4242},
    {"Simply Equipped",    "rns.simplyequipped.com", 4242},
    {"Beleth",             "rns.beleth.net", 4242},
    {"MichMesh (US)",      "rns.michmesh.net", 7822},
    {"AceHoss (US)",       "rns.acehoss.net", 4242},
    {"FireZen (US)",       "firezen.com", 4242},
    {"WashMesh (US)",      "reticulum.washmesh.net", 7242},
    {"DFW Central (US)",   "dfw.us.g00n.cloud", 6969},
};
const size_t PUBLIC_CHANNEL_COUNT = sizeof(PUBLIC_CHANNELS) / sizeof(PUBLIC_CHANNELS[0]);
static int tcpFailCount = 0;

// Reticulum HDLC Framing Constants
static constexpr uint8_t HDLC_FLAG     = 0x7E;
static constexpr uint8_t HDLC_ESC      = 0x7D;
static constexpr uint8_t HDLC_ESC_MASK = 0x20;
static constexpr size_t  MAX_RNS_MTU   = 600;

static WiFiClient tcpClient;
static WiFiServer tcpServer(4242);
static WiFiClient tcpServerPeer;
static WebServer  setupWeb(80);

static NimBLEServer*         bleServer = nullptr;
static NimBLECharacteristic* bleTxChar = nullptr;

static uint8_t hdlcBufClient[MAX_RNS_MTU];
static size_t  hdlcLenClient = 0;
static bool    hdlcEscClient = false;

static uint8_t hdlcBufServer[MAX_RNS_MTU];
static size_t  hdlcLenServer = 0;
static bool    hdlcEscServer = false;

static uint32_t lastTcpReconnectMs = 0;
static uint32_t lastWifiAttemptMs  = 0;

class BleServerCb : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* srv, ble_gap_conn_desc* desc) override {
        // Keep advertising for other peers, request stable conn params for Android
        NimBLEDevice::startAdvertising();
        srv->updateConnParams(desc->conn_handle, 24, 40, 0, 400);
    }
    void onDisconnect(NimBLEServer* srv, ble_gap_conn_desc* desc) override {
        NimBLEDevice::startAdvertising();
    }
    uint32_t onPassKeyRequest() override { return 123456; }
    void onAuthenticationComplete(ble_gap_conn_desc* desc) override {
        NimBLEDevice::startAdvertising();
    }
};

static uint8_t bleFragBuf[1000];
static size_t bleFragLen = 0;
static uint16_t bleFragTotal = 0, bleFragNext = 0;
class BleRxCb : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* chr) override {
        std::string val = chr->getValue();
        const uint8_t* d = reinterpret_cast<const uint8_t*>(val.data());
        size_t n = val.size();
        if (n == 0 || (n == 1 && d[0] == 0x00)) return; // keepalive
        bool hdr = n >= 5 && d[0] >= 1 && d[0] <= 3;
        uint16_t seq = hdr ? (d[1] << 8 | d[2]) : 0;
        uint16_t tot = hdr ? (d[3] << 8 | d[4]) : 0;
        bool valid = hdr && tot >= 2 && tot <= 64 &&
            ((d[0]==1 && seq==0) || (d[0]==2 && tot>=3 && seq>=1 && seq<=tot-2) || (d[0]==3 && seq==tot-1));
        if (!valid) { bleFragLen=0; bleFragTotal=0;
            transport.handleIncomingRawPacket(d, n, "BLE"); return; }
        if (d[0] == 1) { bleFragLen=0; bleFragTotal=tot; bleFragNext=1;
            memcpy(bleFragBuf, d+5, n-5); bleFragLen=n-5; return; }
        if (tot != bleFragTotal || seq != bleFragNext) { bleFragLen=0; bleFragTotal=0;
            transport.handleIncomingRawPacket(d, n, "BLE"); return; }
        if (bleFragLen + n - 5 <= sizeof(bleFragBuf)) {
            memcpy(bleFragBuf+bleFragLen, d+5, n-5); bleFragLen += n-5;
        }
        bleFragNext++;
        if (d[0] == 3) { transport.handleIncomingRawPacket(bleFragBuf, bleFragLen, "BLE");
            bleFragLen=0; bleFragTotal=0; }
    }
};

static BleServerCb gBleServerCb;
static BleRxCb     gBleRxCb;

// ---- Beginner-Friendly Phone Setup Portal (192.168.4.1) ----
static const char SETUP_HTML[] PROGMEM = R"HTML(
<!DOCTYPE html><html><head><meta name="viewport" content="width=device-width,initial-scale=1">
<title>INTERmesh TCP Setup</title>
<style>
body{font-family:system-ui,sans-serif;background:#1a162c;color:#eef2ff;padding:20px;max-width:420px;margin:auto}
h2{color:#4ff6fb;margin-bottom:6px}p{color:#9aa0c4;font-size:14px}
label{display:block;margin-top:12px;font-size:13px;color:#b8c2e0}
input{width:100%;padding:10px;margin-top:4px;border-radius:8px;border:1px solid #38315a;background:#241f3d;color:#fff;box-sizing:border-box}
button{width:100%;margin-top:18px;padding:12px;border:none;border-radius:8px;background:#4ff6fb;color:#1a162c;font-weight:700;font-size:15px}
</style></head><body>
<h2>INTERmesh TCP Setup</h2>
<p>Connect your T-Deck Plus to Wi-Fi and your Ratspeak / Reticulum TCP hub (No LoRa).</p>
<form method="POST" action="/save">
<label>Display Name</label><input name="name" placeholder="INTERmesh-User">
<label>Wi-Fi Network (SSID)</label><input name="ssid" required>
<label>Wi-Fi Password</label><input name="pass" type="password">
<label>Reticulum / Ratspeak TCP Host</label><input name="host" value="rns.ratspeak.org">
<label>TCP Port</label><input name="port" type="number" value="4242">
<button type="submit">Save &amp; Connect</button>
</form></body></html>
)HTML";

void ReticulumTransport::initLocalIdentity() {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char hex[33];
    snprintf(hex, sizeof(hex),
             "%02x%02x%02x%02x%02x%02x696e7465726d%02x%02x%02x%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
             mac[5] ^ 0xA5, mac[4] ^ 0x5A, mac[3] ^ 0x3C, mac[2] ^ 0xC3);
    _stats.localAddressHex = String(hex);
}

void ReticulumTransport::begin(const AppConfig& cfg) {
    _cfg = cfg;
    initLocalIdentity();

    ChatMessage welcome;
    welcome.peerHash    = "system";
    welcome.senderLabel = "INTERmesh";
    welcome.body        = "TCP-Only Reticulum active (No LoRa). Edit Wi-Fi in Setup or /INTERmesh/config.json.";
    welcome.outgoing    = false;
    welcome.delivered   = true;
    welcome.timestampMs = millis();
    _messages.push_back(welcome);

    initWiFi();
    if (_cfg.blePeerEnabled) {
        initBLE();
    }

#ifdef USE_RATSPEAK_LITE_FFI
    rs_lite_init(
        _cfg.nodeName.c_str(),
        nullptr,
        [](const uint8_t* frame, size_t len, void* ctx) {
            auto* self = static_cast<ReticulumTransport*>(ctx);
            self->sendHdlcFrameOverTcp(frame, len);
            self->sendFrameOverBle(frame, len);
        },
        [](const char* sender_hex, const char* sender_name, const char* body, uint32_t ts, void* ctx) {
            auto* self = static_cast<ReticulumTransport*>(ctx);
            ChatMessage m;
            m.peerHash    = sender_hex ? sender_hex : "";
            m.senderLabel = sender_name ? sender_name : "Peer";
            m.body        = body ? body : "";
            m.outgoing    = false;
            m.delivered   = true;
            m.timestampMs = ts;
            self->_messages.push_back(m);
            fsAppendChatLog(m.senderLabel, m.peerHash, m.body, false);
            self->_incomingAlert = true;
            self->_uiDirty = true;
        },
        this
    );
#endif
}

void ReticulumTransport::reconfigure(const AppConfig& cfg) {
    _cfg = cfg;
    if (tcpClient.connected()) tcpClient.stop();
    _stats.tcpClientUp = false;

    initWiFi();
    setBleEnabled(_cfg.blePeerEnabled);
    _uiDirty = true;
}

void ReticulumTransport::initWiFi() {
    if (_cfg.wifiSsid.isEmpty()) {
        startSetupPortal();
        return;
    }
    stopSetupPortal();
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(true);
    WiFi.setTxPower(WIFI_POWER_11dBm);
    WiFi.setHostname(_cfg.nodeName.c_str());
    WiFi.disconnect(false, false);
    delay(100);
    WiFi.begin(_cfg.wifiSsid.c_str(), _cfg.wifiPass.c_str());
    lastWifiAttemptMs = millis();
    _stats.tcpServerListening = false;
}

void ReticulumTransport::connectWifi(const String& ssid, const String& pass) {
    _cfg.wifiSsid = ssid;
    _cfg.wifiPass = pass;
    configSave(_cfg);
    initWiFi();
    _uiDirty = true;
}

void ReticulumTransport::startWifiScan() {
    if (_wifiScanning) return;
    stopSetupPortal();
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, false);
    delay(50);
    _wifiNetworks.clear();
    _wifiScanning = true;
    WiFi.scanNetworks(true, false);
    _uiDirty = true;
}

bool ReticulumTransport::wifiScanReady() {
    if (!_wifiScanning) return false;
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return false;
    _wifiScanning = false;
    _wifiNetworks.clear();
    if (n > 0) {
        for (int i = 0; i < n && (int)_wifiNetworks.size() < 20; i++) {
            String ssid = WiFi.SSID(i);
            if (ssid.isEmpty()) continue;
            bool dup = false;
            for (auto& w : _wifiNetworks) if (w.ssid == ssid) { dup = true; if (WiFi.RSSI(i) > w.rssi) w.rssi = WiFi.RSSI(i); break; }
            if (!dup) { WifiNetwork w; w.ssid = ssid; w.rssi = WiFi.RSSI(i); w.secured = WiFi.encryptionType(i) != WIFI_AUTH_OPEN; _wifiNetworks.push_back(w); }
        }
        // strongest first (simple bubble sort, max 20)
        for (size_t i = 0; i < _wifiNetworks.size(); i++)
            for (size_t j = i + 1; j < _wifiNetworks.size(); j++)
                if (_wifiNetworks[j].rssi > _wifiNetworks[i].rssi) std::swap(_wifiNetworks[i], _wifiNetworks[j]);
    }
    WiFi.scanDelete();
    _uiDirty = true;
    return true;
}

void ReticulumTransport::startSetupPortal() {
    WiFi.mode(WIFI_AP);
    WiFi.softAP("INTERmesh-Setup");
    _stats.setupPortalActive = true;
    _stats.localIp = WiFi.softAPIP().toString();

    setupWeb.on("/", HTTP_GET, []() {
        setupWeb.send(200, "text/html", SETUP_HTML);
    });
    setupWeb.on("/save", HTTP_POST, [this]() {
        if (setupWeb.hasArg("name") && setupWeb.arg("name").length() > 0)
            _cfg.nodeName = setupWeb.arg("name");
        if (setupWeb.hasArg("ssid")) _cfg.wifiSsid = setupWeb.arg("ssid");
        if (setupWeb.hasArg("pass")) _cfg.wifiPass = setupWeb.arg("pass");
        if (setupWeb.hasArg("host") && setupWeb.arg("host").length() > 0)
            _cfg.tcpHost = setupWeb.arg("host");
        if (setupWeb.hasArg("port")) _cfg.tcpPort = (uint16_t)setupWeb.arg("port").toInt();
        configSave(_cfg);
        setupWeb.send(200, "text/html",
                      "<h3>Saved!</h3><p>INTERmesh is connecting to your Wi-Fi &amp; TCP server now.</p>");
        delay(400);
        reconfigure(_cfg);
    });
    setupWeb.begin();
    _uiDirty = true;
}

void ReticulumTransport::stopSetupPortal() {
    if (_stats.setupPortalActive) {
        setupWeb.stop();
        WiFi.softAPdisconnect(true);
        _stats.setupPortalActive = false;
    }
}

void ReticulumTransport::initBLE() {
    if (_stats.bleAdvertising) return;
    NimBLEDevice::init(_cfg.nodeName.c_str());
    NimBLEDevice::setMTU(517);
    NimBLEDevice::setPower(ESP_PWR_LVL_P3);
    // Ratspeak Bluetooth Peer spec: NO BLE pairing/bonding (Reticulum encrypts).
    NimBLEDevice::setSecurityAuth(false, false, false);

    bleServer = NimBLEDevice::createServer();
    bleServer->setCallbacks(&gBleServerCb);

    NimBLEService* svc = bleServer->createService(RATSPEAK_BLE_PEER_SERVICE_UUID);
    NimBLECharacteristic* rxChr = svc->createCharacteristic(
        RATSPEAK_BLE_PEER_RX_CHAR_UUID,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
    rxChr->setCallbacks(&gBleRxCb);

    bleTxChar = svc->createCharacteristic(
        RATSPEAK_BLE_PEER_TX_CHAR_UUID,
        NIMBLE_PROPERTY::NOTIFY | NIMBLE_PROPERTY::READ);

    svc->start();

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    // Spec: advertise service UUID only, no device name
    adv->addServiceUUID(RATSPEAK_BLE_PEER_SERVICE_UUID);
    adv->setScanResponse(true);
    adv->setMinPreferred(0x06);
    adv->setMaxPreferred(0x12);
    adv->start();

    _stats.bleAdvertising = true;
    _uiDirty = true;
}

void ReticulumTransport::stopBLE() {
    if (!_stats.bleAdvertising) return;
    NimBLEDevice::deinit(true);
    bleServer = nullptr;
    bleTxChar = nullptr;
    _stats.bleAdvertising = false;
    _stats.bleConnectedPeers = 0;
    _uiDirty = true;
}

void ReticulumTransport::setBleEnabled(bool enabled) {
    _cfg.blePeerEnabled = enabled;
    if (enabled) initBLE();
    else stopBLE();
}

void ReticulumTransport::sendHdlcFrameOverTcp(const uint8_t* payload, size_t len) {
    uint8_t out[MAX_RNS_MTU * 2 + 2];
    size_t pos = 0;
    out[pos++] = HDLC_FLAG;
    for (size_t i = 0; i < len && pos < sizeof(out) - 3; i++) {
        uint8_t b = payload[i];
        if (b == HDLC_FLAG || b == HDLC_ESC) {
            out[pos++] = HDLC_ESC;
            out[pos++] = b ^ HDLC_ESC_MASK;
        } else {
            out[pos++] = b;
        }
    }
    out[pos++] = HDLC_FLAG;

    if (tcpClient.connected()) {
        tcpClient.write(out, pos);
        _stats.txPackets++;
    }
    if (tcpServerPeer && tcpServerPeer.connected()) {
        tcpServerPeer.write(out, pos);
        _stats.txPackets++;
    }
}

void ReticulumTransport::sendFrameOverBle(const uint8_t* payload, size_t len) {
    if (!_stats.bleAdvertising || !bleTxChar || !bleServer) return;
    if (bleServer->getConnectedCount() == 0) return;
    const size_t cap = 182;
    if (len <= cap && len > 0 && (payload[0] < 1 || payload[0] > 3)) {
        bleTxChar->setValue(payload, len); bleTxChar->notify(); _stats.txPackets++; return;
    }
    size_t piece = cap - 5;
    uint16_t total = (uint16_t)((len + piece - 1) / piece);
    if (total < 2) total = 2;
    size_t off = 0;
    for (uint16_t i = 0; i < total; i++) {
        uint8_t frame[182];
        frame[0] = (i == 0) ? 1 : (i == total - 1 ? 3 : 2);
        frame[1] = i >> 8; frame[2] = i & 0xFF;
        frame[3] = total >> 8; frame[4] = total & 0xFF;
        size_t n = 0;
        if (off < len) { n = len - off > piece ? piece : len - off; memcpy(frame+5, payload+off, n); off += n; }
        bleTxChar->setValue(frame, 5 + n); bleTxChar->notify(); delay(8);
    }
    _stats.txPackets++;
}

void ReticulumTransport::pollTcpClient() {
    if (!_stats.wifiConnected || _cfg.tcpHost.isEmpty()) return;

    if (!tcpClient.connected()) {
        _stats.tcpClientUp = false;
        if (millis() - lastTcpReconnectMs > 5000) {
            lastTcpReconnectMs = millis();
            if (tcpClient.connect(_cfg.tcpHost.c_str(), _cfg.tcpPort, 1500)) {
                tcpClient.setNoDelay(true);
                _stats.tcpClientUp = true;
                tcpFailCount = 0;
                _uiDirty = true;
            } else if (++tcpFailCount >= 3) {
                // Channel unreachable: roll to next public channel automatically
                tcpFailCount = 0;
                for (size_t i = 0; i < PUBLIC_CHANNEL_COUNT; i++) {
                    if (_cfg.tcpHost == PUBLIC_CHANNELS[i].host) {
                        size_t n = (i + 1) % PUBLIC_CHANNEL_COUNT;
                        _cfg.tcpHost = PUBLIC_CHANNELS[n].host;
                        _cfg.tcpPort = PUBLIC_CHANNELS[n].port;
                        configSave(_cfg);
                        _uiDirty = true;
                        break;
                    }
                }
            }
        }
        return;
    }

    _stats.tcpClientUp = true;
    while (tcpClient.available()) {
        uint8_t b = (uint8_t)tcpClient.read();
        if (b == HDLC_FLAG) {
            if (hdlcLenClient > 2) {
                handleIncomingRawPacket(hdlcBufClient, hdlcLenClient, "TCP");
            }
            hdlcLenClient = 0;
            hdlcEscClient = false;
        } else if (b == HDLC_ESC) {
            hdlcEscClient = true;
        } else {
            if (hdlcEscClient) {
                b ^= HDLC_ESC_MASK;
                hdlcEscClient = false;
            }
            if (hdlcLenClient < MAX_RNS_MTU) {
                hdlcBufClient[hdlcLenClient++] = b;
            }
        }
    }
}

void ReticulumTransport::pollTcpServer() {
    if (!_stats.tcpServerListening || !_stats.wifiConnected) return;

    if (tcpServer.hasClient()) {
        if (tcpServerPeer && tcpServerPeer.connected()) tcpServerPeer.stop();
        tcpServerPeer = tcpServer.available();
        tcpServerPeer.setNoDelay(true);
        _uiDirty = true;
    }

    _stats.tcpServerClients = (tcpServerPeer && tcpServerPeer.connected()) ? 1 : 0;
    while (tcpServerPeer && tcpServerPeer.connected() && tcpServerPeer.available()) {
        uint8_t b = (uint8_t)tcpServerPeer.read();
        if (b == HDLC_FLAG) {
            if (hdlcLenServer > 2) {
                handleIncomingRawPacket(hdlcBufServer, hdlcLenServer, "TCP-LAN");
            }
            hdlcLenServer = 0;
            hdlcEscServer = false;
        } else if (b == HDLC_ESC) {
            hdlcEscServer = true;
        } else {
            if (hdlcEscServer) {
                b ^= HDLC_ESC_MASK;
                hdlcEscServer = false;
            }
            if (hdlcLenServer < MAX_RNS_MTU) {
                hdlcBufServer[hdlcLenServer++] = b;
            }
        }
    }
}

void ReticulumTransport::handleIncomingRawPacket(const uint8_t* data, size_t len, const char* via) {
    _stats.rxPackets++;
#ifdef USE_RATSPEAK_LITE_FFI
    rs_lite_on_rx_frame(data, len);
#endif
    parseReticulumPacket(data, len, via);
}

void ReticulumTransport::parseReticulumPacket(const uint8_t* pkt, size_t len, const char* via) {
    if (len < 19) return;
    uint8_t flags      = pkt[0];
    uint8_t headerType = (flags >> 6) & 0x01;
    uint8_t packetType = flags & 0x03;
    uint8_t hops       = pkt[1];
    size_t  hashOffset = (headerType == 0) ? 2 : 18;
    if (len < hashOffset + 16) return;

    char hex[33];
    for (int i = 0; i < 16; i++) {
        snprintf(hex + i * 2, 3, "%02x", pkt[hashOffset + i]);
    }
    String destHex(hex);

    if (packetType == 0x01) { // ANNOUNCE
        String label = destHex.substring(0, 8) + "...";
        upsertPeer(destHex, label, hops, via);
    }
}

void ReticulumTransport::upsertPeer(const String& hashHex, const String& name, uint8_t hops, const char* via) {
    for (auto& p : _peers) {
        if (p.destHash == hashHex) {
            p.hops = hops;
            p.via = via;
            p.lastSeenMs = millis();
            _uiDirty = true;
            return;
        }
    }
    if (_peers.size() >= 32) _peers.erase(_peers.begin());
    ReticulumPeer p;
    p.destHash    = hashHex;
    p.displayName = name;
    p.hops        = hops;
    p.via         = via;
    p.lastSeenMs  = millis();
    _peers.push_back(p);
    _uiDirty = true;
}

bool ReticulumTransport::sendAnnounce() {
#ifdef USE_RATSPEAK_LITE_FFI
    return rs_lite_send_announce();
#else
    uint8_t pkt[20] = {0};
    pkt[0] = 0x01;
    pkt[1] = 0x00;
    for (int i = 0; i < 16; i++) {
        pkt[2 + i] = (uint8_t)strtol(_stats.localAddressHex.substring(i * 2, i * 2 + 2).c_str(), nullptr, 16);
    }
    sendHdlcFrameOverTcp(pkt, sizeof(pkt));
    sendFrameOverBle(pkt, sizeof(pkt));
    _uiDirty = true;
    return true;
#endif
}

bool ReticulumTransport::sendMessage(const String& peerHash, const String& text) {
    if (text.isEmpty()) return false;

    ChatMessage m;
    m.peerHash    = peerHash;
    m.senderLabel = _cfg.nodeName;
    m.body        = text;
    m.outgoing    = true;
    m.delivered   = false;
    m.timestampMs = millis();

#ifdef USE_RATSPEAK_LITE_FFI
    bool ok = rs_lite_send_lxmf(peerHash.c_str(), text.c_str());
    m.delivered = ok;
#else
    std::vector<uint8_t> pkt(19 + text.length());
    pkt[0] = 0x00;
    pkt[1] = 0x00;
    for (int i = 0; i < 16 && (i * 2 + 2) <= (int)peerHash.length(); i++) {
        pkt[2 + i] = (uint8_t)strtol(peerHash.substring(i * 2, i * 2 + 2).c_str(), nullptr, 16);
    }
    pkt[18] = 0x00;
    memcpy(pkt.data() + 19, text.c_str(), text.length());
    sendHdlcFrameOverTcp(pkt.data(), pkt.size());
    sendFrameOverBle(pkt.data(), pkt.size());
    m.delivered = (_stats.tcpClientUp || _stats.tcpServerClients > 0 || _stats.bleConnectedPeers > 0);
#endif

    _messages.push_back(m);
    if (_messages.size() > 60) _messages.erase(_messages.begin());
    fsAppendChatLog(m.senderLabel, m.peerHash, m.body, true);
    _uiDirty = true;
    return m.delivered;
}

void ReticulumTransport::loop() {
    wifiScanReady();
    if (_wifiScanning) {
        // let the scan finish without reconnect attempts fighting it
    } else if (_stats.setupPortalActive) {
        setupWeb.handleClient();
    } else {
        bool up = (WiFi.status() == WL_CONNECTED);
        if (up != _stats.wifiConnected) {
            _stats.wifiConnected = up;
            if (up) { configTime(-6*3600, 3600, "pool.ntp.org", "time.nist.gov"); fetchWeather(); }
            _stats.localIp = up ? WiFi.localIP().toString() : "0.0.0.0";
            _uiDirty = true;
        }
        if (up) {
            _stats.wifiRssi = WiFi.RSSI();
            if (_cfg.localTcpServer && !_stats.tcpServerListening) {
                tcpServer.begin(_cfg.tcpPort);
                tcpServer.setNoDelay(true);
                _stats.tcpServerListening = true;
            }
            pollTcpClient();
            pollTcpServer();
        } else if (!_cfg.wifiSsid.isEmpty() && millis() - lastWifiAttemptMs > 30000) {
            lastWifiAttemptMs = millis();
            WiFi.begin(_cfg.wifiSsid.c_str(), _cfg.wifiPass.c_str());
        }
    }

    if (bleServer) {
        int c = (int)bleServer->getConnectedCount();
        if (c != _stats.bleConnectedPeers) {
            _stats.bleConnectedPeers = c;
            _uiDirty = true;
        }
    }

#ifdef USE_RATSPEAK_LITE_FFI
    rs_lite_tick(millis());
#endif
}

void ReticulumTransport::fetchWeather() {
    HTTPClient http;
    // Open-Meteo, no API key. Norfolk, NE default; GPS coords used when available via UI later.
    if (!http.begin("http://api.open-meteo.com/v1/forecast?latitude=42.03&longitude=-97.42&current=temperature_2m,weather_code,wind_speed_10m&temperature_unit=fahrenheit&wind_speed_unit=mph")) return;
    if (http.GET() == 200) {
        String body = http.getString();
        auto grab = [&](const char* key) -> String {
            int i = body.indexOf(key); if (i < 0) return "?";
            i = body.indexOf(':', i) + 1; int j = i;
            while (j < (int)body.length() && (isdigit(body[j]) || body[j]=='.' || body[j]=='-')) j++;
            return body.substring(i, j);
        };
        _stats.weather = grab("\"temperature_2m\"") + "F wind " + grab("\"wind_speed_10m\"") + "mph code " + grab("\"weather_code\"");
    }
    http.end();
    _uiDirty = true;
}

bool ReticulumTransport::consumeUiDirty() {
    bool d = _uiDirty;
    _uiDirty = false;
    return d;
}

bool ReticulumTransport::consumeNewIncomingAlert() {
    bool a = _incomingAlert;
    _incomingAlert = false;
    return a;
}
