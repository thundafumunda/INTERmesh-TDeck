#include "ui_wadastyle.h"
#include "boot_logo.h"
#include "fs_storage.h"
#include <lvgl.h>

// =============================================================================
// INTERmesh WadaMesh-Inspired LVGL 8.4 UI (Touch + Trackball + QWERTY)
// Color Palette matched to the INTERmesh Logo (#1A162C Indigo + #4FF6FB Cyan)
// =============================================================================

static AppConfig* gCfg = nullptr;
static String activePeerHash  = "broadcast";
static String activePeerLabel = "All / TCP Hub";

// INTERmesh Brand Palette
static const lv_color_t COL_BG       = lv_color_hex(0x06222B);
static const lv_color_t COL_SURFACE  = lv_color_hex(0x0B3440);
static const lv_color_t COL_BORDER   = lv_color_hex(0x14505F);
static const lv_color_t COL_ACCENT   = lv_color_hex(0x2EE6C8);
static const lv_color_t COL_OK       = lv_color_hex(0x22C55E);
static const lv_color_t COL_WARN     = lv_color_hex(0xF59E0B);
static const lv_color_t COL_DANGER   = lv_color_hex(0xEF4444);
static const lv_color_t COL_MUTED    = lv_color_hex(0x9AA0C4);
static const lv_color_t COL_TEXT     = lv_color_hex(0xF2F5FF);
static const lv_color_t COL_BUB_OUT  = lv_color_hex(0x0F766E);
static const lv_color_t COL_BUB_IN   = lv_color_hex(0x0E3A47);

// Embedded 18x18 INTERmesh top-bar emblem image descriptor
static const lv_img_dsc_t IMG_INTERMESH_MINI = {
    .header = {
        .cf = LV_IMG_CF_TRUE_COLOR,
        .always_zero = 0,
        .reserved = 0,
        .w = ICON_INTERMESH_W,
        .h = ICON_INTERMESH_H,
    },
    .data_size = ICON_INTERMESH_W * ICON_INTERMESH_H * 2,
    .data = (const uint8_t*)ICON_INTERMESH_LVGL,
};

// LVGL Display & Input Drivers
static lv_disp_draw_buf_t drawBuf;
static lv_color_t*        buf1 = nullptr;
static lv_group_t*        navGroup = nullptr;

// Top Bar Widgets
static lv_obj_t* lblWifi    = nullptr;
static lv_obj_t* lblTcp     = nullptr;
static lv_obj_t* lblBle     = nullptr;
static lv_obj_t* lblGps     = nullptr;
static lv_obj_t* lblBat     = nullptr;

// Tabs
static lv_obj_t* tabview    = nullptr;
static lv_obj_t* chatList   = nullptr;
static lv_obj_t* chatHeader = nullptr;
static lv_obj_t* chatInput  = nullptr;
static lv_obj_t* peerList   = nullptr;

// Radio / Hardware / FS Diagnostics Labels
static lv_obj_t* lblRadioWifi = nullptr;
static lv_obj_t* lblRadioTcp  = nullptr;
static lv_obj_t* lblRadioBle  = nullptr;
static lv_obj_t* lblRadioGps  = nullptr;
static lv_obj_t* lblRadioFs   = nullptr;
static lv_obj_t* lblRadioHw   = nullptr;
static lv_obj_t* swBle        = nullptr;
static lv_obj_t* swMute       = nullptr;

// Setup Widgets
static lv_obj_t* taName = nullptr;
static lv_obj_t* taSsid = nullptr;
static lv_obj_t* taPass = nullptr;
static lv_obj_t* taHost = nullptr;
static lv_obj_t* taPort = nullptr;
static lv_obj_t* lblToast = nullptr;
static lv_obj_t* wifiList = nullptr;
static lv_obj_t* lblWifiScan = nullptr;
static uint32_t  toastUntilMs = 0;

// ---- Display Flush Callback (LV_COLOR_16_SWAP=1 -> swap565_t) ----
static void lvFlushCb(lv_disp_drv_t* drv, const lv_area_t* area, lv_color_t* color_p) {
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);
    tft.startWrite();
    tft.setAddrWindow(area->x1, area->y1, w, h);
    tft.writePixels((lgfx::swap565_t*)&color_p->full, w * h);
    tft.endWrite();
    lv_disp_flush_ready(drv);
}

static void lvTouchReadCb(lv_indev_drv_t* drv, lv_indev_data_t* data) {
    uint16_t tx = 0, ty = 0;
    if (tft.getTouch(&tx, &ty)) {
        data->state   = LV_INDEV_STATE_PR;
        data->point.x = tx;
        data->point.y = ty;
    } else {
        data->state = LV_INDEV_STATE_REL;
    }
}

static void lvTrackballReadCb(lv_indev_drv_t* drv, lv_indev_data_t* data) {
    TrackballDelta d = hwConsumeTrackball();
    data->enc_diff = d.steps;
    data->state    = d.clicked ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
}

static void lvKeyboardReadCb(lv_indev_drv_t* drv, lv_indev_data_t* data) {
    char c = hwPollKeyboard();
    if (c == 0) {
        data->state = LV_INDEV_STATE_REL;
        data->key   = 0;
        return;
    }
    data->state = LV_INDEV_STATE_PR;
    if (c == '\r' || c == '\n') {
        data->key = LV_KEY_ENTER;
    } else if (c == 0x08 || c == 0x7F) {
        data->key = LV_KEY_BACKSPACE;
    } else {
        data->key = (uint32_t)c;
    }
}

