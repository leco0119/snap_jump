// SPDX-License-Identifier: Apache-2.0
#include "private/radio.h"

#include <stdatomic.h>
#include <string.h>
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "sj_radio_key.h"
#include "../../radio_pair.local.h"

#define TAG "sj_radio"
enum { CHANNEL = 6, REPORT_US = 10000000 };
_Static_assert(SJ_RADIO_MTU <= ESP_NOW_MAX_DATA_LEN_V2, "ESP-NOW v2 payload too large");
_Static_assert(sizeof(SJ_RADIO_LMK) == ESP_NOW_KEY_LEN, "Invalid ESP-NOW peer key");

static const uint8_t boards[2][ESP_NOW_ETH_ALEN] = {
    {SJ_BOARD_A},
    {SJ_BOARD_B},
};

typedef struct {
    int64_t arrival_us;
    size_t len;
    uint8_t bytes[SJ_RADIO_MTU];
} packet_t;

/* The SDK has one pair of Wi-Fi task callbacks, with no context argument.
 * Keep packet storage off the task stacks and reserve internal RAM for Wi-Fi.
 * Only the game task starts/stops the driver and reads the queue. */
static EXT_RAM_BSS_ATTR packet_t packets[SJ_RADIO_RX_SLOTS];
static struct {
    const uint8_t *local, *peer;
    bool own_loop, wifi, started, now, ready;
    atomic_uint head, tail;
    atomic_bool sending;
    atomic_uint dropped, unacked;
    atomic_int rssi;
    unsigned sent, busy, errors;
    int64_t report_us;
} radio;

int sj_radio_role(void)
{
    uint8_t mac[ESP_NOW_ETH_ALEN];
    esp_err_t err = esp_read_mac(mac, ESP_MAC_EFUSE_FACTORY);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "factory MAC: %s", esp_err_to_name(err));
        return 0;
    }
    if (memcmp(mac, boards[0], sizeof(mac)) == 0) return 1;
    if (memcmp(mac, boards[1], sizeof(mac)) == 0) return 2;
    return 0;
}

static void receive_packet(const esp_now_recv_info_t *info, const uint8_t *data, int len)
{
    if (!info || !info->src_addr || !info->des_addr || !data || len <= 0 || len > SJ_RADIO_MTU ||
        memcmp(info->src_addr, radio.peer, ESP_NOW_ETH_ALEN) ||
        memcmp(info->des_addr, radio.local, ESP_NOW_ETH_ALEN)) return;

    /* Single writer per counter. Publish only complete copies, and don't reuse
     * a slot until the game has released it. No lock around the PSRAM copies. */
    unsigned head = atomic_load(&radio.head);
    if (head - atomic_load(&radio.tail) >= SJ_RADIO_RX_SLOTS) {
        atomic_fetch_add(&radio.dropped, 1);
        return;
    }
    packet_t *packet = &packets[head % SJ_RADIO_RX_SLOTS];
    packet->arrival_us = esp_timer_get_time();
    packet->len = (size_t)len;
    memcpy(packet->bytes, data, packet->len);
    if (info->rx_ctrl) atomic_store(&radio.rssi, info->rx_ctrl->rssi);
    atomic_store(&radio.head, head + 1);
}

static void sent_packet(const esp_now_send_info_t *info, esp_now_send_status_t status)
{
    (void)info;
    if (status != ESP_NOW_SEND_SUCCESS) atomic_fetch_add(&radio.unacked, 1);
    atomic_store(&radio.sending, false);
}

/* Wi-Fi credentials and station configuration never touch the NVS used by
 * the board. No IP interface, AP, association or discovery is needed. */
