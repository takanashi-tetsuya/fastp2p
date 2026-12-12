#include "exit_policy.h"
#include <stdlib.h>
#include <string.h>

static int parse_port(const char *s, uint16_t *out) {
    char *end = NULL;
    if (!*s || *s < '0' || *s > '9')
        return -1;
    unsigned long v = strtoul(s, &end, 10);
    if (*end || v < 1 || v > 65535)
        return -1;
    *out = (uint16_t)v;
    return 0;
}
static int parse_ports(const char *s, fp_exit_rule *r) {
    char buf[16];
    if (strlen(s) >= sizeof(buf))
        return -1;
    strcpy(buf, s);
    char *dash = strchr(buf, '-');
    if (dash)
        *dash++ = 0;
    if (parse_port(buf, &r->port_lo) || (dash ? parse_port(dash, &r->port_hi) : (r->port_hi = r->port_lo, 0)))
        return -1;
    return r->port_lo <= r->port_hi ? 0 : -1;
}
static int parse_address(const char *s, fp_exit_rule *r) {
    char buf[64];
    if (!strcmp(s, "*")) {
        r->family = 0;
        r->prefix = 0;
        return 0;
    }
    if (strlen(s) >= sizeof(buf))
        return -1;
    strcpy(buf, s);
    char *slash = strchr(buf, '/');
    if (slash)
        *slash++ = 0;
    op_addr a;
    memset(&a, 0, sizeof(a));
    if (op_addr_from_text(&a, buf, 0))
        return -1;
    op_addr_normalize(&a);
    unsigned max;
    if (a.u.sa.sa_family == AF_INET) {
        r->family = AF_INET;
        memcpy(r->addr, &a.u.in.sin_addr, 4);
        max = 32;
    } else if (a.u.sa.sa_family == AF_INET6) {
        r->family = AF_INET6;
        memcpy(r->addr, &a.u.in6.sin6_addr, 16);
        max = 128;
    } else {
        return -1;
    }
    r->prefix = max;
    if (slash) {
        char *end = NULL;
        unsigned long p = strtoul(slash, &end, 10);
        if (!*slash || *end || p > max)
            return -1;
        r->prefix = (unsigned)p;
    }
    return 0;
}
static int parse_entry(const char *s, fp_exit_rule *r) {
    char buf[96];
    memset(r, 0, sizeof(*r));
    r->port_lo = 1;
    r->port_hi = 65535;
    if (!s || !*s || strlen(s) >= sizeof(buf))
        return -1;
    strcpy(buf, s);
    const char *addr = buf, *ports = NULL;
    if (buf[0] == '[') {
        char *close = strchr(buf, ']');
        if (!close)
            return -1;
        *close = 0;
        addr = buf + 1;
        if (close[1] == ':')
            ports = close + 2;
        else if (close[1])
            return -1;
    } else {
        char *colon = strchr(buf, ':');
        if (colon && !strchr(colon + 1, ':')) { /* exactly one colon: IPv4 or "*" with a port */
            *colon = 0;
            ports = colon + 1;
        }
    }
    if (parse_address(addr, r))
        return -1;
    return ports ? parse_ports(ports, r) : 0;
}
int fp_exit_policy_parse(fp_exit_policy *out, json_object *list) {
    fp_exit_policy p;
    memset(&p, 0, sizeof(p));
    if (list) {
        if (!json_object_is_type(list, json_type_array) ||
            json_object_array_length(list) > FP_EXIT_POLICY_MAX)
            return -1;
        for (size_t i = 0; i < json_object_array_length(list); ++i) {
            json_object *item = json_object_array_get_idx(list, i);
            if (!json_object_is_type(item, json_type_string) ||
                parse_entry(json_object_get_string(item), &p.rules[p.count]))
                return -1;
            ++p.count;
        }
        p.configured = 1;
    }
    *out = p;
    return 0;
}
static int prefix_match(const uint8_t *a, const uint8_t *b, unsigned bits) {
    unsigned bytes = bits / 8, rest = bits % 8;
    if (memcmp(a, b, bytes))
        return 0;
    if (!rest)
        return 1;
    uint8_t mask = (uint8_t)(0xFFu << (8 - rest));
    return (a[bytes] & mask) == (b[bytes] & mask);
}
/* Loopback, link-local, unspecified and multicast: never a SOCKS5 exit target by default. */
static int local_only(const op_addr *a) {
    if (a->u.sa.sa_family == AF_INET) {
        const uint8_t *b = (const uint8_t *)&a->u.in.sin_addr;
        return b[0] == 127 || b[0] == 0 || (b[0] == 169 && b[1] == 254) || b[0] >= 224;
    }
    if (a->u.sa.sa_family == AF_INET6) {
        static const uint8_t zero[16];
        const uint8_t *b = a->u.in6.sin6_addr.s6_addr;
        if (!memcmp(b, zero, 15) && (b[15] == 0 || b[15] == 1))
            return 1;
        return (b[0] == 0xFE && (b[1] & 0xC0) == 0x80) || b[0] == 0xFF;
    }
    return 1;
}
int fp_exit_policy_allows(const fp_exit_policy *policy, const op_addr *target, int socks_exit) {
    op_addr a = *target;
    op_addr_normalize(&a);
    if (a.u.sa.sa_family != AF_INET && a.u.sa.sa_family != AF_INET6)
        return 0;
    if (!policy || !policy->configured)
        return !socks_exit || !local_only(&a);
    const uint8_t *bytes = a.u.sa.sa_family == AF_INET ? (const uint8_t *)&a.u.in.sin_addr
                                                       : a.u.in6.sin6_addr.s6_addr;
    uint16_t port = op_addr_port(&a);
    for (unsigned i = 0; i < policy->count; ++i) {
        const fp_exit_rule *r = &policy->rules[i];
        if (port < r->port_lo || port > r->port_hi)
            continue;
        if (r->family && (r->family != a.u.sa.sa_family || !prefix_match(bytes, r->addr, r->prefix)))
            continue;
        return 1;
    }
    return 0;
}
