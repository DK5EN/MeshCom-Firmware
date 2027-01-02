// Per-node network settings of the Linux port. Many nodes run on one PC, so nothing is fixed:
// every address and port the node listens on goes through these functions. The settings come from
// the node's own configuration (port.h: an argument --key=value or a line key=value in <dir>/node.conf):
//
//   net_addr=127.0.1.7     the node's own IPv4 address: a socket the firmware binds to all addresses gets
//                          this one, one it binds to an address of its own keeps that. Reported as its IP.
//                          Not set: all addresses of the PC, reported IP = the PC's own; a second
//                          node on the PC then needs other ports (net_port_<port>).
//   net_udp_addr=0.0.0.0   the same for the UDP sockets alone; 0.0.0.0 = all addresses. Default: net_addr.
//   net_port_80=18083      this node listens on 18083 where the firmware asks for 80.
//                          One key per port; a port without one stays as asked.
//   net_off=1              the node stays offline: no internet socket, no listening port, no name lookup.
//                          Default with a simulated clock (--clock=sim), so a replay gives the same
//                          result on every run and never reaches a real server; net_off=0 switches
//                          the network on there. With the network off on the real clock a radio=tcp:
//                          ends the node at its first network call (64). With a simulated clock the
//                          radio part ends it at the start (64), whatever net_off says.
//                          One line on stderr at the node's first network call says which it is:
//                          "[NET ]...network off" or "[NET ]...network on".
//
// The link option -Wl,--wrap=bind sends every bind() of the program through these settings
// (net_node.cpp), so the firmware's own sockets (console, KISS) follow them as WiFiServer and WiFiUDP do.
// A bind() that fails says so on stderr: the firmware does not look at the result.
// The link option -Wl,--wrap=socket is the off switch: no internet socket while the network is off.
// The link option -Wl,--wrap=recv gives a recv() of no bytes lwIP's answer (net_node.cpp).
#pragma once
#include <netinet/in.h>
#include <stdint.h>
#include <sys/socket.h>

#ifdef __cplusplus
extern "C" {
#endif
// The node's own address in network byte order; 0 = not set.
uint32_t net_node_addr(void);
// The port this node really uses where the firmware asks for `port` (host byte order).
uint16_t net_node_port(uint16_t port);
// 1 = the node is kept offline (net_off=1, or a simulated clock without net_off=0).
int net_node_off(void);
// IPv4 address of a host name through the PC's resolver, network byte order; 0 = not found.
// While it waits the whole node waits, as the board's main loop does, for 3 s at most. A lookup that takes
// longer goes on beside the node, and until it ends every name is "not found" at once.
uint32_t net_node_lookup(const char *host);
// The kernel drops what this socket, open at `port` on the address `own` (0 = all), sent to itself; 0 = done.
int net_drop_own(int fd, uint16_t port, in_addr_t own);
#ifdef __cplusplus
}
#endif
