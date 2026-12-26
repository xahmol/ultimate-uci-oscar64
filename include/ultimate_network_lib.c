/*****************************************************************
Ultimate 64/II+ Command Library - DOS functions

Based on Ultimate II Dos Lib
Scott Hutter, Francesco Sblendorio
https://github.com/xlar54/ultimateii-dos-lib

Based on ultimate_dos-1.2.docx and command interface.docx
https://github.com/markusC64/1541ultimate2/tree/master/doc

Disclaimer:  Because of the nature of DOS commands, use this code
solely at your own risk.

Patches and pull requests are welcome
******************************************************************/

#include <string.h>
#include "ultimate_common_lib.h"
#include "ultimate_network_lib.h"

// Switching code generation to bank 0 common routine section
// Section hook (library 1.3.0): a project can place this module's code,
// data and bss in its own sections by defining them in its build, e.g.
// -dUII_NETWORK_CODE=mycode. The sections themselves must be declared by
// the project (#pragma section) before this file is compiled. See
// docs/UCILIB_MANUAL.md, "Placing library code in project sections".
#ifndef UII_NETWORK_CODE
#define UII_NETWORK_CODE code
#endif
#ifndef UII_NETWORK_DATA
#define UII_NETWORK_DATA data
#endif
#ifndef UII_NETWORK_BSS
#define UII_NETWORK_BSS bss
#endif
#pragma code(UII_NETWORK_CODE)
#pragma data(UII_NETWORK_DATA)
#pragma bss(UII_NETWORK_BSS)

// Network functions
void uii_getipaddress(void)
// Get IP address
{
	char tempTarget = uii_target;
	char cmd[] = {0x00, NET_CMD_GET_IP_ADDRESS, 0x00}; // interface 0 (there's only one)

	uii_settarget(TARGET_NETWORK);
	uii_sendcommand(cmd, 0x03);

	uii_readdata();
	uii_readstatus();
	uii_accept();

	uii_target = tempTarget;
}

void uii_getnetaddr(char iface)
// Read the MAC address of a network interface into uii_data[0..5].
// Wire format: $03 $04 <iface> -- see network_target.cc's NET_CMD_GET_NETADDR.
// Input: iface - interface index (0 for the only interface on this hardware)
{
	char tempTarget = uii_target;
	char cmd[] = {0x00, NET_CMD_GET_NETADDR, 0x00};
	cmd[2] = iface;

	uii_settarget(TARGET_NETWORK);
	uii_sendcommand(cmd, 0x03);

	uii_readdata();
	uii_readstatus();
	uii_accept();

	uii_target = tempTarget;
}

void uii_setipaddr(char iface, const char *ipconfig12)
// Set the IP configuration of a network interface. Wire format:
// $03 $06 <iface> <12 bytes> -- see network_target.cc's NET_CMD_SET_IPADDR
// and NetworkInterface::setIpAddr() for the exact 12-byte layout.
// Input: iface - interface index, ipconfig12 - 12-byte config blob (same
//        shape uii_getipaddress() receives back in uii_data, mirrored here)
{
	char tempTarget = uii_target;
	char cmd[15];
	cmd[0] = 0x00;
	cmd[1] = NET_CMD_SET_IPADDR;
	cmd[2] = iface;
	memcpy(cmd + 3, ipconfig12, 12);

	uii_settarget(TARGET_NETWORK);
	uii_sendcommand(cmd, 15);

	uii_readdata();
	uii_readstatus();
	uii_accept();

	uii_target = tempTarget;
}

