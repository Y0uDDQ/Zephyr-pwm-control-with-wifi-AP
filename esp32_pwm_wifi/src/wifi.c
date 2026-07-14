#include <zephyr/kernel.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/wifi_mgmt.h>
#include <zephyr/net/net_event.h>
#include <zephyr/net/net_ip.h>
#include <errno.h>
#include "ping.h"

#define SSID "Xiaomi_4B8A"
#define PSK "1230170508"

static K_SEM_DEFINE(wifi_connected, 0, 1);
static K_SEM_DEFINE(ipv4_address_obtained, 0, 1);

static struct net_mgmt_event_callback wifi_cb;
static struct net_mgmt_event_callback ipv4_cb;

static void wifi_mgmt_event_handler(
    struct net_mgmt_event_callback *cb,
    uint64_t mgmt_event,
    struct net_if *iface)
{
    switch (mgmt_event) {

    case NET_EVENT_WIFI_CONNECT_RESULT:
        printk("Wi-Fi connected\n");
        k_sem_give(&wifi_connected);
        break;

    case NET_EVENT_WIFI_DISCONNECT_RESULT:
        printk("Wi-Fi disconnected\n");
        k_sem_reset(&wifi_connected);
        break;

    case NET_EVENT_IPV4_ADDR_ADD:
        printk("IPv4 assigned\n");
        k_sem_give(&ipv4_address_obtained);
        break;

    default:
        break;
    }
}

void wifi_connect(const char *ssid, const char *psk)
{
    struct net_if *iface = net_if_get_default();

    struct wifi_connect_req_params params = {0};

    params.ssid = ssid;
    params.psk = psk;
    params.ssid_length = strlen(ssid);
    params.psk_length = strlen(psk);

    params.channel = WIFI_CHANNEL_ANY;
    params.security = WIFI_SECURITY_TYPE_PSK;
    params.band = WIFI_FREQ_BAND_2_4_GHZ;
    params.mfp = WIFI_MFP_OPTIONAL;

    printk("Connecting to SSID: %s\n", ssid);

    int ret = net_mgmt(NET_REQUEST_WIFI_CONNECT,
                       iface,
                       &params,
                       sizeof(params));

    if (ret < 0) {
        printk("WiFi Connection Request Failed (%d)\n", ret);
    }
}

void wifi_status(void)
{
    struct net_if *iface = net_if_get_default();
    
    struct wifi_iface_status status = {0};

    int ret = net_mgmt(NET_REQUEST_WIFI_IFACE_STATUS,
                   iface,
                   &status,
                   sizeof(status));

    if (ret < 0) {
        printk("WiFi Status Request Failed (%d)\n", ret);
        return;
    }

    if (status.state >= WIFI_STATE_ASSOCIATED) {
        printk("SSID: %-32s\n", status.ssid);
        printk("Band: %s\n", wifi_band_txt(status.band));
        printk("Channel: %d\n", status.channel);
        printk("Security: %s\n", wifi_security_txt(status.security));
        printk("RSSI: %d\n", status.rssi);
    }
}

void wifi_disconnect(void)
{
    struct net_if *iface = net_if_get_default();

    int ret = net_mgmt(NET_REQUEST_WIFI_DISCONNECT,
                       iface,
                       NULL,
                       0);

    if (ret < 0) {
        printk("WiFi Disconnection Request Failed (%d)\n", ret);
        return;
    }

    printk("Disconnect request sent\n");
}