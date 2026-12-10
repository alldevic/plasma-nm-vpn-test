/* SPDX-License-Identifier: MIT */
/* Validators and schema (2.2): input → accepted, or rejected with the expected code and parameters. */
#include <arpa/inet.h>
#include <string.h>

#include "pnv-profile.h"

typedef struct {
    const char *value;
    PnvCode code;
    gint64 position;
} Case;

#define OK(v) {v, PNV_OK, -1}
#define NO(v, c, pos) {v, c, pos}
#define ANY -2

static void expect(const char *what, const char *value, gboolean ok, const PnvProblem *p, const Case *c)
{
    if (c->code == PNV_OK) {
        if (!ok)
            g_error("%s: \"%s\" rejected: %s", what, g_strescape(value, NULL), pnv_code_name(p->code));
        return;
    }
    if (ok)
        g_error("%s: \"%s\" accepted, want %s", what, g_strescape(value, NULL), pnv_code_name(c->code));
    if (p->code != c->code || (c->position != ANY && p->position != c->position))
        g_error("%s: \"%s\": got %s at %" G_GINT64_FORMAT ", want %s at %" G_GINT64_FORMAT, what,
                g_strescape(value, NULL), pnv_code_name(p->code), p->position, pnv_code_name(c->code), c->position);
}

static void test_string(void)
{
    static const Case cases[] = {
        OK("plain"),
        OK("ünï"),
        NO("a\nb", PNV_E_CONTROL_CHAR, 1),
        NO("a\rb", PNV_E_CONTROL_CHAR, 1),
        NO("\tx", PNV_E_CONTROL_CHAR, 0),
        NO("x\x7f", PNV_E_CONTROL_CHAR, 1),
        NO("a\xc2\x85", PNV_E_CONTROL_CHAR, 1),
        NO("a\xe2\x80\xa8", PNV_E_CONTROL_CHAR, 1),
        NO("ab\xff", PNV_E_NOT_UTF8, 2),
        NO("0123456789a", PNV_E_TOO_LONG, -1),
    };
    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_auto(PnvProblem) p = {0};
        expect("string", cases[i].value, pnv_check_string("k", cases[i].value, 10, &p), &p, &cases[i]);
    }
}

static void test_host(void)
{
    g_autofree char *label64 = g_strnfill(64, 'a'), *l63 = g_strnfill(63, 'b'), *l61 = g_strnfill(61, 'e');
    g_autofree char *long_name = g_strjoin(".", "a", l63, l63, l63, l61, NULL);
    const Case cases[] = {
        OK("example.com"),
        OK("vpn-1.example.com."),
        OK("localhost"),
        OK("xn--d1acufc.xn--p1ai"),
        OK("198.51.100.1"),
        OK("2001:db8::1"),
        OK("::ffff:198.51.100.1"),
        NO("", PNV_E_EMPTY, -1),
        NO("a..b", PNV_E_BAD_HOST, 2),
        NO(".a", PNV_E_BAD_HOST, 0),
        NO("-a.com", PNV_E_BAD_HOST, 0),
        NO("a-.com", PNV_E_BAD_HOST, 1),
        NO("a_b.com", PNV_E_BAD_HOST, 1),
        NO("exa mple.com", PNV_E_BAD_HOST, 3),
        NO("ex\nample.com", PNV_E_CONTROL_CHAR, 2),
        NO("1.2.3.256", PNV_E_BAD_HOST, 0),
        NO("1.2.3", PNV_E_BAD_HOST, 0),
        NO("[2001:db8::1]", PNV_E_BAD_HOST, 0),
        NO("fe80::1%eth0", PNV_E_BAD_HOST, 0),
        NO("2001:db8::1::2", PNV_E_BAD_HOST, 0),
        NO(label64, PNV_E_BAD_HOST, 63),
        NO(long_name, PNV_E_TOO_LONG, -1),
    };
    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_auto(PnvProblem) p = {0};
        expect("host", cases[i].value, pnv_check_host("server", cases[i].value, &p), &p, &cases[i]);
    }
}

static void test_port(void)
{
    static const Case cases[] = {
        OK("1"), OK("443"), OK("65535"),
        NO("0", PNV_E_BAD_PORT, -1), NO("65536", PNV_E_BAD_PORT, -1), NO("-1", PNV_E_BAD_PORT, -1),
        NO("080", PNV_E_BAD_PORT, -1), NO("", PNV_E_BAD_PORT, -1), NO("443 ", PNV_E_BAD_PORT, -1),
        NO("+443", PNV_E_BAD_PORT, -1), NO("99999999999", PNV_E_BAD_PORT, -1),
    };
    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_auto(PnvProblem) p = {0};
        guint16 port;
        expect("port", cases[i].value, pnv_parse_port("port", cases[i].value, &port, &p), &p, &cases[i]);
    }
}

static void test_ports(void)
{
    static const Case cases[] = {
        OK("443"), OK("443,5000-6000"), OK("1-65535"), OK("5000-5000"),
        NO("6000-5000", PNV_E_BAD_PORT_RANGE, 0),
        NO("443,6000-5000", PNV_E_BAD_PORT_RANGE, 4),
        NO("443,,80", PNV_E_BAD_PORTS, 4),
        NO("443,", PNV_E_BAD_PORTS, 4),
        NO(",443", PNV_E_BAD_PORTS, 0),
        NO("0", PNV_E_BAD_PORTS, 0),
        NO("65536", PNV_E_BAD_PORTS, 0),
        NO("1-2-3", PNV_E_BAD_PORTS, 0),
        NO("-5", PNV_E_BAD_PORTS, 0),
        NO("5-", PNV_E_BAD_PORTS, 0),
        NO(" 443", PNV_E_BAD_PORTS, 0),
        NO("443\n", PNV_E_CONTROL_CHAR, 3),
        NO("1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33",
           PNV_E_TOO_MANY, -1),
    };
    g_auto(PnvProblem) p = {0};
    g_autoptr(GArray) ranges = NULL;

    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_auto(PnvProblem) q = {0};
        g_autoptr(GArray) r = NULL;
        expect("ports", cases[i].value, pnv_parse_ports("ports", cases[i].value, &r, &q), &q, &cases[i]);
    }
    g_assert_true(pnv_parse_ports("ports", "443,5000-6000", &ranges, &p));
    g_assert_cmpuint(ranges->len, ==, 2);
    g_assert_cmpuint(g_array_index(ranges, PnvPortRange, 0).first, ==, 443);
    g_assert_cmpuint(g_array_index(ranges, PnvPortRange, 0).last, ==, 443);
    g_assert_cmpuint(g_array_index(ranges, PnvPortRange, 1).first, ==, 5000);
    g_assert_cmpuint(g_array_index(ranges, PnvPortRange, 1).last, ==, 6000);
}

static void test_numbers(void)
{
    static const Case cases[] = {
        OK("1280"), OK("9000"),
        NO("1279", PNV_E_OUT_OF_RANGE, -1), NO("9001", PNV_E_OUT_OF_RANGE, -1),
        NO("1e3", PNV_E_BAD_NUMBER, -1), NO("0x500", PNV_E_BAD_NUMBER, -1), NO("", PNV_E_BAD_NUMBER, -1),
    };
    gboolean b;

    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_auto(PnvProblem) p = {0};
        guint v;
        expect("uint", cases[i].value, pnv_parse_uint("mtu", cases[i].value, 1280, 9000, &v, &p), &p, &cases[i]);
    }
    g_assert_true(pnv_parse_bool("k", "yes", &b, NULL) && b);
    g_assert_true(pnv_parse_bool("k", "no", &b, NULL) && !b);
    g_assert_false(pnv_parse_bool("k", "Yes", &b, NULL));
    g_assert_false(pnv_parse_bool("k", "1", &b, NULL));
}

