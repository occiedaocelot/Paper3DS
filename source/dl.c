// Paper 3DS - small HTTPS downloader on top of mbedTLS. Only talks to GitHub, checks the server's certificate,
// and only accepts a CIA whose title ID is the game you picked.
#include "dl.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <netdb.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>

volatile int dl_state, dl_got, dl_size, dl_stop;
char dl_err[64];
static const unsigned char *rootd; static unsigned rootn;
void dl_roots(const void *d, unsigned n) { rootd = (const unsigned char *)d; rootn = n; }
static int fail(const char *s) { if (!dl_err[0]) snprintf(dl_err, sizeof dl_err, "%s", s); return 0; }

static mbedtls_ssl_config conf; static mbedtls_x509_crt roots; static mbedtls_ssl_context ssl; static int fd = -1, up, ready_;
static int rng(void *c, unsigned char *o, size_t n) { (void)c; return plat_random(o, (unsigned)n) ? 0 : -1; }
static int again(void) { return errno == EAGAIN || errno == EWOULDBLOCK; }
static int tx(void *c, const unsigned char *d, size_t n) { (void)c; int r = (int)send(fd, d, n, 0); return r >= 0 ? r : again() ? MBEDTLS_ERR_SSL_WANT_WRITE : -1; }
static int rx(void *c, unsigned char *d, size_t n) { (void)c; int r = (int)recv(fd, d, n, 0); return r >= 0 ? r : again() ? MBEDTLS_ERR_SSL_WANT_READ : -1; }
static int waitfd(int ev, int ms) {      // short naps so Cancel works right away
    for (; ms > 0 && !dl_stop; ms -= 200) { struct pollfd p = {fd, (short)ev, 0}; if (poll(&p, 1, 200) > 0) return 1; } return 0;
}
static int setup(void) {
    if (ready_) return 1; mbedtls_ssl_config_init(&conf); mbedtls_x509_crt_init(&roots); int n = 0;
    for (unsigned i = 0; i + 2 < rootn;) { unsigned l = rootd[i] | (unsigned)rootd[i + 1] << 8; if (!l || i + 2 + l > rootn) break; n += !mbedtls_x509_crt_parse_der(&roots, rootd + i + 2, l); i += 2 + l; }
    if (!n || mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT)) return 0;
    mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_REQUIRED); mbedtls_ssl_conf_ca_chain(&conf, &roots, 0); mbedtls_ssl_conf_rng(&conf, rng, 0); return ready_ = 1;
}
static void hang(void) { if (up) { mbedtls_ssl_close_notify(&ssl); mbedtls_ssl_free(&ssl); up = 0; } if (fd >= 0) close(fd); fd = -1; }
static int dial(const char *host, int port) {
    struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port);
    struct hostent *h = gethostbyname(host); if (!h || !h->h_addr_list[0]) return fail("No internet. Is Wi-Fi on?");
    memcpy(&a.sin_addr, h->h_addr_list[0], 4); fd = socket(AF_INET, SOCK_STREAM, 0); if (fd < 0) return fail("No internet. Is Wi-Fi on?");
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) < 0 && !((errno == EINPROGRESS || again()) && waitfd(POLLOUT, 10000))) return fail("GitHub didn't answer");
    return 1;
}
static int pull(unsigned char *d, int n) {      // >0 bytes, 0 closed, -1 broke
    for (;;) {
        int r = mbedtls_ssl_read(&ssl, d, (size_t)n); if (r > 0) return r; if (r == 0 || r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) return 0;
        if (r != MBEDTLS_ERR_SSL_WANT_READ && r != MBEDTLS_ERR_SSL_WANT_WRITE) return -1; if (!waitfd(POLLIN, 15000)) return -1;
    }
}
static int push(const char *s) { int n = (int)strlen(s); while (n) { int r = mbedtls_ssl_write(&ssl, (const unsigned char *)s, (size_t)n); if (r > 0) { s += r; n -= r; } else if ((r != MBEDTLS_ERR_SSL_WANT_READ && r != MBEDTLS_ERR_SSL_WANT_WRITE) || !waitfd(r == MBEDTLS_ERR_SSL_WANT_READ ? POLLIN : POLLOUT, 8000)) return 0; } return 1; }
static int trusted(const char *h) { int n = (int)strlen(h); return !strcmp(h, "github.com") || (n > 22 && !strcmp(h + n - 22, ".githubusercontent.com")); }
#ifdef DL_PROXY          // PC test only: the test machine reaches the internet through a proxy
static int dial_test(const char *host);
#endif
static int secure(const char *host) {
#ifdef DL_PROXY
    if (!dial_test(host)) return 0;
#else
    if (!dial(host, 443)) return 0;
#endif
    if (!setup()) return fail("Couldn't start a secure connection"); mbedtls_ssl_init(&ssl); up = 1;
    if (mbedtls_ssl_setup(&ssl, &conf) || mbedtls_ssl_set_hostname(&ssl, host)) return fail("Out of memory");
    mbedtls_ssl_set_bio(&ssl, 0, tx, rx, 0); int r;
    while ((r = mbedtls_ssl_handshake(&ssl))) {
        int w = r == MBEDTLS_ERR_SSL_WANT_WRITE; if ((w || r == MBEDTLS_ERR_SSL_WANT_READ) && waitfd(w ? POLLOUT : POLLIN, 15000)) continue;
        if (r == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) { unsigned v = mbedtls_ssl_get_verify_result(&ssl); return fail(v & (MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE) ? "Check your 3DS date and time" : "Couldn't confirm it's really GitHub"); }
        snprintf(dl_err, sizeof dl_err, "Secure connection failed (%x)", (unsigned)-r); return 0;
    }
    return 1;
}
static unsigned be32(const unsigned char *p) { return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static unsigned le32(const unsigned char *p) { return (unsigned)p[3] << 24 | p[2] << 16 | p[1] << 8 | p[0]; }
static uint64_t cia_title(const unsigned char *d, unsigned n) {      // 0 if this isn't a CIA
    unsigned h = le32(d), c = le32(d + 8); if (h != 0x2020 || c > 0x4000) return 0; unsigned o = ((h + 63) & ~63u) + ((c + 63) & ~63u) + 0x1DC;
    return o + 8 > n ? 0 : (uint64_t)be32(d + o) << 32 | be32(d + o + 4);
}
#define HEAD 16384
#define CHUNK 65536
static int get(const char *start, uint64_t title) {
    static char url[2048], h[HEAD]; static unsigned char buf[CHUNK]; snprintf(url, sizeof url, "%s", start);
    for (int hop = 0; hop < 6; hop++) {
        char host[128]; const char *p = url + 8, *path = strchr(p, '/'); if (strncmp(url, "https://", 8) || !path || path - p >= (int)sizeof host) return fail("Bad download link");
        memcpy(host, p, (size_t)(path - p)); host[path - p] = 0; if (!trusted(host)) return fail("Download moved somewhere unknown");
        if (!secure(host) || !push("GET ") || !push(path) || !push(" HTTP/1.1\r\nHost: ") || !push(host) || !push("\r\nUser-Agent: Paper3DS (Nintendo 3DS)\r\nAccept: application/octet-stream\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n")) return fail("GitHub didn't answer");
        int n = 0, body = 0; char *e = 0;       // headers
        while (!e) { int r = n < HEAD - 1 ? pull((unsigned char *)h + n, HEAD - 1 - n) : -1; if (r <= 0) return fail("GitHub didn't answer"); n += r; h[n] = 0; e = strstr(h, "\r\n\r\n"); }
        body = (int)(e - h) + 4; e[2] = 0; int st = strncmp(h, "HTTP/1.", 7) ? 0 : atoi(h + 9), size = -1, moved = 0;
        for (char *l = strstr(h, "\r\n"); l; l = strstr(l + 2, "\r\n")) {
            if (!strncasecmp(l + 2, "content-length:", 15)) size = atoi(l + 17);
            if (st >= 301 && st <= 308 && !strncasecmp(l + 2, "location:", 9)) { char *v = l + 11; while (*v == ' ') v++; int k = (int)strcspn(v, "\r\n"); if (k >= (int)sizeof url) return fail("Bad download link"); memcpy(url, v, (size_t)k); url[k] = 0; moved = 1; }
        }
        if (moved) { hang(); continue; }
        if (st == 404) return fail("That game isn't up right now"); if (st != 200) { snprintf(dl_err, sizeof dl_err, "GitHub said no (%d)", st); return 0; } if (size < HEAD || size > 200 << 20) return fail("That doesn't look like a game");
        dl_size = size; int got = n - body, fill = got, opened = 0, off = 0; memcpy(buf, h + body, (size_t)got); dl_state = DL_GET;
        while (got < size || fill) {
            while (fill < CHUNK && got < size) { int r = dl_stop ? -1 : pull(buf + fill, CHUNK - fill < size - got ? CHUNK - fill : size - got); if (r <= 0) { if (opened) sink_close(0); return fail(dl_stop ? "Cancelled" : "The connection dropped. Try again"); } fill += r; got += r; dl_got = got; }
            if (!opened) { uint64_t t = cia_title(buf, (unsigned)fill); if (t != title) return fail(t ? "That's a different game. Not installed" : "That doesn't look like a game"); if (!sink_open(size)) return fail("Couldn't start installing"); opened = 1; }
            if (!sink_write(buf, fill, off)) { sink_close(0); return fail("Couldn't write to the SD card"); } off += fill; fill = 0;
        }
        dl_state = DL_FINISH; return sink_close(1) ? 1 : fail("The 3DS refused to install it");
    }
    return fail("Too many redirects");
}
int dl_run(const char *url, uint64_t title) {
    dl_err[0] = 0; dl_got = dl_size = 0; dl_state = DL_CONNECT; int ok = get(url, title); hang(); if (dl_stop && !ok) snprintf(dl_err, sizeof dl_err, "Cancelled"); dl_state = ok ? DL_DONE : DL_ERROR; return ok;
}