char uii_connect(char *host, unsigned short port, char cmd)
// Connect to a host (TCP or UDP)
// Input: host - the hostname or IP address to connect to
//        port - the port number to connect to
//        cmd - the command to use (NET_CMD_TCP_SOCKET_CONNECT or NET_CMD_UDP_SOCKET_CONNECT)
// Output: the socket ID on success. Status code in uii_status.
{
	char tempTarget = uii_target;
	unsigned x = 0;
	char *fullcmd = uii_command_buffer(4 + strlen(host) + 1);
	if (!fullcmd) return 0;
	fullcmd[0] = 0x00;
	fullcmd[1] = cmd;
	fullcmd[2] = port & 0xff;
	fullcmd[3] = (port >> 8) & 0xff;

	for (x = 0; x < strlen(host); x++)
		fullcmd[x + 4] = host[x];

	fullcmd[4 + strlen(host)] = 0x00;

	uii_settarget(TARGET_NETWORK);
	uii_sendcommand(fullcmd, 4 + strlen(host) + 1);


	uii_readdata();
	uii_readstatus();
	uii_accept();

	uii_target = tempTarget;

	uii_data_index = 0;
	uii_data_len = 0;
	return uii_data[0];
}

char uii_tcpconnect(char *host, unsigned short port)
// Connect to a TCP host
// Input: host - the hostname or IP address to connect to
//        port - the port number to connect to
// Output: the socket ID on success. Status code in uii_status.
{
	return uii_connect(host, port, NET_CMD_TCP_SOCKET_CONNECT);
}

char uii_udpconnect(char *host, unsigned short port)
// Connect to a UDP host
// Input: host - the hostname or IP address to connect to
//        port - the port number to connect to
// Output: the socket ID on success. Status code in uii_status.
{
	return uii_connect(host, port, NET_CMD_UDP_SOCKET_CONNECT);
}

// The four functions below need firmware 3.16. Older firmware answers
// "21,UNKNOWN COMMAND". Wire formats: network_target.cc of 3.16
// (https://github.com/GideonZ/1541ultimate).

static char uii_net_execute(char *cmd, unsigned length)
// Send a network command, read its reply and status
// Input: cmd - the command, length - its length
// Output: 1 on success, 0 on an error (text in uii_status)
{
	char tempTarget = uii_target;

	uii_settarget(TARGET_NETWORK);
	uii_sendcommand(cmd, length);

	uii_readdata();
	uii_readstatus();
	uii_accept();

	uii_target = tempTarget;
	return UII_SUCCESS;
}

static void uii_net_peer(char *cmd, char socketid, const char *ip4, unsigned short port)
// Fill in socket, address and port, as SEND_TO and SET_PEER have them
{
	cmd[2] = socketid;
	memcpy(cmd + 3, ip4, 4);
	cmd[7] = port & 0xff;
	cmd[8] = port >> 8;
}

char uii_udp_open_local(char *host, unsigned short port, unsigned short localport)
// Open a UDP socket on a chosen local port (firmware 3.16+)
// Input: host - the peer's name or address; "0.0.0.0": datagrams from any
//               address, sending only with uii_udp_sendto()
//        port - the peer's port, never 0; only datagrams from this port
//               arrive, also with "0.0.0.0" (any port: uii_udp_setpeer()
//               with address and port 0 afterwards)
//        localport - the local port; 0: a free one
// Output: the socket ID on success (uii_data[1], [2]: the local port, low
//         byte first). Status code in uii_status: "89" when the port is in use.
{
	unsigned len = strlen(host);
	char *fullcmd = uii_command_buffer(6 + len);
	if (!fullcmd) return 0;
	fullcmd[0] = 0x00;
	fullcmd[1] = NET_CMD_UDP_OPEN_LOCAL;
	fullcmd[2] = port & 0xff;
	fullcmd[3] = port >> 8;
	fullcmd[4] = localport & 0xff;
	fullcmd[5] = localport >> 8;
	memcpy(fullcmd + 6, host, len);

	uii_net_execute(fullcmd, 6 + len);
	uii_data_index = 0;
	uii_data_len = 0;
	return uii_data[0];
}

