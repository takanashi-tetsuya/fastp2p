#ifndef FASTP2P_EXIT_POLICY_H
#define FASTP2P_EXIT_POLICY_H
#include "platform.h"
#include <json-c/json.h>

/* Which destinations a peer may ask this node to open (TUN_OPEN for a forward or a SOCKS5
 * exit). Configured with network.AllowedTargets, a list of entries
 *   "*"                     any address, any port
 *   "127.0.0.1:22"          one address and port
 *   "192.168.0.0/16"        a prefix, any port
 *   "10.0.0.0/8:8000-8100"  a prefix and a port range
 *   "[::1]:22", "[fd00::/8]:443", "*:443"
 * The check runs on the resolved address, so a host name cannot be used to reach a target
 * the list does not allow. Without the setting, forwards may reach any address, and SOCKS5
 * exits may not reach loopback, link-local (which includes cloud metadata at 169.254.169.254),
 * unspecified or multicast addresses. */
#define FP_EXIT_POLICY_MAX 64

typedef struct {
    int family; /* 0 = any */
    uint8_t addr[16];
    unsigned prefix;
    uint16_t port_lo, port_hi;
} fp_exit_rule;

typedef struct {
    int configured;
    unsigned count;
    fp_exit_rule rules[FP_EXIT_POLICY_MAX];
} fp_exit_policy;

/* Parses a JSON array of strings; NULL clears the setting. Returns 0, or -1 when invalid
 * (out is left unchanged). */
int fp_exit_policy_parse(fp_exit_policy *out, json_object *list);
int fp_exit_policy_allows(const fp_exit_policy *policy, const op_addr *target, int socks_exit);
#endif
