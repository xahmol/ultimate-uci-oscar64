// Test of the UDP functions of firmware 3.16 (uii_udp_open_local,
// uii_udp_sendto, uii_udp_recvfrom, uii_udp_setpeer) on an Ultimate with a
// network: a time request to an NTP server, first with sendto and recvfrom,
// then through a peer. Results on the screen and in RESULT (one byte a check,
// 1 = pass; RESULT[15] = $AA at the end) for a script that reads the memory.

#include <stdio.h>
#include <string.h>
#include <c64/vic.h>
#include "ultimate_common_lib.h"
#include "ultimate_network_lib.h"

#define RESULT ((volatile char *)0xC000)

static const char server[4] = {162, 159, 200, 1};	// time.cloudflare.com
static const char nobody[4] = {0, 0, 0, 0};
static char request[48];
static char checks = 0;

static void check(const char *name, bool good)
{
	RESULT[checks++] = good ? 1 : 2;
	uii_status[30] = 0;
	printf(p"%s %s: %s\n", good ? p"ok  " : p"FAIL", name, uii_status);
}

static void second(void)
{
	for (char i = 0; i < 50; i++)
		vic_waitFrame();
}

static unsigned receive(char s)
// A datagram, tried once a second, at most 5 times
{
	unsigned n = NET_NO_DATA;
	for (char i = 0; i < 5 && n == NET_NO_DATA; i++)
	{
		second();
		n = uii_udp_recvfrom(s, 100);
	}
	return n;
}

int main(void)
{
	for (char i = 0; i < 16; i++)
		RESULT[i] = 0;
	request[0] = 0x1b;	// NTP version 3, client

	check(p"detect", uii_detect());
	char any[] = {0x30, 0x2e, 0x30, 0x2e, 0x30, 0x2e, 0x30, 0};	// "0.0.0.0" in ASCII
	char s = uii_udp_open_local(any, 123, 40123);
	check(p"open", UII_SUCCESS);
	check(p"local port", uii_data[1] == (40123 & 0xff) && uii_data[2] == (40123U >> 8));
	check(p"nothing yet", uii_udp_recvfrom(s, 100) == NET_NO_DATA && uii_status[1] == '2');
	uii_udp_open_local(any, 1, 40123);
	check(p"port in use", uii_status[0] == '8' && uii_status[1] == '9');

	check(p"sendto", uii_udp_sendto(s, server, 123, request, 48));
	unsigned n = receive(s);
	check(p"recvfrom", n == 48);
	check(p"sender", memcmp(uii_data + 2, server, 4) == 0 && uii_data[6] == 123 && uii_data[7] == 0);
	check(p"a reply", (uii_data[NET_RECV_DATA] & 7) == 4);

	check(p"setpeer", uii_udp_setpeer(s, server, 123));
	check(p"sendto 2", uii_udp_sendto(s, server, 123, request, 48));
	check(p"recvfrom 2", receive(s) == 48);
	check(p"no peer", uii_udp_setpeer(s, nobody, 0));
	uii_socketclose(s);
	check(p"close", UII_SUCCESS);
	RESULT[15] = 0xaa;
	return 0;
}