static void test_encodings(void)
{
    static const Case b64[] = {
        OK("YWJjZGVmZ2hpamtsbW5vcHFyc3R1dnd4eXphYmNkZWY="),
        NO("YWJjZGVmZ2hpamtsbW5vcHFyc3R1dnd4eXphYmNkZWY", PNV_E_BAD_LENGTH, -1),
        NO("YWJjZGVmZ2hpamtsbW5vcHFyc3R1dnd4eXphYmNkZWZn", PNV_E_BAD_BASE64, 43),
        NO("YWJjZGVmZ2hpamtsbW5vcHFyc3R1dnd4eXphYmNkZWY=YQ==", PNV_E_BAD_BASE64, 43),
        /* Well-formed base64 of another length (8.15): a wrong length, whatever the padding. */
        NO("MDEyMzQ1Njc4OWFiY2RlZg==", PNV_E_BAD_LENGTH, -1),
        NO("YWJjZGVmZ2hpamtsbW5vcHFyc3R1dnd4eXphYmNkZWZ=", PNV_E_BAD_BASE64, 42),
        NO("YWJjZGVmZ2hpamtsbW5vcHFy-3R1dnd4eXphYmNkZWY=", PNV_E_BAD_BASE64, 24),
        NO("", PNV_E_BAD_LENGTH, -1),
    };
    static const Case hex[] = {
        OK("ba884517a1f3d7a0e3b5d1e5a1f3d7a0e3b5d1e5a1f3d7a0e3b5d1e5a1f3d7a0"),
        OK("BA:88:45:17:A1:F3:D7:A0:E3:B5:D1:E5:A1:F3:D7:A0:E3:B5:D1:E5:A1:F3:D7:A0:E3:B5:D1:E5:A1:F3:D7:A0"),
        NO("ba884517a1f3d7a0e3b5d1e5a1f3d7a0e3b5d1e5a1f3d7a0e3b5d1e5a1f3d7a", PNV_E_BAD_HEX, 63),
        NO("ba884517a1f3d7a0e3b5d1e5a1f3d7a0e3b5d1e5a1f3d7a0e3b5d1e5a1f3d7", PNV_E_BAD_LENGTH, -1),
        NO("zz884517a1f3d7a0e3b5d1e5a1f3d7a0e3b5d1e5a1f3d7a0e3b5d1e5a1f3d7a0", PNV_E_BAD_HEX, 0),
        NO("BA:88:45:17:A1:F3:D7:A0:E3:B5:D1:E5:A1:F3:D7:A0:E3:B5:D1:E5:A1:F3:D7:A0:E3:B5:D1:E5:A1:F3:D7:A0:",
           PNV_E_BAD_HEX, 95),
        NO("BA88:45", PNV_E_BAD_HEX, 2),
    };
    for (gsize i = 0; i < G_N_ELEMENTS(b64); i++) {
        g_auto(PnvProblem) p = {0};
        g_autoptr(GBytes) out = NULL;
        expect("base64", b64[i].value, pnv_parse_base64("key", b64[i].value, 32, &out, &p), &p, &b64[i]);
        if (out)
            g_assert_cmpuint(g_bytes_get_size(out), ==, 32);
    }
    for (gsize i = 0; i < G_N_ELEMENTS(hex); i++) {
        g_auto(PnvProblem) p = {0};
        g_autoptr(GBytes) out = NULL;
        expect("hex", hex[i].value, pnv_parse_hex("pin", hex[i].value, 32, &out, &p), &p, &hex[i]);
        if (out)
            g_assert_cmpuint(((const guint8 *)g_bytes_get_data(out, NULL))[0], ==, 0xba);
    }
}

static void test_lists(void)
{
    static const Case ip4[] = {
        OK("1.1.1.1"), OK("1.1.1.1, 9.9.9.9"), OK("1.1.1.1,9.9.9.9"),
        NO("1.1.1.1,,9.9.9.9", PNV_E_BAD_IP, 1), NO("2001:db8::1", PNV_E_BAD_IP, 0),
        NO("1.1.1", PNV_E_BAD_IP, 0), NO("01.1.1.1", PNV_E_BAD_IP, 0),
        NO("1.1.1.1,1.1.1.2,1.1.1.3,1.1.1.4,1.1.1.5,1.1.1.6,1.1.1.7,1.1.1.8,1.1.1.9", PNV_E_TOO_MANY, -1),
    };
    static const Case alpn[] = {
        OK("h3"), OK("h3,h2"), OK("h3, h2"),
        NO("h3,,h2", PNV_E_BAD_ALPN, 1), NO("", PNV_E_BAD_ALPN, 0), NO("h\x7f", PNV_E_CONTROL_CHAR, 1),
        NO("h3,\xc3\xa9", PNV_E_BAD_ALPN, 1),
    };
    for (gsize i = 0; i < G_N_ELEMENTS(ip4); i++) {
        g_auto(PnvProblem) p = {0};
        g_autoptr(GPtrArray) out = NULL;
        expect("ip4", ip4[i].value, pnv_parse_ip4_list("dns", ip4[i].value, 8, &out, &p), &p, &ip4[i]);
    }
    for (gsize i = 0; i < G_N_ELEMENTS(alpn); i++) {
        g_auto(PnvProblem) p = {0};
        g_autoptr(GPtrArray) out = NULL;
        expect("alpn", alpn[i].value, pnv_parse_alpn("tls-alpn", alpn[i].value, &out, &p), &p, &alpn[i]);
    }
}

static char *cidrs(const char *value)
{
    g_autoptr(GArray) list = NULL;
    GString *out;

    if (!pnv_parse_cidr4_list("allowed-ips", value, 64, &list, NULL))
        return g_strdup("rejected");
    out = g_string_new(NULL);
    for (guint i = 0; i < list->len; i++) {
        PnvCidr4 c = g_array_index(list, PnvCidr4, i);
        g_string_append_printf(out, "%s%u.%u.%u.%u/%u", i ? "," : "", c.address >> 24, c.address >> 16 & 0xff,
                               c.address >> 8 & 0xff, c.address & 0xff, c.prefix);
    }
    return g_string_free(out, FALSE);
}

static void test_ip_list(void)
{
    static const struct {
        const char *in;
        guint n4, n6;
        PnvCode code;
        gint64 position;
    } cases[] = {
        {"1.1.1.1, 2606:4700:4700::1111", 1, 1, PNV_OK, -1},
        {"2001:db8::1,2001:db8::2", 0, 2, PNV_OK, -1},
        {"9.9.9.9", 1, 0, PNV_OK, -1},
        {"fe80::1%eth0", 0, 0, PNV_E_BAD_IP, 0},
        {"1.1.1.1,2001:db8::/64", 0, 0, PNV_E_BAD_IP, 1},
        {"1.1.1.1,,::1", 0, 0, PNV_E_BAD_IP, 1},
        {"1.1.1.1,::1,1.1.1.2,::2,1.1.1.3,::3,1.1.1.4,::4,1.1.1.5", 0, 0, PNV_E_TOO_MANY, -1},
    };
    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_auto(PnvProblem) p = {0};
        g_autoptr(GPtrArray) out4 = NULL, out6 = NULL;
        gboolean ok = pnv_parse_ip_list("dns", cases[i].in, 8, &out4, &out6, &p);
        Case c = {cases[i].in, cases[i].code, cases[i].position};

        expect("ip", cases[i].in, ok, &p, &c);
        if (ok && ((out4 ? out4->len : 0) != cases[i].n4 || (out6 ? out6->len : 0) != cases[i].n6))
            g_error("ip \"%s\": got %u + %u entries", cases[i].in, out4 ? out4->len : 0, out6 ? out6->len : 0);
    }
}

/* Both families as "<IPv4 list>|<IPv6 list>". */
static char *cidrs6(const char *value)
{
    g_autoptr(GArray) list = NULL, list6 = NULL;
    GString *out;

    if (!pnv_parse_cidr_list("allowed-ips", value, 64, &list, &list6, NULL))
        return g_strdup("rejected");
    out = g_string_new(NULL);
    for (guint i = 0; i < list->len; i++) {
        PnvCidr4 c = g_array_index(list, PnvCidr4, i);
        g_string_append_printf(out, "%s%u.%u.%u.%u/%u", i ? "," : "", c.address >> 24, c.address >> 16 & 0xff,
                               c.address >> 8 & 0xff, c.address & 0xff, c.prefix);
    }
    g_string_append_c(out, '|');
    for (guint i = 0; list6 && i < list6->len; i++) {
        const PnvCidr6 *c = &g_array_index(list6, PnvCidr6, i);
        char text[INET6_ADDRSTRLEN];
        g_string_append_printf(out, "%s%s/%u", i ? "," : "", inet_ntop(AF_INET6, c->address, text, sizeof text),
                               c->prefix);
    }
    return g_string_free(out, FALSE);
}