static esp_err_t open_radio(void)
{
    ESP_RETURN_ON_ERROR(esp_netif_init(), TAG, "network core");
    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_ERR_INVALID_STATE) {
        ESP_RETURN_ON_ERROR(err, TAG, "event loop");
        radio.own_loop = true;
    }
    /* One-time driver config on the 20 KiB startup stack. */
    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    config.nvs_enable = 0;
    config.sta_disconnected_pm = false;
    ESP_RETURN_ON_ERROR(esp_wifi_init(&config), TAG, "Wi-Fi init");
    radio.wifi = true;
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), TAG, "RAM storage");
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), TAG, "station mode");
    ESP_RETURN_ON_ERROR(esp_wifi_start(), TAG, "Wi-Fi start");
    radio.started = true;
    ESP_RETURN_ON_ERROR(esp_wifi_set_ps(WIFI_PS_NONE), TAG, "disable sleep");
    ESP_RETURN_ON_ERROR(esp_wifi_set_channel(CHANNEL, WIFI_SECOND_CHAN_NONE), TAG, "channel");
    uint8_t mac[ESP_NOW_ETH_ALEN];
    ESP_RETURN_ON_ERROR(esp_wifi_get_mac(WIFI_IF_STA, mac), TAG, "station MAC");
    ESP_RETURN_ON_FALSE(!memcmp(mac, radio.local, sizeof(mac)), ESP_ERR_INVALID_STATE,
                        TAG, "unexpected station " MACSTR, MAC2STR(mac));

    ESP_RETURN_ON_ERROR(esp_now_init(), TAG, "ESP-NOW init");
    radio.now = true;
    uint32_t version = 0;
    ESP_RETURN_ON_ERROR(esp_now_get_version(&version), TAG, "ESP-NOW version");
    ESP_RETURN_ON_FALSE(version >= 2, ESP_ERR_NOT_SUPPORTED, TAG, "ESP-NOW v2 required");
    esp_now_peer_info_t peer = {.channel = CHANNEL, .ifidx = WIFI_IF_STA, .encrypt = true};
    memcpy(peer.peer_addr, radio.peer, ESP_NOW_ETH_ALEN);
    memcpy(peer.lmk, SJ_RADIO_LMK, ESP_NOW_KEY_LEN);
    ESP_RETURN_ON_ERROR(esp_now_add_peer(&peer), TAG, "encrypted peer");
    esp_now_rate_config_t rate = {.phymode = WIFI_PHY_MODE_11G, .rate = WIFI_PHY_RATE_6M};
    ESP_RETURN_ON_ERROR(esp_now_set_peer_rate_config(radio.peer, &rate), TAG, "6 Mbps OFDM");
    ESP_RETURN_ON_ERROR(esp_now_register_send_cb(sent_packet), TAG, "send callback");
    ESP_RETURN_ON_ERROR(esp_now_register_recv_cb(receive_packet), TAG, "receive callback");
    ESP_LOGI(TAG, "v%u ch=%d 6Mbps " MACSTR " -> " MACSTR " encrypted",
             (unsigned)version, CHANNEL, MAC2STR(mac), MAC2STR(radio.peer));
    return ESP_OK;
}

bool sj_radio_start(void)
{
    if (radio.ready) return true;
    int role = sj_radio_role();
    if (!role) return false;
    radio.local = boards[role - 1];
    radio.peer = boards[2 - role];
    if (open_radio() != ESP_OK) {
        sj_radio_stop();
        return false;
    }
    radio.report_us = esp_timer_get_time() + REPORT_US;
    radio.ready = true;
    return true;
}

void sj_radio_stop(void)
{
    radio.ready = false;
    /* Deinit removes the peer and both callbacks. The global network core
     * is shared with Iris and has no supported deinit operation. */
    if (radio.now) ESP_ERROR_CHECK_WITHOUT_ABORT(esp_now_deinit());
    if (radio.started) ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_stop());
    if (radio.wifi) ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_deinit());
    if (radio.own_loop) ESP_ERROR_CHECK_WITHOUT_ABORT(esp_event_loop_delete_default());
    radio.now = radio.started = radio.wifi = radio.own_loop = false;
    atomic_store(&radio.sending, false);
    atomic_store(&radio.tail, atomic_load(&radio.head));
}

static void report(void)
{
    int64_t now = esp_timer_get_time();
    if (now < radio.report_us) return;
    radio.report_us = now + REPORT_US;
    ESP_LOGI(TAG, "tx=%u no_ack=%u busy=%u errors=%u rx=%u drop=%u rssi=%d",
             radio.sent, atomic_load(&radio.unacked), radio.busy, radio.errors,
             atomic_load(&radio.head), atomic_load(&radio.dropped), atomic_load(&radio.rssi));
}

bool sj_radio_send(const void *data, size_t length)
{
    if (!radio.ready || !data || !length || length > SJ_RADIO_MTU) return false;
    /* Keep at most one in flight. Never build up a backlog of old positions. */
    if (atomic_exchange(&radio.sending, true)) {
        ++radio.busy;
        report();
        return false;
    }
    esp_err_t err = esp_now_send(radio.peer, data, length);
    if (err == ESP_OK) {
        ++radio.sent;
    } else {
        atomic_store(&radio.sending, false);
        if (++radio.errors == 1) ESP_LOGW(TAG, "send: %s", esp_err_to_name(err));
    }
    report();
    return err == ESP_OK;
}

size_t sj_radio_recv(void *data, size_t capacity, int64_t *arrival_us)
{
    if (!radio.ready || !data || !capacity) return 0;
    unsigned tail = atomic_load(&radio.tail);
    if (tail == atomic_load(&radio.head)) return 0;
    const packet_t *packet = &packets[tail % SJ_RADIO_RX_SLOTS];
    size_t len = packet->len;
    if (len <= capacity) {
        memcpy(data, packet->bytes, len);
        if (arrival_us) *arrival_us = packet->arrival_us;
    } else {
        atomic_fetch_add(&radio.dropped, 1);
        len = 0;
    }
    atomic_store(&radio.tail, tail + 1);
    return len;
}
