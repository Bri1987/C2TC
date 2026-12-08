#define _GNU_SOURCE
#include "queries_shim.h"
#include <ifaddrs.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <string.h>
#include <errno.h>
static int interface_mode, interface_frees;
static struct ifaddrs interfaces[3];
static char interface_names[3][16];
static struct sockaddr_in addr4, mask4;
static struct sockaddr_in6 addr6, mask6;
static struct sockaddr other;
static int dns_calls, dns_frees, dns_hints_ok;
static struct addrinfo hosts[4];
static struct sockaddr_in host4;
static struct sockaddr_in6 host6;
static struct sockaddr host_other;
static char canonical[32];
int __real_getifaddrs(struct ifaddrs **);
void __real_freeifaddrs(struct ifaddrs *);
int __real_getaddrinfo(const char *, const char *, const struct addrinfo *, struct addrinfo **);
void __real_freeaddrinfo(struct addrinfo *);
void c2tc_test_interfaces(int mode) { interface_mode = mode; interface_frees = 0; }
int c2tc_test_interface_frees(void) { return interface_frees; }
void c2tc_test_dns_reset(void) { dns_calls = dns_frees = 0; dns_hints_ok = 1; }
int c2tc_test_dns_calls(void) { return dns_calls; }
int c2tc_test_dns_frees(void) { return dns_frees; }
int c2tc_test_dns_hints(void) { return dns_hints_ok; }
int __wrap_getifaddrs(struct ifaddrs **out) {
    if (interface_mode == 0) return __real_getifaddrs(out);
    if (interface_mode == 2) { errno = EACCES; return -1; }
    if (interface_mode == 3) { *out = NULL; return 0; }
    memset(interfaces, 0, sizeof(interfaces)); memset(interface_names, 0, sizeof(interface_names));
    memcpy(interface_names[0], "v4\377", 4); strcpy(interface_names[1], "v6");
    memset(&addr4, 0, sizeof(addr4)); addr4.sin_family = AF_INET; inet_pton(AF_INET, "192.0.2.1", &addr4.sin_addr);
    mask4 = addr4; inet_pton(AF_INET, "255.255.255.0", &mask4.sin_addr);
    memset(&addr6, 0, sizeof(addr6)); addr6.sin6_family = AF_INET6; addr6.sin6_scope_id = 7; addr6.sin6_flowinfo = htonl(9);
    inet_pton(AF_INET6, "2001:db8::7", &addr6.sin6_addr); mask6 = addr6;
    inet_pton(AF_INET6, "ffff:ffff:ffff:ffff::", &mask6.sin6_addr);
    memset(&other, 0, sizeof(other)); other.sa_family = AF_UNIX; other.sa_data[13] = 0x5a;
    for (int i = 0; i < 3; ++i) { interfaces[i].ifa_name = interface_names[i]; interfaces[i].ifa_next = i < 2 ? &interfaces[i + 1] : NULL; }
    interfaces[0].ifa_flags = 0x80040001U; interfaces[0].ifa_addr = (struct sockaddr *)&addr4; interfaces[0].ifa_netmask = (struct sockaddr *)&mask4;
    interfaces[1].ifa_flags = 8; interfaces[1].ifa_addr = (struct sockaddr *)&addr6; interfaces[1].ifa_netmask = (struct sockaddr *)&mask6;
    interfaces[2].ifa_addr = &other; *out = interfaces; return 0;
}
void __wrap_freeifaddrs(struct ifaddrs *head) {
    ++interface_frees;
    if (head == interfaces) {
        memset(interface_names, 'x', sizeof(interface_names)); memset(&addr4, 0xa5, sizeof(addr4)); memset(&addr6, 0xa5, sizeof(addr6)); return;
    }
    if (head != NULL) __real_freeifaddrs(head);
}
int __wrap_getaddrinfo(const char *node, const char *service, const struct addrinfo *hints, struct addrinfo **out) {
    ++dns_calls;
    if (node == NULL || (strcmp(node, "c2tc.test") && strcmp(node, "c2tc-\377.test") &&
        strcmp(node, "fail.c2tc.test") && strcmp(node, "system.c2tc.test") && strcmp(node, "other.c2tc.test") && strcmp(node, "short.c2tc.test") && strcmp(node, "tiny.c2tc.test") && strcmp(node, "null.c2tc.test")))
        return __real_getaddrinfo(node, service, hints, out);
    if (service == NULL || strcmp(service, "+00080") || hints == NULL || hints->ai_socktype != 43 || hints->ai_protocol != 44 || hints->ai_flags != AI_CANONNAME)
        dns_hints_ok = 0;
    if (!strcmp(node, "fail.c2tc.test")) { errno = ENETUNREACH; return EAI_AGAIN; }
    if (!strcmp(node, "system.c2tc.test")) { errno = ENETDOWN; return EAI_SYSTEM; }
    memset(hosts, 0, sizeof(hosts)); memset(&host4, 0, sizeof(host4)); memset(&host6, 0, sizeof(host6));
    host4.sin_family = AF_INET; host4.sin_port = htons(321); inet_pton(AF_INET, "192.0.2.3", &host4.sin_addr);
    host6.sin6_family = AF_INET6; host6.sin6_port = htons(654); host6.sin6_scope_id = 77; host6.sin6_flowinfo = htonl(99); inet_pton(AF_INET6, "2001:db8::9", &host6.sin6_addr);
    memset(&host_other, 0, sizeof(host_other)); host_other.sa_family = AF_UNIX;
    for (int i = 0; i < 4; ++i) hosts[i].ai_next = i < 3 ? &hosts[i + 1] : NULL;
    hosts[0].ai_family = AF_UNIX; hosts[0].ai_addr = &host_other; hosts[0].ai_addrlen = sizeof(host_other);
    hosts[1].ai_family = AF_INET6; hosts[1].ai_addr = (struct sockaddr *)&host6; hosts[1].ai_addrlen = sizeof(host6);
    for (int i = 2; i < 4; ++i) { hosts[i].ai_family = AF_INET; hosts[i].ai_addr = (struct sockaddr *)&host4; hosts[i].ai_addrlen = sizeof(host4); }
    if (!strcmp(node, "other.c2tc.test")) hosts[0].ai_next = NULL;
    if (!strcmp(node, "short.c2tc.test")) { hosts[0] = hosts[2]; hosts[0].ai_addrlen = 4; hosts[0].ai_next = NULL; }
    if (!strcmp(node, "tiny.c2tc.test")) { hosts[0] = hosts[2]; hosts[0].ai_addrlen = 1; hosts[0].ai_next = NULL; }
    if (!strcmp(node, "null.c2tc.test")) { hosts[0] = hosts[2]; hosts[0].ai_addr = NULL; hosts[0].ai_next = NULL; }
    memcpy(canonical, "canon\377.test", 12);
    if (hints && (hints->ai_flags & AI_CANONNAME)) hosts[0].ai_canonname = canonical;
    for (int i = 0; i < 4; ++i) {
        hosts[i].ai_flags = hints ? hints->ai_flags : 0;
        hosts[i].ai_socktype = hints ? hints->ai_socktype : SOCK_DGRAM;
        hosts[i].ai_protocol = hints ? hints->ai_protocol : IPPROTO_UDP;
    }
    *out = hosts; return 0;
}
void __wrap_freeaddrinfo(struct addrinfo *head) {
    ++dns_frees;
    if (head == hosts) { memset(canonical, 'x', sizeof(canonical)); memset(&host_other, 0xa5, sizeof(host_other)); memset(&host4, 0xa5, sizeof(host4)); memset(&host6, 0xa5, sizeof(host6)); return; }
    if (head != NULL) __real_freeaddrinfo(head);
}
