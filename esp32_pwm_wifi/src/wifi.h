#ifndef WIFI_H_
#define WIFI_H_

#include <stdint.h>

void wifi_connect(const char *ssid, const char *psk);
void wifi_status(void);
void wifi_disconnect(void);
void ping(char* ipv4_addr, uint8_t count);

#endif