static void test_cidr6(void)
{
    static const struct {
        const char *in, *out;
    } cases[] = {
        {"::/1,8000::/1", "|::/0"},
        {"8000::/1, ::/1, 10.0.0.0/8", "10.0.0.0/8|::/0"},
        {"0.0.0.0/1,128.0.0.0/1,::/1,8000::/1", "0.0.0.0/0|::/0"},
        {"::/1,::/1,8000::/1", "|::/0"},
        {"::/1", "|::/1"},
        {"::/0,::/1,8000::/1", "|::/0"},
        {"2001:db8::/32,2001:db8::/32", "|2001:db8::/32"},
        {"2001:db8:64::2", "|2001:db8:64::2/128"},
        {"10.0.0.0/8", "10.0.0.0/8|"},
        {"2001:db8::/129", "rejected"},
        {"2001:db8::/032", "rejected"},
        {"2001:db8::/32/1", "rejected"},
        {"2001:db8:::1/64", "rejected"},
        {"fe80::1%eth0/64", "rejected"},
    };
    g_autoptr(GString) many = g_string_new("10.0.0.0/8");

    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_autofree char *got = cidrs6(cases[i].in);
        if (strcmp(got, cases[i].out) != 0)
            g_error("cidr6 \"%s\": got %s, want %s", cases[i].in, got, cases[i].out);
    }
    /* The limit counts both families. */
    for (guint i = 1; i < 64; i++)
        g_string_append_printf(many, ",2001:db8:%x::/48", i);
    g_assert_cmpstr(cidrs6(many->str), !=, "rejected");
    g_string_append(many, ",2001:db8:ffff::/48");
    g_assert_cmpstr(cidrs6(many->str), ==, "rejected");
}

static void test_cidr(void)
{
    static const struct {
        const char *in, *out;
    } cases[] = {
        {"0.0.0.0/1,128.0.0.0/1", "0.0.0.0/0"},
        {"128.0.0.0/1, 0.0.0.0/1", "0.0.0.0/0"},
        {"10.0.0.0/8,0.0.0.0/1,192.168.0.0/16,128.0.0.0/1", "10.0.0.0/8,0.0.0.0/0,192.168.0.0/16"},
        {"0.0.0.0/1", "0.0.0.0/1"},
        {"128.0.0.0/1,10.0.0.0/8", "128.0.0.0/1,10.0.0.0/8"},
        {"0.0.0.0/1,0.0.0.0/1,128.0.0.0/1", "0.0.0.0/0"},
        {"0.0.0.0/0,0.0.0.0/1,128.0.0.0/1", "0.0.0.0/0"},
        {"10.0.0.0/8,10.0.0.0/8", "10.0.0.0/8"},
        {"10.1.2.3", "10.1.2.3/32"},
        {"10.0.0.0/33", "rejected"},
        {"10.0.0/8", "rejected"},
        {"10.0.0.0/08", "rejected"},
        {"10.0.0.0/8/8", "rejected"},
        {"10.0.0.0/8,", "rejected"},
        {"::/0", "rejected"},
    };
    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_autofree char *got = cidrs(cases[i].in);
        if (strcmp(got, cases[i].out) != 0)
            g_error("cidr \"%s\": got %s, want %s", cases[i].in, got, cases[i].out);
    }
}

static PnvList *extra_list(void)
{
    g_autoptr(PnvList) one = pnv_list_parse("# test\nup_mbps\ntls\ntls.fragment\nserver_ports\n", "test", NULL);
    PnvList *all = pnv_list_new();

    pnv_list_merge(all, one, "extra/");
    return all;
}

static void test_extra(void)
{
    g_autoptr(PnvList) allowed = extra_list();
    g_autofree char *open = g_strnfill(9, '['), *close = g_strnfill(9, ']'), *a8200 = g_strnfill(8200, 'a');
    g_autofree char *deep = g_strconcat(open, close, NULL);
    /* The limit itself, 8 levels, passes the depth check (a counting bug made it about half until 8.19). */
    g_autofree char *limit = g_strconcat(open + 1, close + 1, NULL);
    g_autofree char *big = g_strdup_printf("{\"up_mbps\":\"%s\"}", a8200);
    const struct {
        const char *json;
        PnvCode code;
        const char *detail;
    } cases[] = {
        {"{\"up_mbps\":10}", PNV_OK},
        {"{}", PNV_OK},
        {"{\"tls\":{\"fragment\":true}}", PNV_OK},
        {"{\"server_ports\":[\"5000:6000\"]}", PNV_OK},
        {"{\"detour\":\"direct\"}", PNV_E_EXTRA_FORBIDDEN, "detour"},
        {"{\"tls\":{\"certificate_path\":\"/etc/shadow\"}}", PNV_E_EXTRA_FORBIDDEN, "tls.certificate_path"},
        {"{\"tls\":{\"path\":\"/etc/shadow\"}}", PNV_E_EXTRA_FORBIDDEN, "tls.path"},
        {"{\"tls\":{\"ech\":{}}}", PNV_E_EXTRA_NOT_ALLOWED, "tls.ech"},
        {"{\"foo\":1}", PNV_E_EXTRA_NOT_ALLOWED, "foo"},
        {"{\"up_mbps\":null}", PNV_E_EXTRA_BAD_VALUE, "up_mbps"},
        {"{\"server_ports\":[{\"detour\":1}]}", PNV_E_EXTRA_BAD_VALUE, "server_ports"},
        {"{\"tls\":{\"fragment\":\"a\\u000ab\"}}", PNV_E_EXTRA_BAD_VALUE, "tls.fragment"},
        {"{\"up_mbps\":1,\n\"tls\":{}}", PNV_E_CONTROL_CHAR},
        {"[1]", PNV_E_JSON_NOT_OBJECT},
        {"\"x\"", PNV_E_JSON_NOT_OBJECT},
        {"{", PNV_E_BAD_JSON},
        {"{\"up_mbps\":1,}", PNV_E_BAD_JSON},
        {deep, PNV_E_JSON_TOO_DEEP},
        {limit, PNV_E_JSON_NOT_OBJECT},
        {big, PNV_E_TOO_LONG},
    };
    g_auto(PnvProblem) none = {0};

    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_auto(PnvProblem) p = {0};
        g_autoptr(JsonObject) out = NULL;
        gboolean ok = pnv_parse_extra("extra", cases[i].json, allowed, "extra/", &out, &p);
        Case c = {cases[i].json, cases[i].code, ANY};

        expect("extra", cases[i].json, ok, &p, &c);
        if (cases[i].detail)
            g_assert_cmpstr(p.detail, ==, cases[i].detail);
        g_assert_true(ok == (out != NULL));
    }
    g_assert_false(pnv_parse_extra("extra", "{}", NULL, "extra/", NULL, &none));
    g_assert_cmpint(none.code, ==, PNV_E_EXTRA_NOT_ALLOWED);
}

static void test_list_file(void)
{
    g_auto(PnvProblem) p = {0};
    g_autoptr(PnvList) list = pnv_list_parse("# c\n\n  chrome  \nfirefox\nchrome\n", "fp", &p);
    g_autoptr(PnvList) bad = pnv_list_parse("ok\n\nnot/ok\n", "fp", &p);

    g_assert_nonnull(list);
    g_assert_cmpuint(list->entries->len, ==, 2);
    g_assert_cmpstr(list->entries->pdata[0], ==, "chrome");
    g_assert_true(pnv_list_contains(list, "firefox"));
    g_assert_false(pnv_list_contains(list, "# c"));
    g_assert_null(bad);
    g_assert_cmpint(p.code, ==, PNV_E_LIST_ENTRY);
    g_assert_cmpint(p.position, ==, 3);
    g_assert_null(pnv_list_load("/nonexistent/list", &p));
    g_assert_cmpint(p.code, ==, PNV_E_LIST_FILE);
}

/* "key=value" pairs; a value may hold anything but NUL. */
static GHashTable *table(const char *const *pairs)
{
    GHashTable *t = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    for (; pairs && *pairs; pairs++) {
        const char *eq = strchr(*pairs, '=');
        g_hash_table_insert(t, g_strndup(*pairs, eq - *pairs), g_strdup(eq + 1));
    }
    return t;
}

