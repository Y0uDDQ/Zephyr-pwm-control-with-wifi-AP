#include <stdio.h>
#include <stdlib.h>

#include <zephyr/net/net_pkt.h>
#include <zephyr/net/socket.h>
#include <zephyr/kernel.h>
#include <zephyr/net/icmp.h>
#include <zephyr/net/net_ip.h>
#include <arpa/inet.h>

static enum net_verdict icmp_echo_reply_handler(struct net_icmp_ctx *ctx,
				struct net_pkt *pkt,
				struct net_icmp_ip_hdr *hdr,
				struct net_icmp_hdr *icmp_hdr,
				void *user_data)
{
	char ipv4[INET_ADDRSTRLEN];
	zsock_inet_ntop(AF_INET, &hdr->ipv4->src, ipv4, INET_ADDRSTRLEN);

	uint32_t *send_time = user_data;

	uint32_t now = k_uptime_get_32();
	uint32_t rtt = now - *send_time;

	printk("Reply from %s: bytes=%d time=%ums TTL=%d\r\n",
			ipv4,
			ntohs(hdr->ipv4->len),
			rtt,
			hdr->ipv4->ttl);

	return 0;
}

void ping(char* ipv4_addr, uint8_t count)
{
	uint32_t send_time;
	int ret;
	struct net_icmp_ctx icmp_context;

	ret = net_icmp_init_ctx(&icmp_context, AF_INET, NET_ICMPV4_ECHO_REPLY, 0, icmp_echo_reply_handler);
	if (ret != 0) {
		printk("Failed to init ping, err: %d", ret);
	}

	struct net_if *iface = net_if_get_default();
	struct sockaddr_in dst_addr;
	net_addr_pton(AF_INET, ipv4_addr, &dst_addr.sin_addr);
	dst_addr.sin_family = AF_INET;

	for (int i = 0; i < count; i++)
	{
		send_time = k_uptime_get_32();
		ret = net_icmp_send_echo_request(&icmp_context, iface, (struct sockaddr *)&dst_addr, NULL, &send_time);
		if (ret != 0) {
			printk("Failed to send ping, err: %d", ret);
		}
		k_sleep(K_MSEC(2000));
	}

	net_icmp_cleanup_ctx(&icmp_context);
}