char uii_udp_sendto(char socketid, const char *ip4, unsigned short port, const char *data, unsigned length)
// Send a datagram to an address; the socket's own peer stays as it is
// (firmware 3.16+)
// Input: socketid - a UDP socket
//        ip4 - the address, 4 bytes (a.b.c.d), port - the port
//        data, length - the datagram, binary, at most UII_COMMAND_MAX - 9
// Output: 1 on success, 0 on an error (text in uii_status)
{
	char *fullcmd = uii_command_buffer(9 + length);
	if (!fullcmd) return 0;
	fullcmd[0] = 0x00;
	fullcmd[1] = NET_CMD_SEND_TO;
	uii_net_peer(fullcmd, socketid, ip4, port);
	memcpy(fullcmd + 9, data, length);
	return uii_net_execute(fullcmd, 9 + length);
}

unsigned uii_udp_recvfrom(char socketid, unsigned short length)
// Read one datagram and its sender (firmware 3.16+). Never waits.
// Input: socketid - a UDP socket
//        length - the most bytes to read, 1 to DATA_QUEUE_SZ - 8
// Output: the number of bytes, at uii_data + NET_RECV_DATA; the sender's
//         address at uii_data[2..5], its port at uii_data[6], [7] (low byte
//         first). NET_NO_DATA when nothing has arrived (status "02") or on
//         an error. Status "04": the datagram was longer, its rest is lost.
{
	char cmd[] = {0x00, NET_CMD_RECV_FROM, 0x00, 0x00, 0x00};

	cmd[2] = socketid;
	cmd[3] = length & 0xff;
	cmd[4] = length >> 8;

	if (!uii_net_execute(cmd, 5) && !(uii_status[0] == '0' && uii_status[1] == '4'))
		return NET_NO_DATA;
	return uii_data[0] | (uii_data[1] << 8);
}

char uii_udp_setpeer(char socketid, const char *ip4, unsigned short port)
// Change the peer of a UDP socket (firmware 3.16+). A datagram that has
// arrived before this stays to be read.
// Input: socketid - a UDP socket
//        ip4 - the address, 4 bytes, port - the port; address and port both
//              0: no peer (datagrams from any source, sending only with
//              uii_udp_sendto())
// Output: 1 on success (uii_data[1], [2]: the local port), 0 on an error
{
	char cmd[9];

	cmd[0] = 0x00;
	cmd[1] = NET_CMD_SET_PEER;
	uii_net_peer(cmd, socketid, ip4, port);
	return uii_net_execute(cmd, 9);
}

void uii_socketclose(char socketid)
// Close a socket
// Input: socketid - the ID of the socket to close
{
	char tempTarget = uii_target;
	char cmd[] = {0x00, NET_CMD_SOCKET_CLOSE, 0x00};
	cmd[2] = socketid;

	uii_settarget(TARGET_NETWORK);
	uii_sendcommand(cmd, 0x03);

	uii_readdata();
	uii_readstatus();
	uii_accept();

	uii_target = tempTarget;
}

unsigned uii_socketread(char socketid, unsigned short length)
// Read data from a socket
// Input: socketid - the ID of the socket to read from
//        length - the number of bytes to read
// Output: the number of bytes read; NET_NO_DATA when nothing has arrived
//         (status "02"): at once with firmware 3.16, after 40 ms before
{
	char tempTarget = uii_target;
	char cmd[] = {0x00, NET_CMD_SOCKET_READ, 0x00, 0x00, 0x00};

	cmd[2] = socketid;
	cmd[3] = length & 0xff;
	cmd[4] = (length >> 8) & 0xff;

	uii_settarget(TARGET_NETWORK);
	uii_sendcommand(cmd, 0x05);

	uii_readdata();
	uii_readstatus();
	uii_accept();

	uii_target = tempTarget;
	return uii_data[0] | (uii_data[1] << 8);
}

