#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/wifi_mgmt.h>
#include <zephyr/net/socket.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/net/dhcpv4_server.h>

#include <zephyr/drivers/pwm.h>
#include <string.h>

/* ---------------- device struct for PWM ---------------- */

static const struct pwm_d t_spec led = PWM_DT_SPEC_GET(DT_ALIAS(pwm_led0));

/* ---------------- struct for queue ---------------- */

struct msg {
    int8_t delta;
};

K_MSGQ_DEFINE(pwm_q, sizeof(struct msg), 16, 4);

/* ---------------- structs for interface and callback ---------------- */

static struct net_if *iface;
static struct net_mgmt_event_callback wifi_cb;

/* ---------------- WIFI handler ---------------- */

static void wifi_handler(struct net_mgmt_event_callback *cb,
                         uint64_t event,
                         struct net_if *iface)
{
    printk("WiFi event: 0x%llx\n", event);

    switch (event) {

    case NET_EVENT_WIFI_AP_ENABLE_RESULT:
        printk("AP ENABLED\n");
        break;

    case NET_EVENT_WIFI_AP_DISABLE_RESULT:
        printk("AP DISABLED\n");
        break;

    case NET_EVENT_WIFI_AP_STA_CONNECTED:
        printk("STA CONNECTED\n");
        printk("iface up      : %d\n", net_if_is_up(iface));
        printk("iface dormant : %d\n", net_if_is_dormant(iface));
        break;

    case NET_EVENT_WIFI_AP_STA_DISCONNECTED:
        printk("STA DISCONNECTED\n");
        break;

    default:
        printk("UNKNOWN EVENT\n");
        break;
    }
}

/* ---------------- WIFI thread ---------------- */

void wifi_thread(void *a, void *b, void *c)
{
    iface = net_if_get_default();

    net_mgmt_init_event_callback(
        &wifi_cb,
        wifi_handler,
        NET_EVENT_WIFI_AP_ENABLE_RESULT |
        NET_EVENT_WIFI_AP_STA_CONNECTED |
        NET_EVENT_WIFI_AP_STA_DISCONNECTED);

    net_mgmt_add_event_callback(&wifi_cb);

    printk("Starting AP...\n");

    struct wifi_connect_req_params ap = {0};

    ap.ssid = (const uint8_t *)"Zephyr_AP";
    ap.ssid_length = strlen("Zephyr_AP");

    ap.psk = NULL;
    ap.psk_length = 0;

    ap.channel = 6;
    ap.security = WIFI_SECURITY_TYPE_NONE;
    ap.band = WIFI_FREQ_BAND_2_4_GHZ;

    int ret = net_mgmt(NET_REQUEST_WIFI_AP_ENABLE,
                       iface,
                       &ap,
                       sizeof(ap));

    if (ret < 0) {
        printk("AP enable failed: %d\n", ret);
        return;
    }

    k_msleep(500); /*for asynchronous operation of NET_REQUEST_WIFI_AP_ENABLE */

    net_if_up(iface);

    /* ---------------- IPv4 config (ip of ESP32 itself, mask and pool for connected devices) ---------------- */

    struct in_addr ip; /*Here some POSIX, do not mention this*/
    struct in_addr mask;
    struct in_addr pool;

    net_addr_pton(AF_INET, "192.168.4.1", &ip);
    net_addr_pton(AF_INET, "255.255.255.0", &mask);
    net_addr_pton(AF_INET, "192.168.4.10", &pool);

    net_if_ipv4_addr_add(iface, &ip, NET_ADDR_MANUAL, 0);
    net_if_ipv4_set_netmask_by_addr(iface, &ip, &mask);

    char buf[NET_IPV4_ADDR_LEN];

    net_addr_ntop(AF_INET, &ip, buf, sizeof(buf));
    printk("IP      : %s\n", buf);

    net_addr_ntop(AF_INET, &mask, buf, sizeof(buf));
    printk("MASK    : %s\n", buf);

    net_addr_ntop(AF_INET, &pool, buf, sizeof(buf));
    printk("POOL    : %s\n", buf);

    /* ---------------- DHCP server (giving of ip to devices) ---------------- */

    int dhcp_ret = net_dhcpv4_server_start(iface, &pool);
    if (dhcp_ret < 0) {
        printk("DHCP start failed: %d\n", dhcp_ret);
    } else {
        printk("DHCP started\n");
    }
}

/* ---------------- UDP protocol (it's easier than TCP protocol, but less reliable) ---------------- */

void udp_thread(void *a, void *b, void *c)
{
    k_msleep(1000);

    int sock = zsock_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        printk("socket error\n");
        return;
    }

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(5005),
        .sin_addr.s_addr = htonl(INADDR_ANY)
    };

    zsock_bind(sock, (struct sockaddr *)&addr, sizeof(addr));

    char buf[8];

    while (1) {
        int len = zsock_recv(sock, buf, sizeof(buf), 0);
        if (len <= 0) continue;

        struct msg m = {0};

        if (buf[0] == '+') m.delta = 1;
        if (buf[0] == '-') m.delta = -1;

        k_msgq_put(&pwm_q, &m, K_NO_WAIT);
    }
}

/* ---------------- PWM thread ---------------- */

void pwm_thread(void *a, void *b, void *c)
{
    struct msg m;

    uint32_t period = 10000;
    uint32_t pulse = 0;

    while (1) {
        k_msgq_get(&pwm_q, &m, K_FOREVER);

        if (m.delta > 0 && pulse < period)
            pulse += 500;

        if (m.delta < 0 && pulse > 0)
            pulse -= 500;

        pwm_set_dt(&led, period, pulse);

        printk("PWM: %u%%\n", (pulse * 100) / period);
    }
}

/* ---------------- Stacks ---------------- */

K_THREAD_STACK_DEFINE(wifi_stack, 4096);
K_THREAD_STACK_DEFINE(udp_stack, 4096);
K_THREAD_STACK_DEFINE(pwm_stack, 2048);

static struct k_thread wifi_t;
static struct k_thread udp_t;
static struct k_thread pwm_t;

/* ---------------- Finally main ---------------- */

int main(void)
{
    printk("BOOT\n"); /*for fun*/

    if (!device_is_ready(led.dev)) {
        printk("PWM not ready\n"); /*for early steps of development*/
        return -1;
    }
/*Creating treads in main*/
    k_thread_create(&wifi_t, wifi_stack,
                    K_THREAD_STACK_SIZEOF(wifi_stack),
                    wifi_thread,
                    NULL, NULL, NULL,
                    5, 0, K_NO_WAIT);

    k_thread_create(&udp_t, udp_stack,
                    K_THREAD_STACK_SIZEOF(udp_stack),
                    udp_thread,
                    NULL, NULL, NULL,
                    5, 0, K_NO_WAIT);

    k_thread_create(&pwm_t, pwm_stack,
                    K_THREAD_STACK_SIZEOF(pwm_stack),
                    pwm_thread,
                    NULL, NULL, NULL,
                    5, 0, K_NO_WAIT);

    return 0;
}