static lv_obj_t* makeCard(lv_obj_t* parent) {
    lv_obj_t* card = lv_obj_create(parent);
    lv_obj_set_width(card, lv_pct(100));
    lv_obj_set_height(card, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(card, COL_SURFACE, 0);
    lv_obj_set_style_border_color(card, COL_BORDER, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 10, 0);
    lv_obj_set_style_pad_all(card, 8, 0);
    lv_obj_set_style_pad_row(card, 4, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    return card;
}

static lv_obj_t* makePill(lv_obj_t* parent, const char* txt, lv_color_t col) {
    lv_obj_t* lbl = lv_label_create(parent);
    lv_label_set_text(lbl, txt);
    lv_obj_set_style_text_color(lbl, col, 0);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_10, 0);
    return lbl;
}

void uiToast(const char* text) {
    if (!lblToast) return;
    lv_label_set_text(lblToast, text);
    lv_obj_clear_flag(lblToast, LV_OBJ_FLAG_HIDDEN);
    toastUntilMs = millis() + 2600;
}

// ---- Actions ----
static void sendCurrentChatMessage() {
    if (!chatInput) return;
    const char* raw = lv_textarea_get_text(chatInput);
    if (!raw || raw[0] == '\0') return;
    String body(raw);
    lv_textarea_set_text(chatInput, "");
    bool sent = transport.sendMessage(activePeerHash, body);
    uiToast(sent ? "Sent over TCP/BLE" : "Queued (Connect Wi-Fi/TCP)");
}

static void onSendBtn(lv_event_t* e)        { sendCurrentChatMessage(); }
static void onChatInputReady(lv_event_t* e) { sendCurrentChatMessage(); }

static void onAnnounceBtn(lv_event_t* e) {
    transport.sendAnnounce();
    uiToast("Reticulum Announce sent");
}

static void onPeerTap(lv_event_t* e) {
    size_t idx = (size_t)(uintptr_t)lv_event_get_user_data(e);
    const auto& peers = transport.peers();
    if (idx < peers.size()) {
        activePeerHash  = peers[idx].destHash;
        activePeerLabel = peers[idx].displayName;
        lv_label_set_text_fmt(chatHeader, "To: %s", activePeerLabel.c_str());
        lv_tabview_set_act(tabview, 0, LV_ANIM_ON);
    }
}

static void onBleSwitch(lv_event_t* e) {
    bool en = lv_obj_has_state(swBle, LV_STATE_CHECKED);
    gCfg->blePeerEnabled = en;
    configSave(*gCfg);
    transport.setBleEnabled(en);
    uiToast(en ? "BLE Peer ON" : "BLE Peer OFF");
}

static void onMuteSwitch(lv_event_t* e) {
    gCfg->audioMuted = lv_obj_has_state(swMute, LV_STATE_CHECKED);
    configSave(*gCfg);
}

static void onBrightnessSlider(lv_event_t* e) {
    gCfg->brightness = (uint8_t)lv_slider_get_value(lv_event_get_target(e));
    hwSetBrightness(gCfg->brightness);
}

static void onSaveSetup(lv_event_t* e) {
    gCfg->nodeName = lv_textarea_get_text(taName);
    gCfg->wifiSsid = lv_textarea_get_text(taSsid);
    gCfg->wifiPass = lv_textarea_get_text(taPass);
    gCfg->tcpHost  = lv_textarea_get_text(taHost);
    uint16_t p = (uint16_t)atoi(lv_textarea_get_text(taPort));
    if (p > 0) gCfg->tcpPort = p;
    configSave(*gCfg);
    transport.reconfigure(*gCfg);
    uiToast("Saved to FS & NVS!");
}

static void onReloadFsBtn(lv_event_t* e) {
    if (fsLoadConfigJson(*gCfg)) {
        lv_textarea_set_text(taName, gCfg->nodeName.c_str());
        lv_textarea_set_text(taSsid, gCfg->wifiSsid.c_str());
        lv_textarea_set_text(taPass, gCfg->wifiPass.c_str());
        lv_textarea_set_text(taHost, gCfg->tcpHost.c_str());
        char portStr[8];
        snprintf(portStr, sizeof(portStr), "%u", gCfg->tcpPort);
        lv_textarea_set_text(taPort, portStr);
        configSave(*gCfg);
        transport.reconfigure(*gCfg);
        uiToast("Reloaded config.json!");
    } else {
        uiToast("No config.json on SD/FS");
    }
}

static void onPortalBtn(lv_event_t* e) {
    transport.startSetupPortal();
    uiToast("Wi-Fi 'INTERmesh-Setup' -> 192.168.4.1");
}

static void refreshWifiList() {
    if (!wifiList) return;
    lv_obj_clean(wifiList);
    const auto& nets = transport.wifiNetworks();
    if (nets.empty()) {
        lv_obj_t* l = lv_label_create(wifiList);
        lv_label_set_text(l, transport.wifiScanning() ? "Scanning..." : "No networks yet. Tap Scan.");
        lv_obj_set_style_text_color(l, COL_MUTED, 0);
        return;
    }
    for (size_t i = 0; i < nets.size(); i++) {
        lv_obj_t* btn = lv_btn_create(wifiList);
        lv_obj_set_width(btn, lv_pct(100));
        lv_obj_set_height(btn, 26);
        lv_obj_set_style_bg_color(btn, COL_BG, 0);
        lv_obj_set_style_border_color(btn, COL_BORDER, 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_radius(btn, 6, 0);
        lv_obj_set_style_pad_all(btn, 4, 0);
        lv_obj_add_event_cb(btn, [](lv_event_t* e) {
            size_t idx = (size_t)(uintptr_t)lv_event_get_user_data(e);
            const auto& n = transport.wifiNetworks();
            if (idx < n.size()) {
                lv_textarea_set_text(taSsid, n[idx].ssid.c_str());
                lv_textarea_set_text(taPass, "");
                lv_group_focus_obj(taPass);
                uiToast("Enter Wi-Fi password, then Connect");
            }
        }, LV_EVENT_CLICKED, (void*)(uintptr_t)i);
        lv_group_add_obj(navGroup, btn);
        lv_obj_t* lbl = lv_label_create(btn);
        lv_label_set_text_fmt(lbl, "%s  %ld dBm%s", nets[i].ssid.c_str(), (long)nets[i].rssi, nets[i].secured ? "  [locked]" : "  [open]");
        lv_obj_set_style_text_color(lbl, COL_TEXT, 0);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, 0);
        lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 2, 0);
    }
}