#define PASSWORD "s3cret\npass"

static PnvProfile *parse(const char *const *data, const char *const *secrets, PnvProblem *p)
{
    g_autoptr(GHashTable) d = table(data), s = table(secrets);
    g_autoptr(PnvList) allowed = extra_list();
    return pnv_profile_parse(PNV_SERVICE_HYSTERIA2, d, s, allowed, p);
}

static void test_profile(void)
{
    static const char *const base[] = {"schema=1", "server=vpn.example.com", "ports=443", NULL};
    static const char *const password[] = {"password=pw", NULL};
    static const struct {
        const char *extra_data, *secret;
        PnvCode code;
        const char *key;
    } cases[] = {
        {NULL, NULL, PNV_OK},
        {"server=vpn.example.com\nInjected=1", NULL, PNV_E_CONTROL_CHAR, "server"},
        {"tls-sni=a.example.com\r\nx", NULL, PNV_E_CONTROL_CHAR, "tls-sni"},
        {"tls-sni=198.51.100.1", NULL, PNV_E_BAD_HOST, "tls-sni"},
        {NULL, "password=" PASSWORD, PNV_E_CONTROL_CHAR, "password"},
        {"unknown=1", NULL, PNV_E_UNKNOWN_KEY, "unknown"},
        {"port=443", NULL, PNV_E_UNKNOWN_KEY, "port"},
        {NULL, "token=x", PNV_E_UNKNOWN_SECRET, "token"},
        {"schema=7", NULL, PNV_E_SCHEMA_TOO_NEW, "schema"},
        {"schema=0", NULL, PNV_E_OUT_OF_RANGE, "schema"},
        {"ports=", NULL, PNV_E_MISSING, "ports"},
        {"server=", NULL, PNV_E_MISSING, "server"},
        {"ports=6000-5000", NULL, PNV_E_BAD_PORT_RANGE, "ports"},
        {"ports=443,,80", NULL, PNV_E_BAD_PORTS, "ports"},
        {NULL, "password=", PNV_E_MISSING, "password"},
        {"obfs=salamander", NULL, PNV_E_MISSING, "obfs-password"},
        {"obfs=salamander", "obfs-password=o", PNV_OK},
        {"obfs=xor", NULL, PNV_E_BAD_ENUM, "obfs"},
        {"password-flags=2", NULL, PNV_OK},
        {"password-flags=8", NULL, PNV_E_BAD_FLAGS, "password-flags"},
        {"server-flags=1", NULL, PNV_E_UNKNOWN_KEY, "server-flags"},
        {"extra={\"detour\":\"direct\"}", NULL, PNV_E_EXTRA_FORBIDDEN, "extra"},
        {"extra={\"tls\":{\"key_path\":\"/root/k\"}}", NULL, PNV_E_EXTRA_FORBIDDEN, "extra"},
        {"extra={\"brutal\":1}", NULL, PNV_E_EXTRA_NOT_ALLOWED, "extra"},
        {"kill-switch=on", NULL, PNV_E_BAD_BOOL, "kill-switch"},
        {"mtu=70000", NULL, PNV_E_OUT_OF_RANGE, "mtu"},
        {"hop-interval=1", NULL, PNV_E_OUT_OF_RANGE, "hop-interval"},
        {"up-mbps=0", NULL, PNV_E_OUT_OF_RANGE, "up-mbps"},
        {"tls-pin-sha256=abcd", NULL, PNV_E_BAD_LENGTH, "tls-pin-sha256"},
        {"dns=1.1.1.1,example.com", NULL, PNV_E_BAD_IP, "dns"},
    };

    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        const char *data[8] = {base[0], base[1], base[2]}, *secrets[4] = {password[0]};
        g_auto(PnvProblem) p = {0};
        g_autoptr(PnvProfile) profile = NULL;
        g_autofree char *text = NULL;

        if (cases[i].extra_data) {
            /* Replaces the base value of the same key. */
            gsize n = strcspn(cases[i].extra_data, "=");
            gsize j = 0;
            while (data[j] && strncmp(data[j], cases[i].extra_data, n + 1) != 0)
                j++;
            data[j] = cases[i].extra_data;
        }
        if (cases[i].secret) {
            gsize n = strcspn(cases[i].secret, "=");
            secrets[strncmp(secrets[0], cases[i].secret, n + 1) == 0 ? 0 : 1] = cases[i].secret;
        }
        profile = parse(data, secrets, &p);
        if (cases[i].code == PNV_OK) {
            if (!profile)
                g_error("profile case %zu rejected: %s", i, pnv_code_name(p.code));
            continue;
        }
        if (profile)
            g_error("profile case %zu accepted, want %s", i, pnv_code_name(cases[i].code));
        if (p.code != cases[i].code || g_strcmp0(p.key, cases[i].key) != 0)
            g_error("profile case %zu: got %s %s, want %s %s", i, pnv_code_name(p.code), p.key,
                    pnv_code_name(cases[i].code), cases[i].key);
        text = pnv_problem_describe(&p);
        g_assert_null(strstr(text, "s3cret"));
        g_assert_null(strchr(text, '\n'));
    }
}

static void test_profile_fields(void)
{
    static const char *const data[] = {
        "server=2001:db8::1", "ports=443,20000-20100", "hop-interval=10", "obfs=salamander",
        "tls-sni=sni.example.com", "tls-alpn=h3", "tls-insecure=yes", "up-mbps=50", "down-mbps=200",
        "dns=203.0.113.1", "kill-switch=yes", "allow-lan=no", "mtu=1400", "extra={\"up_mbps\":5}",
        "password-flags=1", "obfs-password-flags=0", NULL,
    };
    static const char *const secrets[] = {"password=pw", "obfs-password=op", NULL};
    g_auto(PnvProblem) p = {0};
    g_autoptr(PnvProfile) profile = parse(data, secrets, &p);
    const PnvHysteria2 *h;

    g_assert_nonnull(profile);
    h = &profile->hysteria2;
    g_assert_cmpstr(profile->server, ==, "2001:db8::1");
    g_assert_cmpuint(profile->schema, ==, 1);
    g_assert_cmpuint(h->ports->len, ==, 2);
    g_assert_cmpuint(h->hop_interval, ==, 10);
    g_assert_true(h->obfs_salamander);
    g_assert_cmpstr(h->tls_sni, ==, "sni.example.com");
    g_assert_cmpstr(h->tls_alpn->pdata[0], ==, "h3");
    g_assert_true(h->tls_insecure);
    g_assert_cmpuint(h->up_mbps, ==, 50);
    g_assert_cmpuint(h->down_mbps, ==, 200);
    g_assert_cmpstr(h->password, ==, "pw");
    g_assert_cmpstr(h->obfs_password, ==, "op");
    g_assert_cmpstr(profile->dns->pdata[0], ==, "203.0.113.1");
    g_assert_true(profile->kill_switch);
    g_assert_false(profile->allow_lan);
    g_assert_cmpuint(profile->mtu, ==, 1400);
    g_assert_true(json_object_has_member(profile->extra, "up_mbps"));
}

