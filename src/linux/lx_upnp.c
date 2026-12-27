/*
 * Asking the router to pass a port on (UPnP IGD), as Windows does it for the
 * other build: find it on the network, read what it offers, ask. Only the
 * player's own router is spoken to, and only when the player ticked it.
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

static char g_host[64], g_port[8], g_path[300], g_service[100];

/* One request, its whole answer (at most 256 KB); NULL if there was none. */
static char* http(const char* host, const char* port, const char* head, const char* body, int* status) {
    struct addrinfo want = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM, .ai_flags = AI_NUMERICHOST }, *a = NULL;
    struct timeval t = { 4, 0 };
    char* r = NULL;
    size_t n = 0;
    if (getaddrinfo(host, port, &want, &a)) return NULL;
    int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t);
    if (s >= 0 && !connect(s, a->ai_addr, a->ai_addrlen) && send(s, head, strlen(head), MSG_NOSIGNAL) > 0 && (!*body || send(s, body, strlen(body), MSG_NOSIGNAL) > 0)) {
        ssize_t k;
        r = (char*)malloc(262145);
        while (r && n < 262144 && (k = recv(s, r + n, 262144 - n, 0)) > 0) {
            n += (size_t)k; r[n] = 0;
            char *e = strstr(r, "\r\n\r\n"), *l = strcasestr(r, "content-length:");     /* some keep the line open */
            if (e && l && l < e && n >= (size_t)(e + 4 - r) + strtoul(l + 15, NULL, 10)) break;
        }
        if (r) r[n] = 0;
    }
    if (s >= 0) close(s);
    freeaddrinfo(a);
    if (r && (!n || sscanf(r, "HTTP/%*s %d", status) != 1)) { free(r); r = NULL; }
    return r;
}
static int between(const char* s, const char* end, const char* a, const char* b, char* out, size_t n) {
    const char *p = strstr(s, a), *q = p ? strstr(p + strlen(a), b) : NULL;
    if (!q || (end && q > end) || (size_t)(q - p - strlen(a)) >= n) return 0;
    p += strlen(a);
    memcpy(out, p, (size_t)(q - p)); out[q - p] = 0;
    return 1;
}
static int split(const char* url, char* host, size_t nh, char* port, size_t np, char* path, size_t npa) {
    if (strncasecmp(url, "http://", 7)) return 0;
    url += 7;
    size_t h = strcspn(url, ":/");
    if (!h || h >= nh) return 0;
    memcpy(host, url, h); host[h] = 0; url += h;
    snprintf(port, np, "80");
    if (*url == ':') { size_t p = strspn(++url, "0123456789"); if (!p || p >= np) return 0; memcpy(port, url, p); port[p] = 0; url += p; }
    snprintf(path, npa, "%s", *url == '/' ? url : "/");
    return 1;
}
static int offers(const char* url) {      /* its description, and where to ask for ports */
    static const char* const k[] = { "urn:schemas-upnp-org:service:WANIPConnection:1", "urn:schemas-upnp-org:service:WANIPConnection:2", "urn:schemas-upnp-org:service:WANPPPConnection:1" };
    char host[64], port[8], path[300], head[600], tag[140], ctl[300], h2[64], p2[8];
    int st = 0, ok = 0;
    if (!split(url, host, sizeof host, port, sizeof port, path, sizeof path)) return 0;
    snprintf(head, sizeof head, "GET %s HTTP/1.1\r\nHost: %s:%s\r\nConnection: close\r\n\r\n", path, host, port);
    char* r = http(host, port, head, "", &st);
    for (int i = 0; r && st == 200 && i < 3 && !ok; i++) {
        snprintf(tag, sizeof tag, "<serviceType>%s</serviceType>", k[i]);
        char *s = strstr(r, tag), *e = s ? strstr(s, "</service>") : NULL;
        if (!s || !between(s, e, "<controlURL>", "</controlURL>", ctl, sizeof ctl)) continue;
        strcpy(g_service, k[i]);
        if (!strncasecmp(ctl, "http://", 7)) { if (!split(ctl, h2, sizeof h2, p2, sizeof p2, g_path, sizeof g_path) || strcmp(h2, host)) continue; strcpy(g_port, p2); }     /* never another machine */
        else { snprintf(g_path, sizeof g_path, "%s%s", *ctl == '/' ? "" : "/", ctl); strcpy(g_port, port); }
        strcpy(g_host, host);
        ok = 1;
    }
    free(r);
    return ok;
}
static int find(void) {
    static const char* const st[] = { "urn:schemas-upnp-org:device:InternetGatewayDevice:1", "urn:schemas-upnp-org:device:InternetGatewayDevice:2", "urn:schemas-upnp-org:service:WANIPConnection:1" };
    struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons(1900) }, from;
    char b[2048], url[400], ip[64], host[64], port[8], path[300];
    int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0), ok = 0;
    if (s < 0) return 0;
    inet_pton(AF_INET, "239.255.255.250", &to.sin_addr);
    for (int turn = 0; turn < 2 && !ok; turn++) {
        for (int i = 0; i < 3; i++) {
            int n = snprintf(b, sizeof b, "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: %s\r\n\r\n", st[i]);
            sendto(s, b, (size_t)n, 0, (struct sockaddr*)&to, sizeof to);
        }
        for (int i = 0; i < 25 && !ok; i++) {
            struct pollfd p = { s, POLLIN, 0 };
            socklen_t k = sizeof from;
            if (poll(&p, 1, 120) <= 0) continue;
            ssize_t n = recvfrom(s, b, sizeof b - 1, 0, (struct sockaddr*)&from, &k);
            if (n <= 0) continue;
            b[n] = 0;
            char* l = strcasestr(b, "\nlocation:");
            if (!l) continue;
            l += 10; l += strspn(l, " \t");
            snprintf(url, sizeof url, "%.*s", (int)strcspn(l, "\r\n"), l);
            inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip);
            if (split(url, host, sizeof host, port, sizeof port, path, sizeof path) && !strcmp(host, ip)) ok = offers(url);
        }
    }
    close(s);
    return ok;
}
static char* ask(const char* what, const char* args, int* status) {
    char body[1500], head[900];
    snprintf(body, sizeof body, "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:%s xmlns:u=\"%s\">%s</u:%s></s:Body></s:Envelope>\r\n", what, g_service, args, what);
    snprintf(head, sizeof head, "POST %s HTTP/1.1\r\nHost: %s:%s\r\nConnection: close\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"%s#%s\"\r\nContent-Length: %zu\r\n\r\n", g_path, g_host, g_port, g_service, what, strlen(body));
    return http(g_host, g_port, head, body, status);
}
int lx_upnp_open(int port, const char* here, char* outside, int n) {
    char a[700], who[64] = "";
    int st = 0;
    *outside = 0;
    if (!find()) return 0;
    snprintf(a, sizeof a, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>TCP</NewProtocol>", port);
    char* r = ask("GetSpecificPortMappingEntry", a, &st);
    int taken = r && st == 200 && between(r, NULL, "<NewInternalClient>", "</NewInternalClient>", who, sizeof who) && *who && strcmp(who, here);
    free(r);
    if (taken) return -2;
    snprintf(a, sizeof a, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>TCP</NewProtocol><NewInternalPort>%d</NewInternalPort><NewInternalClient>%s</NewInternalClient>"
             "<NewEnabled>1</NewEnabled><NewPortMappingDescription>Beasts and Bumpkins</NewPortMappingDescription><NewLeaseDuration>0</NewLeaseDuration>", port, port, here);
    st = 0; r = ask("AddPortMapping", a, &st);
    free(r);
    if (st != 200) return -1;
    st = 0; r = ask("GetExternalIPAddress", "", &st);
    if (r && st == 200) between(r, NULL, "<NewExternalIPAddress>", "</NewExternalIPAddress>", outside, (size_t)n);
    free(r);
    return 1;
}
void lx_upnp_close(int port) {
    char a[200];
    int st;
    if (!*g_host) return;
    snprintf(a, sizeof a, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>TCP</NewProtocol>", port);
    free(ask("DeletePortMapping", a, &st));
}