static void onScanWifiBtn(lv_event_t* e) {
    transport.startWifiScan();
    if (lblWifiScan) lv_label_set_text(lblWifiScan, "Scanning for Wi-Fi networks...");
    refreshWifiList();
}

static void onConnectWifiBtn(lv_event_t* e) {
    String ssid = lv_textarea_get_text(taSsid);
    String pass = lv_textarea_get_text(taPass);
    if (ssid.isEmpty()) { uiToast("Pick a network first"); return; }
    gCfg->wifiSsid = ssid;
    gCfg->wifiPass = pass;
    transport.connectWifi(ssid, pass);
    uiToast("Connecting to Wi-Fi...");
}

static void onLauncherRebootBtn(lv_event_t* e) {
    uiToast("Rebooting to bmorcelli/Launcher...");
    lv_timer_handler();
    fsRebootToLauncher();
}

// ---- Dynamic Refreshers ----
static void refreshChats() {
    lv_obj_clean(chatList);
    for (const auto& m : transport.messages()) {
        lv_obj_t* row = lv_obj_create(chatList);
        lv_obj_set_width(row, lv_pct(100));
        lv_obj_set_height(row, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(row, 0, 0);
        lv_obj_set_style_pad_all(row, 2, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row,
            m.outgoing ? LV_FLEX_ALIGN_END : LV_FLEX_ALIGN_START,
            LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

        lv_obj_t* bub = lv_obj_create(row);
        lv_obj_set_width(bub, lv_pct(84));
        lv_obj_set_height(bub, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_color(bub, m.outgoing ? COL_BUB_OUT : COL_BUB_IN, 0);
        lv_obj_set_style_border_color(bub, m.outgoing ? COL_ACCENT : COL_BORDER, 0);
        lv_obj_set_style_border_width(bub, 1, 0);
        lv_obj_set_style_radius(bub, 10, 0);
        lv_obj_set_style_pad_all(bub, 6, 0);
        lv_obj_set_flex_flow(bub, LV_FLEX_FLOW_COLUMN);

        lv_obj_t* hdr = lv_label_create(bub);
        lv_label_set_text_fmt(hdr, "%s %s", m.senderLabel.c_str(),
                              m.outgoing ? (m.delivered ? "[OK]" : "[..]") : "");
        lv_obj_set_style_text_font(hdr, &lv_font_montserrat_10, 0);
        lv_obj_set_style_text_color(hdr, m.outgoing ? COL_ACCENT : COL_OK, 0);

        lv_obj_t* txt = lv_label_create(bub);
        lv_label_set_text(txt, m.body.c_str());
        lv_label_set_long_mode(txt, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(txt, lv_pct(100));
        lv_obj_set_style_text_color(txt, COL_TEXT, 0);
    }
    lv_obj_scroll_to_y(chatList, LV_COORD_MAX, LV_ANIM_OFF);
}

static void refreshPeers() {
    lv_obj_clean(peerList);
    const auto& peers = transport.peers();
    if (peers.empty()) {
        lv_obj_t* empty = lv_label_create(peerList);
        lv_label_set_text(empty,
            "No Reticulum peers discovered yet.\nConnect Wi-Fi/TCP or tap Announce.");
        lv_obj_set_style_text_color(empty, COL_MUTED, 0);
        lv_label_set_long_mode(empty, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(empty, lv_pct(100));
        return;
    }

    for (size_t i = 0; i < peers.size(); i++) {
        const auto& p = peers[i];
        lv_obj_t* btn = lv_btn_create(peerList);
        lv_obj_set_width(btn, lv_pct(100));
        lv_obj_set_height(btn, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_color(btn, COL_SURFACE, 0);
        lv_obj_set_style_border_color(btn, COL_BORDER, 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_radius(btn, 8, 0);
        lv_obj_set_style_pad_all(btn, 7, 0);
        lv_obj_add_event_cb(btn, onPeerTap, LV_EVENT_CLICKED, (void*)(uintptr_t)i);
        lv_group_add_obj(navGroup, btn);

        lv_obj_t* lbl = lv_label_create(btn);
        lv_label_set_text_fmt(lbl, "%s  [%s | %u hops]\n%s",
                              p.displayName.c_str(), p.via.c_str(),
                              p.hops, p.destHash.substring(0, 20).c_str());
        lv_obj_set_style_text_color(lbl, COL_TEXT, 0);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, 0);
    }
}

static lv_obj_t* addInputRow(lv_obj_t* parent, const char* label, const char* initial, bool isPass = false) {
    lv_obj_t* l = lv_label_create(parent);
    lv_label_set_text(l, label);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(l, COL_MUTED, 0);

    lv_obj_t* ta = lv_textarea_create(parent);
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_password_mode(ta, isPass);
    lv_textarea_set_text(ta, initial);
    lv_obj_set_width(ta, lv_pct(100));
    lv_obj_set_style_bg_color(ta, COL_BG, 0);
    lv_obj_set_style_text_color(ta, COL_TEXT, 0);
    lv_obj_set_style_border_color(ta, COL_BORDER, 0);
    lv_obj_set_style_radius(ta, 6, 0);
    lv_obj_set_style_pad_all(ta, 5, 0);
    lv_group_add_obj(navGroup, ta);
    return ta;
}

void uiInit(AppConfig* cfg) {
    gCfg = cfg;
    lv_init();

    size_t bufPixels = 320 * 40;
    buf1 = (lv_color_t*)heap_caps_malloc(bufPixels * sizeof(lv_color_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf1) buf1 = (lv_color_t*)malloc(bufPixels * sizeof(lv_color_t));
    lv_disp_draw_buf_init(&drawBuf, buf1, nullptr, bufPixels);

    static lv_disp_drv_t dispDrv;
    lv_disp_drv_init(&dispDrv);
    dispDrv.hor_res  = 320;
    dispDrv.ver_res  = 240;
    dispDrv.flush_cb = lvFlushCb;
    dispDrv.draw_buf = &drawBuf;
    lv_disp_drv_register(&dispDrv);

    navGroup = lv_group_create();
    lv_group_set_default(navGroup);

    static lv_indev_drv_t touchDrv;
    lv_indev_drv_init(&touchDrv);
    touchDrv.type    = LV_INDEV_TYPE_POINTER;
    touchDrv.read_cb = lvTouchReadCb;
    lv_indev_drv_register(&touchDrv);

    static lv_indev_drv_t tbDrv;
    lv_indev_drv_init(&tbDrv);
    tbDrv.type    = LV_INDEV_TYPE_ENCODER;
    tbDrv.read_cb = lvTrackballReadCb;
    lv_indev_t* tbIndev = lv_indev_drv_register(&tbDrv);
    lv_indev_set_group(tbIndev, navGroup);

    static lv_indev_drv_t kbDrv;
    lv_indev_drv_init(&kbDrv);
    kbDrv.type    = LV_INDEV_TYPE_KEYPAD;
    kbDrv.read_cb = lvKeyboardReadCb;
    lv_indev_t* kbIndev = lv_indev_drv_register(&kbDrv);
    lv_indev_set_group(kbIndev, navGroup);

    lv_obj_t* scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, COL_BG, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);

    // ---- Top Status Bar (26px) with INTERmesh mini logo ----
    lv_obj_t* bar = lv_obj_create(scr);
    lv_obj_set_size(bar, 320, 26);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_color(bar, COL_SURFACE, 0);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(bar, COL_BORDER, 0);
    lv_obj_set_style_border_width(bar, 1, 0);
    lv_obj_set_style_radius(bar, 0, 0);
    lv_obj_set_style_pad_hor(bar, 5, 0);
    lv_obj_set_style_pad_ver(bar, 2, 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* brandBox = lv_obj_create(bar);
    lv_obj_set_size(brandBox, LV_SIZE_CONTENT, 20);
    lv_obj_set_style_bg_opa(brandBox, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(brandBox, 0, 0);
    lv_obj_set_style_pad_all(brandBox, 0, 0);
    lv_obj_set_style_pad_column(brandBox, 4, 0);
    lv_obj_set_flex_flow(brandBox, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(brandBox, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* miniIcon = lv_img_create(brandBox);
    lv_img_set_src(miniIcon, &IMG_INTERMESH_MINI);
    makePill(brandBox, "INTERmesh", COL_ACCENT);

    lblWifi = makePill(bar, "WiFi:--", COL_MUTED);
    lblTcp  = makePill(bar, "TCP:--", COL_MUTED);
    lblBle  = makePill(bar, "BLE:--", COL_MUTED);
    lblGps  = makePill(bar, "GPS:--", COL_MUTED);
    lblBat  = makePill(bar, "--%", COL_OK);

    // ---- Bottom-Nav TabView (214px) ----
    tabview = lv_tabview_create(scr, LV_DIR_BOTTOM, 32);
    lv_obj_set_size(tabview, 320, 214);
    lv_obj_align(tabview, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(tabview, COL_BG, 0);

    lv_obj_t* tabBtns = lv_tabview_get_tab_btns(tabview);
    lv_obj_set_style_bg_color(tabBtns, COL_SURFACE, 0);
    lv_obj_set_style_text_color(tabBtns, COL_MUTED, 0);
    lv_obj_set_style_text_color(tabBtns, COL_ACCENT, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_side(tabBtns, LV_BORDER_SIDE_TOP, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_color(tabBtns, COL_ACCENT, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_width(tabBtns, 2, LV_PART_ITEMS | LV_STATE_CHECKED);

    lv_obj_t* tChats = lv_tabview_add_tab(tabview, "Chats");
    lv_obj_t* tPeers = lv_tabview_add_tab(tabview, "Peers");
    lv_obj_t* tRadio = lv_tabview_add_tab(tabview, "Radio");
    lv_obj_t* tChan = lv_tabview_add_tab(tabview, "Channels");
    lv_obj_t* tSetup = lv_tabview_add_tab(tabview, "Setup");

    // ================= TAB 1: CHATS =================
    lv_obj_set_style_pad_all(tChats, 4, 0);
    lv_obj_set_flex_flow(tChats, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(tChats, 4, 0);

    chatHeader = lv_label_create(tChats);
    lv_label_set_text_fmt(chatHeader, "To: %s", activePeerLabel.c_str());
    lv_obj_set_style_text_font(chatHeader, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(chatHeader, COL_MUTED, 0);

    chatList = lv_obj_create(tChats);
    lv_obj_set_width(chatList, lv_pct(100));
    lv_obj_set_flex_grow(chatList, 1);
    lv_obj_set_style_bg_opa(chatList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(chatList, 0, 0);
    lv_obj_set_style_pad_all(chatList, 2, 0);
    lv_obj_set_flex_flow(chatList, LV_FLEX_FLOW_COLUMN);

    lv_obj_t* composer = lv_obj_create(tChats);
    lv_obj_set_width(composer, lv_pct(100));
    lv_obj_set_height(composer, 34);
    lv_obj_set_style_bg_opa(composer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(composer, 0, 0);
    lv_obj_set_style_pad_all(composer, 0, 0);
    lv_obj_set_flex_flow(composer, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(composer, 4, 0);

    chatInput = lv_textarea_create(composer);
    lv_textarea_set_one_line(chatInput, true);
    lv_textarea_set_placeholder_text(chatInput, "Type message + Enter...");
    lv_obj_set_flex_grow(chatInput, 1);
    lv_obj_set_height(chatInput, 32);
    lv_obj_set_style_bg_color(chatInput, COL_SURFACE, 0);
    lv_obj_set_style_text_color(chatInput, COL_TEXT, 0);
    lv_obj_set_style_border_color(chatInput, COL_BORDER, 0);
    lv_obj_set_style_radius(chatInput, 8, 0);
    lv_obj_add_event_cb(chatInput, onChatInputReady, LV_EVENT_READY, nullptr);
    lv_group_add_obj(navGroup, chatInput);

    lv_obj_t* btnSend = lv_btn_create(composer);
    lv_obj_set_size(btnSend, 56, 32);
    lv_obj_set_style_bg_color(btnSend, COL_ACCENT, 0);
    lv_obj_set_style_radius(btnSend, 8, 0);
    lv_obj_add_event_cb(btnSend, onSendBtn, LV_EVENT_CLICKED, nullptr);
    lv_group_add_obj(navGroup, btnSend);
    lv_obj_t* lSend = lv_label_create(btnSend);
    lv_label_set_text(lSend, "Send");
    lv_obj_set_style_text_color(lSend, COL_BG, 0);
    lv_obj_center(lSend);

    // ================= TAB 2: PEERS =================
    lv_obj_set_style_pad_all(tPeers, 6, 0);
    lv_obj_set_flex_flow(tPeers, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(tPeers, 6, 0);

    lv_obj_t* btnAnn = lv_btn_create(tPeers);
    lv_obj_set_width(btnAnn, lv_pct(100));
    lv_obj_set_height(btnAnn, 30);
    lv_obj_set_style_bg_color(btnAnn, COL_ACCENT, 0);
    lv_obj_set_style_radius(btnAnn, 8, 0);
    lv_obj_add_event_cb(btnAnn, onAnnounceBtn, LV_EVENT_CLICKED, nullptr);
    lv_group_add_obj(navGroup, btnAnn);
    lv_obj_t* lAnn = lv_label_create(btnAnn);
    lv_label_set_text(lAnn, "Broadcast Reticulum Announce");
    lv_obj_set_style_text_color(lAnn, COL_BG, 0);
    lv_obj_center(lAnn);

    peerList = lv_obj_create(tPeers);
    lv_obj_set_width(peerList, lv_pct(100));
    lv_obj_set_flex_grow(peerList, 1);
    lv_obj_set_style_bg_opa(peerList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(peerList, 0, 0);
    lv_obj_set_style_pad_all(peerList, 0, 0);
    lv_obj_set_flex_flow(peerList, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(peerList, 5, 0);

    // ================= TAB 3: RADIO & FILESYSTEM =================
    lv_obj_set_style_pad_all(tRadio, 6, 0);
    lv_obj_set_flex_flow(tRadio, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(tRadio, 6, 0);

    lv_obj_t* cNet = makeCard(tRadio);
    lblRadioWifi = lv_label_create(cNet);
    lblRadioTcp  = lv_label_create(cNet);
    lv_obj_set_style_text_color(lblRadioWifi, COL_TEXT, 0);
    lv_obj_set_style_text_color(lblRadioTcp, COL_ACCENT, 0);

    lv_obj_t* cBle = makeCard(tRadio);
    lv_obj_t* bleRow = lv_obj_create(cBle);
    lv_obj_set_size(bleRow, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(bleRow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(bleRow, 0, 0);
    lv_obj_set_style_pad_all(bleRow, 0, 0);
    lv_obj_set_flex_flow(bleRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bleRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lblRadioBle = lv_label_create(bleRow);
    lv_label_set_text(lblRadioBle, "Ratspeak BLE Peer");
    lv_obj_set_style_text_color(lblRadioBle, COL_TEXT, 0);

    swBle = lv_switch_create(bleRow);
    if (gCfg->blePeerEnabled) lv_obj_add_state(swBle, LV_STATE_CHECKED);
    lv_obj_add_event_cb(swBle, onBleSwitch, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_group_add_obj(navGroup, swBle);

    lv_obj_t* cGps = makeCard(tRadio);
    lblRadioGps = lv_label_create(cGps);
    lblRadioFs  = lv_label_create(cGps);
    lblRadioHw  = lv_label_create(cGps);
    lv_obj_set_style_text_color(lblRadioGps, COL_TEXT, 0);
    lv_obj_set_style_text_color(lblRadioFs, COL_ACCENT, 0);
    lv_obj_set_style_text_color(lblRadioHw, COL_MUTED, 0);

    lv_obj_t* cAud = makeCard(tRadio);
    lv_obj_t* audRow = lv_obj_create(cAud);
    lv_obj_set_size(audRow, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(audRow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(audRow, 0, 0);
    lv_obj_set_style_pad_all(audRow, 0, 0);
    lv_obj_set_flex_flow(audRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(audRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* lMute = lv_label_create(audRow);
    lv_label_set_text(lMute, "Mute Startup & Chime");
    lv_obj_set_style_text_color(lMute, COL_TEXT, 0);
    swMute = lv_switch_create(audRow);
    if (gCfg->audioMuted) lv_obj_add_state(swMute, LV_STATE_CHECKED);
    lv_obj_add_event_cb(swMute, onMuteSwitch, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_group_add_obj(navGroup, swMute);

    // ================= TAB 4: SETUP & LAUNCHER =================
    lv_obj_set_style_pad_all(tSetup, 6, 0);
    lv_obj_set_flex_flow(tSetup, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(tSetup, 6, 0);

    lv_obj_t* btnPortal = lv_btn_create(tSetup);
    lv_obj_set_width(btnPortal, lv_pct(100));
    lv_obj_set_height(btnPortal, 30);
    lv_obj_set_style_bg_color(btnPortal, COL_WARN, 0);
    lv_obj_set_style_radius(btnPortal, 8, 0);
    lv_obj_add_event_cb(btnPortal, onPortalBtn, LV_EVENT_CLICKED, nullptr);
    lv_group_add_obj(navGroup, btnPortal);
    lv_obj_t* lPor = lv_label_create(btnPortal);
    lv_label_set_text(lPor, "Phone Wi-Fi Setup (192.168.4.1)");
    lv_obj_set_style_text_color(lPor, COL_BG, 0);
    lv_obj_center(lPor);

    lv_obj_t* cWifi = makeCard(tSetup);
    lblWifiScan = lv_label_create(cWifi);
    lv_label_set_text(lblWifiScan, "Wi-Fi Networks");
    lv_obj_set_style_text_color(lblWifiScan, COL_ACCENT, 0);
    lv_obj_t* btnScan = lv_btn_create(cWifi);
    lv_obj_set_width(btnScan, lv_pct(100));
    lv_obj_set_height(btnScan, 28);
    lv_obj_set_style_bg_color(btnScan, COL_ACCENT, 0);
    lv_obj_set_style_radius(btnScan, 8, 0);
    lv_obj_add_event_cb(btnScan, onScanWifiBtn, LV_EVENT_CLICKED, nullptr);
    lv_group_add_obj(navGroup, btnScan);
    lv_obj_t* lScan = lv_label_create(btnScan);
    lv_label_set_text(lScan, "Scan for Wi-Fi Networks");
    lv_obj_set_style_text_color(lScan, COL_BG, 0);
    lv_obj_center(lScan);
    wifiList = lv_obj_create(cWifi);
    lv_obj_set_width(wifiList, lv_pct(100));
    lv_obj_set_height(wifiList, 110);
    lv_obj_set_style_bg_opa(wifiList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(wifiList, 0, 0);
    lv_obj_set_style_pad_all(wifiList, 0, 0);
    lv_obj_set_flex_flow(wifiList, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(wifiList, 4, 0);

    lv_obj_set_style_pad_all(tChan, 6, 0);
    lv_obj_set_flex_flow(tChan, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(tChan, 6, 0);
    lv_obj_t* cChan = makeCard(tChan);
    lv_obj_t* lChan = lv_label_create(cChan);
    lv_label_set_text(lChan, "Public Channels - tap Join, messages appear in Chats");
    lv_obj_set_style_text_color(lChan, COL_ACCENT, 0);
    lv_obj_t* chanList = lv_obj_create(cChan);
    lv_obj_set_width(chanList, lv_pct(100));
    lv_obj_set_height(chanList, 150);
    lv_obj_set_style_bg_opa(chanList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(chanList, 0, 0);
    lv_obj_set_style_pad_all(chanList, 0, 0);
    lv_obj_set_flex_flow(chanList, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(chanList, 4, 0);
    for (size_t i = 0; i < PUBLIC_CHANNEL_COUNT; i++) {
        lv_obj_t* btn = lv_btn_create(chanList);
        lv_obj_set_width(btn, lv_pct(100));
        lv_obj_set_height(btn, 26);
        bool active = (gCfg->tcpHost == PUBLIC_CHANNELS[i].host && gCfg->tcpPort == PUBLIC_CHANNELS[i].port);
        lv_obj_set_style_bg_color(btn, active ? COL_BUB_OUT : COL_BG, 0);
        lv_obj_set_style_border_color(btn, active ? COL_ACCENT : COL_BORDER, 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_radius(btn, 6, 0);
        lv_obj_set_style_pad_all(btn, 4, 0);
        lv_obj_add_event_cb(btn, [](lv_event_t* e) {
            size_t idx = (size_t)(uintptr_t)lv_event_get_user_data(e);
            if (idx >= PUBLIC_CHANNEL_COUNT) return;
            gCfg->tcpHost = PUBLIC_CHANNELS[idx].host;
            gCfg->tcpPort = PUBLIC_CHANNELS[idx].port;
            lv_textarea_set_text(taHost, gCfg->tcpHost.c_str());
            char ps[8]; snprintf(ps, sizeof(ps), "%u", gCfg->tcpPort);
            lv_textarea_set_text(taPort, ps);
            configSave(*gCfg);
            transport.reconfigure(*gCfg);
            uiToast("Joined public channel");
        }, LV_EVENT_CLICKED, (void*)(uintptr_t)i);
        lv_group_add_obj(navGroup, btn);
        lv_obj_t* lbl = lv_label_create(btn);
        lv_label_set_text_fmt(lbl, "Join: %s  %s:%u", PUBLIC_CHANNELS[i].name, PUBLIC_CHANNELS[i].host, PUBLIC_CHANNELS[i].port);
        lv_obj_set_style_text_color(lbl, COL_TEXT, 0);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, 0);
        lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 2, 0);
    }

    lv_obj_t* cForm = makeCard(tSetup);
    taName = addInputRow(cForm, "Display Name", gCfg->nodeName.c_str());
    taSsid = addInputRow(cForm, "Wi-Fi SSID", gCfg->wifiSsid.c_str());
    taPass = addInputRow(cForm, "Wi-Fi Password", gCfg->wifiPass.c_str(), true);
    lv_obj_t* btnConn = lv_btn_create(cForm);
    lv_obj_set_width(btnConn, lv_pct(100));
    lv_obj_set_height(btnConn, 28);
    lv_obj_set_style_bg_color(btnConn, COL_OK, 0);
    lv_obj_set_style_radius(btnConn, 8, 0);
    lv_obj_add_event_cb(btnConn, onConnectWifiBtn, LV_EVENT_CLICKED, nullptr);
    lv_group_add_obj(navGroup, btnConn);
    lv_obj_t* lConn = lv_label_create(btnConn);
    lv_label_set_text(lConn, "Connect to Wi-Fi");
    lv_obj_set_style_text_color(lConn, COL_BG, 0);
    lv_obj_center(lConn);
    taHost = addInputRow(cForm, "Ratspeak / Reticulum TCP Host", gCfg->tcpHost.c_str());
    char portStr[8];
    snprintf(portStr, sizeof(portStr), "%u", gCfg->tcpPort);
    taPort = addInputRow(cForm, "TCP Port", portStr);

    lv_obj_t* lBrt = lv_label_create(cForm);
    lv_label_set_text(lBrt, "Screen Brightness");
    lv_obj_set_style_text_font(lBrt, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(lBrt, COL_MUTED, 0);

    lv_obj_t* sldBrt = lv_slider_create(cForm);
    lv_slider_set_range(sldBrt, 30, 255);
    lv_slider_set_value(sldBrt, gCfg->brightness, LV_ANIM_OFF);
    lv_obj_set_width(sldBrt, lv_pct(100));
    lv_obj_add_event_cb(sldBrt, onBrightnessSlider, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_group_add_obj(navGroup, sldBrt);

    lv_obj_t* btnSave = lv_btn_create(tSetup);
    lv_obj_set_width(btnSave, lv_pct(100));
    lv_obj_set_height(btnSave, 30);
    lv_obj_set_style_bg_color(btnSave, COL_OK, 0);
    lv_obj_set_style_radius(btnSave, 8, 0);
    lv_obj_add_event_cb(btnSave, onSaveSetup, LV_EVENT_CLICKED, nullptr);
    lv_group_add_obj(navGroup, btnSave);
    lv_obj_t* lSav = lv_label_create(btnSave);
    lv_label_set_text(lSav, "Save & Reconnect");
    lv_obj_set_style_text_color(lSav, COL_BG, 0);
    lv_obj_center(lSav);

    lv_obj_t* btnReload = lv_btn_create(tSetup);
    lv_obj_set_width(btnReload, lv_pct(100));
    lv_obj_set_height(btnReload, 28);
    lv_obj_set_style_bg_color(btnReload, COL_SURFACE, 0);
    lv_obj_set_style_border_color(btnReload, COL_ACCENT, 0);
    lv_obj_set_style_border_width(btnReload, 1, 0);
    lv_obj_set_style_radius(btnReload, 8, 0);
    lv_obj_add_event_cb(btnReload, onReloadFsBtn, LV_EVENT_CLICKED, nullptr);
    lv_group_add_obj(navGroup, btnReload);
    lv_obj_t* lRel = lv_label_create(btnReload);
    lv_label_set_text(lRel, "Reload /INTERmesh/config.json");
    lv_obj_set_style_text_color(lRel, COL_ACCENT, 0);
    lv_obj_center(lRel);

    lv_obj_t* btnLauncher = lv_btn_create(tSetup);
    lv_obj_set_width(btnLauncher, lv_pct(100));
    lv_obj_set_height(btnLauncher, 30);
    lv_obj_set_style_bg_color(btnLauncher, COL_DANGER, 0);
    lv_obj_set_style_radius(btnLauncher, 8, 0);
    lv_obj_add_event_cb(btnLauncher, onLauncherRebootBtn, LV_EVENT_CLICKED, nullptr);
    lv_group_add_obj(navGroup, btnLauncher);
    lv_obj_t* lLnch = lv_label_create(btnLauncher);
    lv_label_set_text(lLnch, "Reboot to bmorcelli/Launcher");
    lv_obj_set_style_text_color(lLnch, COL_TEXT, 0);
    lv_obj_center(lLnch);

    // Floating Toast Overlay
    lblToast = lv_label_create(scr);
    lv_obj_align(lblToast, LV_ALIGN_TOP_MID, 0, 30);
    lv_obj_set_style_bg_color(lblToast, COL_SURFACE, 0);
    lv_obj_set_style_bg_opa(lblToast, LV_OPA_90, 0);
    lv_obj_set_style_text_color(lblToast, COL_TEXT, 0);
    lv_obj_set_style_border_color(lblToast, COL_ACCENT, 0);
    lv_obj_set_style_border_width(lblToast, 1, 0);
    lv_obj_set_style_radius(lblToast, 8, 0);
    lv_obj_set_style_pad_hor(lblToast, 10, 0);
    lv_obj_set_style_pad_ver(lblToast, 4, 0);
    lv_obj_add_flag(lblToast, LV_OBJ_FLAG_HIDDEN);

    refreshChats();
    refreshPeers();
}

void uiTick(const GpsStatus& gps, float batVolts, int batPct) {
    lv_timer_handler();

    if (toastUntilMs && millis() > toastUntilMs) {
        lv_obj_add_flag(lblToast, LV_OBJ_FLAG_HIDDEN);
        toastUntilMs = 0;
    }

    static uint32_t lastBarMs = 0;
    bool dirty = transport.consumeUiDirty();
    if (dirty) {
        refreshChats();
        refreshPeers();
        refreshWifiList();
        if (lblWifiScan && !transport.wifiScanning())
            lv_label_set_text(lblWifiScan, "Wi-Fi Networks (tap one)");
    }

    if (dirty || millis() - lastBarMs > 1000) {
        lastBarMs = millis();
        const auto& st = transport.stats();
        const auto& fs = fsGetStatus();

        lv_label_set_text(lblWifi, st.setupPortalActive ? "AP" : (st.wifiConnected ? "WiFi" : "NoWiFi"));
        lv_obj_set_style_text_color(lblWifi, st.wifiConnected ? COL_OK : (st.setupPortalActive ? COL_WARN : COL_MUTED), 0);

        lv_label_set_text(lblTcp, st.tcpClientUp ? "TCP:ON" : "TCP:--");
        lv_obj_set_style_text_color(lblTcp, st.tcpClientUp ? COL_OK : COL_MUTED, 0);

        lv_label_set_text_fmt(lblBle, "BLE:%d", st.bleConnectedPeers);
        lv_obj_set_style_text_color(lblBle, st.bleAdvertising ? (st.bleConnectedPeers > 0 ? COL_OK : COL_ACCENT) : COL_MUTED, 0);

        lv_label_set_text_fmt(lblGps, "G:%lu", (unsigned long)gps.sats);
        lv_obj_set_style_text_color(lblGps, gps.hasFix ? COL_OK : COL_MUTED, 0);

        lv_label_set_text_fmt(lblBat, "%d%%", batPct);
        lv_obj_set_style_text_color(lblBat, batPct > 25 ? COL_OK : COL_WARN, 0);

        {
            time_t now = time(nullptr); char tb[32] = "";
            if (now > 1700000000) { struct tm lt; localtime_r(&now, &lt); strftime(tb, sizeof(tb), "%a %b %d %I:%M %p", &lt); }
            lv_label_set_text_fmt(lblRadioWifi, "Wi-Fi: %s (%ld dBm) IP: %s\n%s  %s",
                              st.setupPortalActive ? "Setup AP" : (st.wifiConnected ? "Connected" : "Offline"),
                              (long)st.wifiRssi, st.localIp.c_str(), tb, st.weather.c_str());
        }

        lv_label_set_text_fmt(lblRadioTcp, "TCP: %s:%u [%s] | LAN:%d | RX:%lu TX:%lu",
                              gCfg->tcpHost.c_str(), gCfg->tcpPort,
                              st.tcpClientUp ? "UP" : "DOWN",
                              st.tcpServerClients,
                              (unsigned long)st.rxPackets, (unsigned long)st.txPackets);

        lv_label_set_text_fmt(lblRadioBle, "BLE Peer (Ratspeak 1.1+): %s (%d peer)",
                              st.bleAdvertising ? "Active" : "Off", st.bleConnectedPeers);

        if (gps.hasFix) {
            lv_label_set_text_fmt(lblRadioGps, "GPS Fix (%lu sats): %.5f, %.5f | %s",
                                  (unsigned long)gps.sats, gps.lat, gps.lon, gps.utcTime.c_str());
        } else {
            lv_label_set_text_fmt(lblRadioGps, "GPS Searching (%lu sats, %lu B) | %s",
                                  (unsigned long)gps.sats, (unsigned long)gps.charsRx, gps.utcTime.c_str());
        }

        lv_label_set_text_fmt(lblRadioFs, "FS: %s | Slot: %s | SD: %lu/%luMB",
                              fs.activeLabel.c_str(), fs.runningPart.c_str(),
                              (unsigned long)fs.sdUsedMB, (unsigned long)fs.sdTotalMB);

        lv_label_set_text_fmt(lblRadioHw, "LoRa SX1262: DISABLED (TCP-Only) | Bat: %.2fV", batVolts);
    }
}