/* Schema 2 (8.5): ipv6 and IPv6 DNS for the proxies; a schema 1 profile parses as in 0.1.0. */
static void test_schema2(void)
{
    static const struct {
        const char *schema, *key, *value;
        PnvCode code;
    } cases[] = {
        {"schema=2", "ipv6=yes", NULL, PNV_OK},
        {"schema=2", "ipv6=no", NULL, PNV_OK},
        {"schema=1", "ipv6=yes", NULL, PNV_E_UNKNOWN_KEY},
        {NULL, "ipv6=no", NULL, PNV_E_UNKNOWN_KEY},
        {"schema=2", "ipv6=on", NULL, PNV_E_BAD_BOOL},
        {"schema=2", "dns=1.1.1.1, 2606:4700:4700::1111", NULL, PNV_OK},
        {"schema=2", "dns=2606:4700:4700::1111", NULL, PNV_E_DNS_NO_IP4},
        {"schema=1", "dns=1.1.1.1, 2606:4700:4700::1111", NULL, PNV_E_BAD_IP},
    };
    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        const char *data[] = {"server=198.51.100.1", "ports=443", cases[i].key, cases[i].schema, NULL};
        static const char *const secrets[] = {"password=pw", NULL};
        g_auto(PnvProblem) p = {0};
        g_autoptr(PnvProfile) profile = parse(data, secrets, &p);

        if (cases[i].code == PNV_OK ? !profile : profile || p.code != cases[i].code)
            g_error("schema2 case %zu (%s): got %s", i, cases[i].key, profile ? "ok" : pnv_code_name(p.code));
    }
    {
        static const char *const data[] = {"schema=2", "server=198.51.100.1", "ports=443", "ipv6=yes",
                                           "dns=2606:4700:4700::1111,1.1.1.1", NULL};
        static const char *const secrets[] = {"password=pw", NULL};
        g_auto(PnvProblem) p = {0};
        g_autoptr(PnvProfile) profile = parse(data, secrets, &p);

        g_assert_nonnull(profile);
        g_assert_cmpuint(profile->schema, ==, 2);
        g_assert_true(profile->ipv6);
        g_assert_cmpuint(profile->dns->len, ==, 1);
        g_assert_cmpstr(profile->dns->pdata[0], ==, "1.1.1.1");
        g_assert_cmpstr(profile->dns6->pdata[0], ==, "2606:4700:4700::1111");
    }
    {
        g_auto(PnvProblem) p = {0};
        g_assert_false(pnv_check_field(PNV_SERVICE_VLESS, "dns", "2001:db8::1", NULL, &p));
        g_assert_cmpint(p.code, ==, PNV_E_DNS_NO_IP4);
        g_assert_true(pnv_check_field(PNV_SERVICE_AMNEZIAWG, "dns", "2001:db8::1", NULL, NULL));
        g_assert_true(pnv_check_field(PNV_SERVICE_VLESS, "ipv6", "yes", NULL, NULL));
        g_assert_false(pnv_check_field(PNV_SERVICE_AMNEZIAWG, "ipv6", "yes", NULL, NULL));
        g_assert_true(pnv_check_field(PNV_SERVICE_HYSTERIA2, "schema", "4", NULL, NULL));
        g_assert_false(pnv_check_field(PNV_SERVICE_HYSTERIA2, "schema", "7", NULL, NULL));
    }
}

static void test_schema_needed(void)
{
    static const struct {
        const char *service;
        const char *pairs[4];
        guint schema;
    } cases[] = {
        {PNV_SERVICE_HYSTERIA2, {"server=198.51.100.1", "ports=443", "dns=1.1.1.1"}, 1},
        {PNV_SERVICE_HYSTERIA2, {"server=2001:db8::1", "ports=443"}, 1},
        {PNV_SERVICE_HYSTERIA2, {"server=198.51.100.1", "ipv6=yes"}, 2},
        {PNV_SERVICE_VLESS, {"server=198.51.100.1", "ipv6=no"}, 2},
        {PNV_SERVICE_VLESS, {"server=198.51.100.1", "dns=1.1.1.1, 2606:4700:4700::1111"}, 2},
        {PNV_SERVICE_AMNEZIAWG, {"address=100.64.0.2/32", "allowed-ips=0.0.0.0/0", "awg-jc=4"}, 1},
        {PNV_SERVICE_AMNEZIAWG, {"address=100.64.0.2/32", "allowed-ips=0.0.0.0/0, ::/0"}, 2},
        {PNV_SERVICE_AMNEZIAWG, {"address=100.64.0.2/32, fd00::2/128", "allowed-ips=0.0.0.0/0"}, 2},
        {"org.example.other", {"server=x"}, PNV_SCHEMA_VERSION},
    };
    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_autoptr(GHashTable) data = table(cases[i].pairs);
        guint got = pnv_profile_schema_needed(cases[i].service, data);
        if (got != cases[i].schema)
            g_error("schema-needed case %zu: got %u, want %u", i, got, cases[i].schema);
    }
}

static void test_defaults_and_fields(void)
{
    static const char *const data[] = {"server=198.51.100.1", "ports=443", NULL};
    static const char *const secrets[] = {"password=pw", NULL};
    g_auto(PnvProblem) p = {0};
    g_autoptr(PnvProfile) profile = parse(data, secrets, &p);

    g_assert_nonnull(profile);
    g_assert_cmpuint(profile->schema, ==, 1);
    g_assert_false(profile->kill_switch);
    g_assert_true(profile->allow_lan);
    g_assert_null(profile->dns);
    g_assert_cmpuint(profile->mtu, ==, 0);
    g_assert_cmpuint(profile->hysteria2.hop_interval, ==, 30);
    g_assert_null(profile->hysteria2.tls_sni);

    g_assert_true(pnv_check_field(PNV_SERVICE_HYSTERIA2, "ports", "443,5000-6000", NULL, &p));
    g_assert_false(pnv_check_field(PNV_SERVICE_HYSTERIA2, "ports", "6000-5000", NULL, &p));
    g_assert_cmpint(p.code, ==, PNV_E_BAD_PORT_RANGE);
    g_assert_true(pnv_check_field(PNV_SERVICE_HYSTERIA2, "tls-sni", "", NULL, &p));
    g_assert_false(pnv_check_field(PNV_SERVICE_HYSTERIA2, "server", "", NULL, &p));
    g_assert_cmpint(p.code, ==, PNV_E_MISSING);
    g_assert_false(pnv_check_field(PNV_SERVICE_HYSTERIA2, "nope", "1", NULL, &p));
    g_assert_cmpint(p.code, ==, PNV_E_UNKNOWN_KEY);
    g_assert_false(pnv_check_field("org.example.other", "server", "x", NULL, &p));
    g_assert_cmpint(p.code, ==, PNV_E_UNKNOWN_SERVICE);
    g_assert_null(pnv_profile_parse("org.example.other", NULL, NULL, NULL, &p));
}

static void test_describe(void)
{
    g_auto(PnvProblem) p = {PNV_E_UNKNOWN_KEY, g_strdup("evil\nkey"), NULL, -1, 0, 0};
    g_autofree char *text = pnv_problem_describe(&p);
    g_auto(PnvProblem) q = {PNV_E_OUT_OF_RANGE, g_strdup("mtu"), NULL, -1, 1280, 9000};
    g_autofree char *range = pnv_problem_describe(&q);

    g_assert_cmpstr(text, ==, "unknown key evil\\nkey");
    g_assert_cmpstr(range, ==, "mtu is outside 1280-9000");
    for (int c = PNV_OK; c <= PNV_E_LIST_ENTRY; c++)
        g_assert_cmpstr(pnv_code_name(c), !=, "unknown-code");
    for (int c = PNV_CODES_VALIDATOR2_FIRST; c <= PNV_CODES_VALIDATOR2_LAST; c++)
        g_assert_cmpstr(pnv_code_name(c), !=, "unknown-code");
    for (int c = PNV_CODES_VALIDATOR3_FIRST; c <= PNV_CODES_VALIDATOR3_LAST; c++)
        g_assert_cmpstr(pnv_code_name(c), !=, "unknown-code");
}

/* The routing keys (schema 3, 9.12). */
static void routing_fails(const char *key, const char *value, PnvCode code)
{
    const char *data[] = {"server=198.51.100.1", "ports=443", "schema=3", NULL, NULL};
    g_autofree char *pair = g_strdup_printf("%s=%s", key, value);
    g_auto(PnvProblem) p = {0};
    g_autoptr(PnvProfile) profile = NULL;

    data[3] = pair;
    profile = parse(data, (const char *const[]){"password=x", NULL}, &p);
    if (profile || p.code != code)
        g_error("%s=%.40s: got %s, want %s", key, value, profile ? "accepted" : pnv_code_name(p.code), pnv_code_name(code));
}