void uii_socketwrite_convert_parameter(char socketid, char *data, unsigned ascii)
// Convert parameters for socket write
// Input: socketid - the ID of the socket to write to
//        data - the data to write
//        ascii - whether to convert to ASCII
{
	char tempTarget = uii_target;
	unsigned x;
	char c;
	char *fullcmd = uii_command_buffer(3 + strlen(data));
	if (!fullcmd) return;
	fullcmd[0] = 0x00;
	fullcmd[1] = NET_CMD_SOCKET_WRITE;
	fullcmd[2] = socketid;

	for (x = 0; x < strlen(data); x++)
	{
		c = data[x];
		if (ascii)
		{
			if ((c >= 97 && c <= 122) || (c >= 193 && c <= 218))
				c &= 95;
			else if (c >= 65 && c <= 90)
				c |= 32;
			else if (c == 13)
				c = 10;
		}
		fullcmd[x + 3] = c;
	}

	uii_settarget(TARGET_NETWORK);
	uii_sendcommand(fullcmd, 3 + strlen(data));


	uii_readdata();
	uii_readstatus();
	uii_accept();

	uii_target = tempTarget;

	uii_data_index = 0;
	uii_data_len = 0;
}

void uii_socketwritechar(char socketid, char one_char)
// Write a single character to a socket
// Input: socketid - the ID of the socket to write to
//        one_char - the character to write
{
	temp_string_onechar[0] = one_char;
	temp_string_onechar[1] = 0;

	uii_socketwrite(socketid, temp_string_onechar);
}

void uii_socketwrite(char socketid, char *data)
// Write data to a socket
// Input: socketid - the ID of the socket to write to
//        data - the data to write
{
	uii_socketwrite_convert_parameter(socketid, data, 0);
}

void uii_socketwrite_ascii(char socketid, char *data)
// Write ASCII data to a socket
// Input: socketid - the ID of the socket to write to
//        data - the data to write
{
	uii_socketwrite_convert_parameter(socketid, data, 1);
}

char uii_tcp_nextchar(char socketid)
// Get the next character from the TCP stream
// Input: socketid - the ID of the socket to read from
// Output: the next character read from the TCP stream
{
	char result;
	if (uii_data_index < uii_data_len)
	{
		result = uii_data[uii_data_index + 2];
		uii_data_index++;
	}
	else
	{
		do
		{
			uii_data_len = uii_socketread(socketid, DATA_QUEUE_SZ - 4);
			if (uii_data_len == 0)
				return 0; // EOF
		} while (uii_data_len == -1);
		result = uii_data[2];
		uii_data_index = 1;
	}
	return result;
}

unsigned uii_tcp_nextline_convert_parameter(char socketid, char *result, unsigned swapCase)
// Get the next line from the TCP stream with option to swap case
// Input: socketid - the ID of the socket to read from
//        result - the buffer to store the line
//        swapCase - whether to swap the case of the characters
// Output: 1 if a line was read, 0 if EOF
{
	unsigned c, count = 0;
	*result = 0;
	while ((c = uii_tcp_nextchar(socketid)) != 0 && c != 0x0A)
	{
		if (c == 0x0D)
		{
			continue;
		}
		else if (swapCase)
		{
			if ((c >= 97 && c <= 122) || (c >= 193 && c <= 218))
				c &= 95;
			else if (c >= 65 && c <= 90)
				c |= 32;
		}
		result[count++] = c;
	}
	result[count] = 0;
	return c != 0 || count > 0;
}

unsigned uii_tcp_nextline(char socketid, char *result)
// Get the next line from the TCP stream
// Input: socketid - the ID of the socket to read from
//        result - the buffer to store the line
// Output: 1 if a line was read, 0 if EOF
{
	return uii_tcp_nextline_convert_parameter(socketid, result, 0);
}

unsigned uii_tcp_nextline_ascii(char socketid, char *result)
{
	return uii_tcp_nextline_convert_parameter(socketid, result, 1);
}

void uii_reset_uiidata()
// Reset the UI data
{
	uii_data_len = 0;
	uii_data_index = 0;
	memset(uii_data, 0, DATA_QUEUE_SZ * 2);
	memset(uii_status, 0, STATUS_QUEUE_SZ);
}

void uii_tcp_emptybuffer()
// Empty the TCP buffer
{
	uii_data_index = 0;
}

#pragma code(code)
#pragma data(data)
#pragma bss(bss)