static void test_routing(void)
{
    const char *data[] = {"server=198.51.100.1", "ports=443", "schema=3", "routing=except-ru",
                          "direct-domains=ya.ru, xn--e1ajeds9e.xn--p1ai,ya.ru", "proxied-domains=pages.example",
                          "direct-subnets=5.255.255.0/24, 2a02:6b8::/32", "proxied-subnets=203.0.113.0/24",
                          "routing-lists=Банки, work", NULL};
    g_auto(PnvProblem) p = {0};
    g_autoptr(PnvProfile) profile = parse(data, (const char *const[]){"password=x", NULL}, &p);
    g_autoptr(GString) many = g_string_new(NULL);
    g_autoptr(GHashTable) awg = g_hash_table_new(g_str_hash, g_str_equal);

    if (!profile)
        g_error("%s", pnv_problem_describe(&p));
    g_assert_cmpstr(profile->routing, ==, "except-ru");
    g_assert_cmpuint(profile->direct_domains->len, ==, 2);
    g_assert_cmpuint(profile->direct4->len, ==, 1);
    g_assert_cmpuint(profile->direct6->len, ==, 1);
    g_assert_cmpuint(profile->proxied4->len, ==, 1);
    g_assert_cmpuint(profile->routing_lists->len, ==, 2);
    routing_fails("routing", "all", PNV_E_BAD_ENUM);
    routing_fails("direct-domains", "ru", PNV_E_BAD_DOMAIN);
    routing_fails("direct-domains", "co.uk", PNV_E_PUBLIC_SUFFIX);
    routing_fails("proxied-domains", "pages.dev", PNV_E_PUBLIC_SUFFIX);
    routing_fails("direct-domains", "Ya.ru", PNV_E_BAD_DOMAIN);
    routing_fails("direct-domains", "яндекс.рф", PNV_E_BAD_DOMAIN);
    routing_fails("direct-domains", "regexp:.*", PNV_E_BAD_DOMAIN);
    routing_fails("direct-domains", "geosite:category-ru", PNV_E_BAD_DOMAIN);
    routing_fails("direct-domains", "*.ya.ru", PNV_E_BAD_DOMAIN);
    routing_fails("direct-subnets", "0.0.0.0/0", PNV_E_WHOLE_FAMILY);
    routing_fails("direct-subnets", "0.0.0.0/1, 128.0.0.0/1", PNV_E_WHOLE_FAMILY);
    routing_fails("proxied-subnets", "::/0", PNV_E_WHOLE_FAMILY);
    routing_fails("direct-subnets", "ext:geoip.dat:ru", PNV_E_BAD_CIDR);
    routing_fails("routing-lists", "a\nb", PNV_E_CONTROL_CHAR);
    for (int i = 0; i < 2001; i++)
        g_string_append_printf(many, "%sd%d.example", i ? "," : "", i);
    routing_fails("direct-domains", many->str, PNV_E_TOO_MANY);
    /* Schema 2 has none of them; AmneziaWG routes by address only. */
    {
        const char *old[] = {"server=198.51.100.1", "ports=443", "schema=2", "routing=blocked", NULL};
        g_auto(PnvProblem) q = {0};
        g_autoptr(PnvProfile) none = parse(old, (const char *const[]){"password=x", NULL}, &q);
        g_assert_null(none);
        g_assert_cmpint(q.code, ==, PNV_E_UNKNOWN_KEY);
    }
    g_hash_table_insert(awg, "direct-subnets", "5.255.255.0/24");
    g_assert_cmpuint(pnv_profile_schema_needed(PNV_SERVICE_AMNEZIAWG, awg), ==, 3);
    /* AmneziaWG routes by name from schema 4 (10.15), by its resolver's answers. */
    g_hash_table_insert(awg, "direct-domains", "ya.ru");
    g_assert_cmpuint(pnv_profile_schema_needed(PNV_SERVICE_AMNEZIAWG, awg), ==, 4);
    g_assert_true(pnv_check_field(PNV_SERVICE_AMNEZIAWG, "direct-domains", "ya.ru", NULL, NULL));
    {
        g_auto(PnvProblem) q = {0};
        g_assert_false(pnv_check_field(PNV_SERVICE_AMNEZIAWG, "proxied-domains", "co.uk", NULL, &q));
        g_assert_cmpint(q.code, ==, PNV_E_PUBLIC_SUFFIX);
    }
    g_assert_true(pnv_check_field(PNV_SERVICE_HYSTERIA2, "direct-domains", "ya.ru", NULL, NULL));
    /* Applications (10.19): desktop ids, schema 4, any protocol. */
    g_assert_true(pnv_check_field(PNV_SERVICE_AMNEZIAWG, "direct-apps", "org.mozilla.firefox, firefox-esr", NULL, NULL));
    for (const char *const *bad = (const char *const[]){"-x", ".x", "a b", "a/b", "fire\\x2dfox", NULL}; *bad; bad++) {
        g_auto(PnvProblem) q = {0};
        g_assert_false(pnv_check_field(PNV_SERVICE_HYSTERIA2, "direct-apps", *bad, NULL, &q));
        g_assert_cmpint(q.code, ==, PNV_E_BAD_APP);
    }
    g_hash_table_remove(awg, "direct-domains");
    g_hash_table_insert(awg, "direct-apps", "org.kde.dolphin");
    g_assert_cmpuint(pnv_profile_schema_needed(PNV_SERVICE_AMNEZIAWG, awg), ==, 4);
    /* Applications forced through the tunnel (11.9): schema 5, never one that also goes directly. */
    g_hash_table_insert(awg, "proxied-apps", "org.mozilla.firefox");
    g_assert_cmpuint(pnv_profile_schema_needed(PNV_SERVICE_AMNEZIAWG, awg), ==, 5);
    /* A Flatpak entry, direct or forced: schema 6 (12.12). */
    g_hash_table_insert(awg, "proxied-apps", "flatpak:im.riot.Riot");
    g_assert_cmpuint(pnv_profile_schema_needed(PNV_SERVICE_AMNEZIAWG, awg), ==, 6);
    g_hash_table_insert(awg, "proxied-apps", "org.mozilla.firefox");
    g_hash_table_insert(awg, "direct-apps", "org.kde.dolphin, flatpak:org.chromium.Chromium");
    g_assert_cmpuint(pnv_profile_schema_needed(PNV_SERVICE_AMNEZIAWG, awg), ==, 6);
    g_hash_table_remove(awg, "direct-apps");
    /* A forced entry only 0.6.0 follows (by the move or a new alias): schema 6 (12.10). */
    g_hash_table_insert(awg, "proxied-apps", "org.mozilla.firefox, opera");
    g_assert_cmpuint(pnv_profile_schema_needed(PNV_SERVICE_AMNEZIAWG, awg), ==, 6);
    g_hash_table_insert(awg, "proxied-apps", "signal-desktop");
    g_assert_cmpuint(pnv_profile_schema_needed(PNV_SERVICE_AMNEZIAWG, awg), ==, 6);
    g_hash_table_insert(awg, "proxied-apps", "google-chrome");
    g_assert_cmpuint(pnv_profile_schema_needed(PNV_SERVICE_AMNEZIAWG, awg), ==, 5);
    g_hash_table_insert(awg, "proxied-apps", "org.mozilla.firefox");
    {
        const char *data[] = {"server=198.51.100.1", "ports=443", "schema=5", "direct-apps=org.kde.dolphin",
                              "proxied-apps=org.mozilla.firefox", NULL};
        const char *const secrets[] = {"password=x", NULL};
        g_auto(PnvProblem) q1 = {0}, q2 = {0}, q3 = {0};
        g_autoptr(PnvProfile) ok = parse(data, secrets, &q1);
        g_assert_nonnull(ok);
        g_assert_cmpstr(ok->proxied_apps->pdata[0], ==, "org.mozilla.firefox");
        data[3] = "direct-apps=org.kde.dolphin, org.mozilla.firefox";
        g_autoptr(PnvProfile) both = parse(data, secrets, &q2);
        g_assert_null(both);
        g_assert_cmpint(q2.code, ==, PNV_E_APP_BOTH);
        g_assert_cmpstr(q2.detail, ==, "org.mozilla.firefox");
        /* After the aliases (11.18): Chromium's own scope id is Chromium. */
        {
            g_auto(PnvProblem) q4 = {0};
            data[3] = "direct-apps=org.chromium.Chromium";
            data[4] = "proxied-apps=chromium";
            g_autoptr(PnvProfile) alias = parse(data, secrets, &q4);
            g_assert_null(alias);
            g_assert_cmpint(q4.code, ==, PNV_E_APP_BOTH);
            data[4] = "proxied-apps=org.mozilla.firefox";
        }
        /* An alias new in 0.6.0 refuses at schema 6 only: an older profile still connects (12.11). */
        {
            g_auto(PnvProblem) q5 = {0}, q6 = {0};
            data[3] = "direct-apps=org.chromium.Chromium";
            data[4] = "proxied-apps=opera";
            g_autoptr(PnvProfile) old5 = parse(data, secrets, &q5);
            g_assert_nonnull(old5);
            data[2] = "schema=6";
            g_autoptr(PnvProfile) new6 = parse(data, secrets, &q6);
            g_assert_null(new6);
            g_assert_cmpint(q6.code, ==, PNV_E_APP_BOTH);
            data[2] = "schema=5";
            data[4] = "proxied-apps=org.mozilla.firefox";
        }
        /* A Flatpak entry from schema 6 only (12.12). */
        {
            g_auto(PnvProblem) q7 = {0}, q8 = {0};
            data[3] = "direct-apps=org.kde.dolphin, flatpak:org.chromium.Chromium";
            g_autoptr(PnvProfile) at5 = parse(data, secrets, &q7);
            g_assert_null(at5);
            g_assert_cmpint(q7.code, ==, PNV_E_BAD_APP);
            g_assert_cmpint(q7.position, ==, 1);
            data[2] = "schema=6";
            g_autoptr(PnvProfile) at6 = parse(data, secrets, &q8);
            g_assert_nonnull(at6);
            g_assert_cmpstr(at6->direct_apps->pdata[1], ==, "flatpak:org.chromium.Chromium");
        }
        /* Flatpak's grammar: three elements or more, none starting with a digit, '-' in the last one only. */
        g_assert_true(pnv_flatpak_id_valid("org.chromium.Chromium"));
        g_assert_true(pnv_flatpak_id_valid("org.foo.my-app"));
        g_assert_true(pnv_flatpak_id_valid("org._1x.App2"));
        for (const char *const *bad = (const char *const[]){"org.x", "org.my-foo.app", "org.foo.1app", "org..x.y",
                                                             ".org.x.y", "org.x.y.", "org.x.y z", "", "org.x.y/z",
                                                             NULL};
             *bad; bad++)
            g_assert_false(pnv_flatpak_id_valid(*bad));
        data[2] = "schema=4";
        data[3] = "direct-apps=org.kde.dolphin";
        g_autoptr(PnvProfile) old = parse(data, secrets, &q3);
        g_assert_null(old);
    }
}

/* Trojan (9.16a): a transport's keys only with it; Reality with its key and the cover name. */
static void test_trojan(void)
{
    static const struct {
        const char *const data[5];
        PnvCode code; /* 0: accepted */
    } cases[] = {
        {{"server=h.example", "transport=ws", "ws-path=/t", "ws-host=cdn.example", NULL}, 0},
        {{"server=h.example", "transport=grpc", "grpc-service=tun", NULL}, 0},
        {{"server=h.example", "tls-sni=www.example.com", "reality-pbk=6lgzU9D_m5zHBBWGxPuMXCYjkmwrlbWLh4LyUOoOdXA", NULL}, 0},
        {{"server=h.example", "ws-path=/t", NULL}, PNV_E_NOT_FOR_TRANSPORT},
        {{"server=h.example", "transport=ws", "grpc-service=tun", NULL}, PNV_E_NOT_FOR_TRANSPORT},
        {{"server=h.example", "reality-pbk=6lgzU9D_m5zHBBWGxPuMXCYjkmwrlbWLh4LyUOoOdXA", NULL}, PNV_E_MISSING},
        {{"server=h.example", "reality-sid=ab", NULL}, PNV_E_MISSING},
        {{"server=h.example", "transport=grpc", "grpc-service=/tun", NULL}, PNV_E_BAD_GRPC_SERVICE},
        {{"server=h.example", "transport=h2", NULL}, PNV_E_BAD_ENUM},
    };
    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_autoptr(GHashTable) d = table(cases[i].data), s = table((const char *const[]){"password=pw", NULL});
        g_auto(PnvProblem) p = {0};
        g_autoptr(PnvProfile) profile = NULL;
        g_hash_table_insert(d, g_strdup("schema"), g_strdup("3"));
        profile = pnv_profile_parse(PNV_SERVICE_TROJAN, d, s, NULL, &p);
        if (cases[i].code ? profile != NULL || p.code != cases[i].code : profile == NULL)
            g_error("case %zu: got %s", i, profile ? "accepted" : pnv_code_name(p.code));
    }
    /* A schema 3 service: its profiles are schema 3 whatever they say. */
    {
        g_autoptr(GHashTable) d = table((const char *const[]){"server=h.example", NULL});
        g_assert_cmpuint(pnv_profile_schema_needed(PNV_SERVICE_TROJAN, d), ==, 3);
    }
}

/* The .name files declare supports-safe-private-file-access (9.21): NM then lets users own profiles, trusting that
 * the plugin never opens, as root, a file a profile names. A key that could name one needs that promise reviewed. */
static void test_no_paths(void)
{
    /* URL paths of the server's HTTP, never opened as files. */
    static const char *const url_paths[] = {"ws-path", "xhttp-path", "httpupgrade-path", NULL};
    static const char *const file_words[] = {"file", "path", "dir", "directory", "cert", "certificate", "ca",
                                             "socket", "log", "script", NULL};
    static const char *const services[] = {PNV_SERVICE_HYSTERIA2, PNV_SERVICE_AMNEZIAWG, PNV_SERVICE_VLESS,
                                           PNV_SERVICE_TUIC,      PNV_SERVICE_ANYTLS,    PNV_SERVICE_SHADOWTLS,
                                           PNV_SERVICE_TROJAN,    PNV_SERVICE_SHADOWSOCKS};

    for (gsize i = 0; i < G_N_ELEMENTS(services); i++) {
        g_auto(GStrv) keys = pnv_service_keys(services[i]);
        g_assert_nonnull(keys);
        g_assert_true(g_strv_length(keys) > 5);
        for (char **k = keys; *k; k++) {
            g_auto(GStrv) words = g_strsplit(*k, "-", -1);
            if (g_strv_contains(url_paths, *k))
                continue;
            for (char **w = words; *w; w++)
                if (g_strv_contains(file_words, *w))
                    g_error("%s: the key %s may name a file", services[i], *k);
        }
    }
    g_assert_null(pnv_service_keys("org.example.other"));
}

static PnvUserListsError user_lists_error(const char *text, guint *list)
{
    g_auto(PnvUserListsVerdict) verdict = {0};
    g_autoptr(GPtrArray) lists = pnv_user_lists_parse(text, strlen(text), &verdict);

    g_assert(!lists == (verdict.error != PNV_USER_LISTS_OK));
    if (list)
        *list = verdict.list;
    return verdict.error;
}

static void test_user_lists(void)
{
    const char *good = "{\"version\": 1, \"lists\": [{\"name\": \"Банки\", \"purpose\": \"direct\", \"domains\": "
                       "[\"bank.example\"], \"subnets\": [\"192.0.2.0/24\", \"2001:db8::/32\"]}, {\"name\": \"work\", "
                       "\"purpose\": \"proxied\", \"domains\": [\"corp.example\"]}]}";
    g_auto(PnvUserListsVerdict) verdict = {0};
    g_autoptr(GPtrArray) lists = pnv_user_lists_parse(good, strlen(good), &verdict);
    g_autoptr(GString) deep = g_string_new("{\"version\": 1, \"lists\": [{\"name\": \"a\", \"purpose\": \"direct\", "
                                           "\"domains\": [[]]}]}");
    g_autoptr(GString) large = g_string_new("{\"version\": 1, \"lists\": []}");
    const char *whole = "{\"version\": 1, \"lists\": [{\"name\": \"a\", \"purpose\": \"direct\", \"subnets\": "
                        "[\"0.0.0.0/0\"]}]}";
    const char *const wide[] = {"0.0.0.0/1", "128.0.0.0/2", "128.0.0.0/3", "bad", "2001:db8::/32", NULL};
    gdouble cover;
    guint prefix4, prefix6, list;

    g_assert_nonnull(lists);
    g_assert_cmpuint(lists->len, ==, 2);
    g_assert_cmpstr(((PnvUserList *)lists->pdata[0])->name, ==, "Банки");
    g_assert_true(((PnvUserList *)lists->pdata[0])->direct);
    g_assert_cmpstr(((PnvUserList *)lists->pdata[0])->subnets[1], ==, "2001:db8::/32");
    g_assert_false(((PnvUserList *)lists->pdata[1])->direct);
    g_assert_cmpuint(g_strv_length(((PnvUserList *)lists->pdata[1])->subnets), ==, 0);

    g_assert_cmpint(user_lists_error(deep->str, NULL), ==, PNV_USER_LISTS_TOO_DEEP);
    while (large->len <= PNV_USER_LISTS_MAX_SIZE)
        g_string_append(large, "                ");
    g_assert_cmpint(user_lists_error(large->str, NULL), ==, PNV_USER_LISTS_TOO_LARGE);
    g_assert_cmpint(user_lists_error("{\"version\": 1, \"lists\": [", NULL), ==, PNV_USER_LISTS_NOT_JSON);
    g_assert_cmpint(user_lists_error("{\"version\": \"1\", \"lists\": []}", NULL), ==, PNV_USER_LISTS_NOT_LISTS);
    g_assert_cmpint(user_lists_error("{\"version\": 1, \"lists\": [], \"more\": 1}", NULL), ==,
                    PNV_USER_LISTS_NOT_LISTS);
    g_assert_cmpint(user_lists_error("{\"version\": 5, \"lists\": []}", NULL), ==, PNV_USER_LISTS_NEWER);
    /* Version 4 (12.12): a Flatpak entry, by Flatpak's grammar. */
    g_assert_cmpint(user_lists_error("{\"version\": 4, \"lists\": [{\"name\": \"a\", \"purpose\": \"proxied\", "
                                     "\"apps\": [\"flatpak:im.riot.Riot\"]}]}", NULL),
                    ==, PNV_USER_LISTS_OK);
    g_assert_cmpint(user_lists_error("{\"version\": 3, \"lists\": [{\"name\": \"a\", \"purpose\": \"proxied\", "
                                     "\"apps\": [\"flatpak:im.riot.Riot\"]}]}", NULL),
                    ==, PNV_USER_LISTS_NOT_LISTS);
    g_assert_cmpint(user_lists_error("{\"version\": 4, \"lists\": [{\"name\": \"a\", \"purpose\": \"direct\", "
                                     "\"apps\": [\"flatpak:riot\"]}]}", NULL),
                    ==, PNV_USER_LISTS_BAD_ENTRY);
    /* Version 3 (11.14): applications in a proxied list too, never one that another list sends the other way. */
    g_assert_cmpint(user_lists_error("{\"version\": 3, \"lists\": [{\"name\": \"a\", \"purpose\": \"proxied\", "
                                     "\"apps\": [\"org.telegram.desktop\"]}]}", NULL),
                    ==, PNV_USER_LISTS_OK);
    g_assert_cmpint(user_lists_error("{\"version\": 3, \"lists\": [{\"name\": \"a\", \"purpose\": \"direct\", "
                                     "\"apps\": [\"org.telegram.desktop\"]}, {\"name\": \"b\", \"purpose\": "
                                     "\"proxied\", \"apps\": [\"org.telegram.desktop\"]}]}", NULL),
                    ==, PNV_USER_LISTS_APP_BOTH);
    g_assert_cmpint(user_lists_error("{\"version\": 3, \"lists\": [{\"name\": \"a\", \"purpose\": \"direct\", "
                                     "\"apps\": [\"org.chromium.Chromium\"]}, {\"name\": \"b\", \"purpose\": "
                                     "\"proxied\", \"apps\": [\"chromium\"]}]}", NULL),
                    ==, PNV_USER_LISTS_APP_BOTH);
    /* Applications (10.21): from version 2, in a direct list, desktop ids. */
    g_assert_cmpint(user_lists_error("{\"version\": 2, \"lists\": [{\"name\": \"a\", \"purpose\": \"direct\", "
                                     "\"apps\": [\"org.kde.dolphin\", \"firefox-esr\"]}]}", NULL),
                    ==, PNV_USER_LISTS_OK);
    g_assert_cmpint(user_lists_error("{\"version\": 1, \"lists\": [{\"name\": \"a\", \"purpose\": \"direct\", "
                                     "\"apps\": [\"org.kde.dolphin\"]}]}", NULL),
                    ==, PNV_USER_LISTS_NOT_LISTS);
    g_assert_cmpint(user_lists_error("{\"version\": 2, \"lists\": [{\"name\": \"a\", \"purpose\": \"proxied\", "
                                     "\"apps\": [\"org.kde.dolphin\"]}]}", NULL),
                    ==, PNV_USER_LISTS_NOT_LISTS);
    g_assert_cmpint(user_lists_error("{\"version\": 2, \"lists\": [{\"name\": \"a\", \"purpose\": \"direct\", "
                                     "\"apps\": [\"../bin\"]}]}", NULL),
                    ==, PNV_USER_LISTS_BAD_ENTRY);
    g_assert_cmpint(user_lists_error("{\"version\": 1, \"lists\": [{\"name\": \"a\", \"purpose\": \"both\"}]}", NULL),
                    ==, PNV_USER_LISTS_NOT_LISTS);
    g_assert_cmpint(user_lists_error("{\"version\": 1, \"lists\": [{\"name\": \"a\", \"purpose\": \"direct\", "
                                     "\"domains\": [\"a.example, b.example\"]}]}", NULL),
                    ==, PNV_USER_LISTS_NOT_LISTS);
    g_assert_cmpint(user_lists_error("{\"version\": 1, \"lists\": [{\"name\": \"a,b\", \"purpose\": \"direct\"}]}",
                                     NULL),
                    ==, PNV_USER_LISTS_BAD_NAME);
    g_assert_cmpint(user_lists_error("{\"version\": 1, \"lists\": [{\"name\": \"a\", \"purpose\": \"direct\"}, "
                                     "{\"name\": \"a\", \"purpose\": \"proxied\"}]}", &list),
                    ==, PNV_USER_LISTS_SAME_NAME);
    g_assert_cmpuint(list, ==, 1);
    /* A public suffix is refused in either purpose, as the dialog refuses it. */
    g_assert_cmpint(user_lists_error("{\"version\": 1, \"lists\": [{\"name\": \"a\", \"purpose\": \"proxied\", "
                                     "\"domains\": [\"co.uk\"]}]}", NULL),
                    ==, PNV_USER_LISTS_BAD_ENTRY);
    g_clear_pointer(&lists, g_ptr_array_unref);
    pnv_user_lists_verdict_clear(&verdict);
    lists = pnv_user_lists_parse(whole, strlen(whole), &verdict);
    g_assert_null(lists);
    g_assert_cmpint(verdict.problem.code, ==, PNV_E_WHOLE_FAMILY);

    pnv_user_lists_reach(wide, &cover, &prefix4, &prefix6);
    g_assert_cmpfloat(cover, ==, 0.75);
    g_assert_cmpuint(prefix4, ==, 1);
    g_assert_cmpuint(prefix6, ==, 32);
    pnv_user_lists_reach(NULL, &cover, &prefix4, &prefix6);
    g_assert_cmpfloat(cover, ==, 0);
    g_assert_cmpuint(prefix4, ==, 33);
    g_assert_cmpuint(prefix6, ==, 129);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/profile/string", test_string);
    g_test_add_func("/profile/trojan", test_trojan);
    g_test_add_func("/profile/host", test_host);
    g_test_add_func("/profile/port", test_port);
    g_test_add_func("/profile/ports", test_ports);
    g_test_add_func("/profile/numbers", test_numbers);
    g_test_add_func("/profile/encodings", test_encodings);
    g_test_add_func("/profile/lists", test_lists);
    g_test_add_func("/profile/ip-list", test_ip_list);
    g_test_add_func("/profile/cidr", test_cidr);
    g_test_add_func("/profile/cidr6", test_cidr6);
    g_test_add_func("/profile/extra", test_extra);
    g_test_add_func("/profile/list-file", test_list_file);
    g_test_add_func("/profile/profile", test_profile);
    g_test_add_func("/profile/fields", test_profile_fields);
    g_test_add_func("/profile/defaults", test_defaults_and_fields);
    g_test_add_func("/profile/schema2", test_schema2);
    g_test_add_func("/profile/schema-needed", test_schema_needed);
    g_test_add_func("/profile/describe", test_describe);
    g_test_add_func("/profile/routing", test_routing);
    g_test_add_func("/profile/no-paths", test_no_paths);
    g_test_add_func("/profile/user-lists", test_user_lists);
    return g_test_run();
}
