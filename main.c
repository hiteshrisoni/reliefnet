/*
 * ReliefNet server: a tiny single-threaded HTTP server that exposes the C
 * algorithm engine as a JSON API and serves the dashboard (web/index.html).
 *
 *   relief [--port 8080] [--web web] [--seed 7]
 *
 * Binds to 127.0.0.1 only, so nothing is reachable from other machines.
 */
#define __USE_MINGW_ANSI_STDIO 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include "algos.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define CLOSESOCK closesocket
#define BADSOCK INVALID_SOCKET
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
typedef int sock_t;
#define CLOSESOCK close
#define BADSOCK (-1)
#endif

#define SC_N 26
#define SC_DEPOTS 3
#define SC_CAMPS 12
#define SC_K 3

static Graph *G;
static unsigned g_seed = 7;
static char g_web[512] = "web";

/* ---------------- string builder ---------------- */
typedef struct { char *s; size_t len, cap; } Sb;
static void sb_init(Sb *b) { b->cap = 8192; b->len = 0; b->s = malloc(b->cap); b->s[0] = 0; }
static void sb_printf(Sb *b, const char *fmt, ...) {
    for (;;) {
        va_list ap;
        va_start(ap, fmt);
        int n = vsnprintf(b->s + b->len, b->cap - b->len, fmt, ap);
        va_end(ap);
        if (n < 0) return;
        if ((size_t)n < b->cap - b->len) { b->len += (size_t)n; return; }
        b->cap = b->cap * 2 + (size_t)n;
        b->s = realloc(b->s, b->cap);
    }
}

/* ---------------- query helpers ---------------- */
static int qint(const char *q, const char *key, int def) {
    char pat[40];
    snprintf(pat, sizeof pat, "%s=", key);
    const char *p = q;
    while ((p = strstr(p, pat)) != NULL) {
        if (p == q || p[-1] == '&') return atoi(p + strlen(pat));
        p++;
    }
    return def;
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---------------- JSON endpoints ---------------- */
static void api_state(Sb *b) {
    sb_printf(b, "{\"seed\":%u,\"w\":1000,\"h\":640,\"items\":[", g_seed);
    for (int t = 0; t < NITEMS; t++)
        sb_printf(b, "%s{\"name\":\"%s\",\"w\":%d,\"v\":%d}", t ? "," : "", ITEM_NAME[t], ITEM_W[t], ITEM_V[t]);
    sb_printf(b, "],\"nodes\":[");
    for (int i = 0; i < G->n; i++) {
        sb_printf(b, "%s{\"id\":%d,\"name\":\"%s\",\"type\":%d,\"x\":%.1f,\"y\":%.1f,\"pop\":%d,\"urg\":%d,\"trucks\":%d,\"stock\":[",
                  i ? "," : "", i, G->name[i], G->type[i], G->x[i], G->y[i], G->pop[i], G->urgency[i], G->trucks[i]);
        for (int t = 0; t < NITEMS; t++) sb_printf(b, "%s%d", t ? "," : "", G->stock[i][t]);
        sb_printf(b, "],\"need\":[");
        for (int t = 0; t < NITEMS; t++) sb_printf(b, "%s%.2f", t ? "," : "", G->need[i][t]);
        sb_printf(b, "]}");
    }
    sb_printf(b, "],\"edges\":[");
    for (int i = 0; i < G->m; i++) {
        const Edge *e = &G->e[i];
        sb_printf(b, "%s{\"i\":%d,\"u\":%d,\"v\":%d,\"d\":%.2f,\"cap\":%d,\"blocked\":%d,\"repair\":%.1f}",
                  i ? "," : "", i, e->u, e->v, e->dist, e->cap, e->blocked, e->repair);
    }
    sb_printf(b, "]}");
}

static void api_dispatch(Sb *b, const char *q) {
    int cap = clampi(qint(q, "cap", 500), 50, 3000);
    int tpd = clampi(qint(q, "trucks", 3), 1, 10);
    Plan *p = malloc(sizeof *p);
    double t0 = now_us();
    plan_dispatch(G, cap, tpd, p);
    double ms = (now_us() - t0) / 1000.0;
    sb_printf(b, "{\"cap\":%d,\"trucks\":%d,\"ms\":%.3f,\"summary\":{\"camps\":%d,\"served\":%d,\"cutoff\":%d,\"nostock\":%d,\"value\":%.1f,\"eta\":%.1f},\"plan\":[",
              cap, tpd, ms, p->n, p->served, p->cutoff, p->nostock, p->total_value, p->weighted_eta);
    for (int r = 0; r < p->n; r++) {
        const Assignment *a = &p->a[r];
        sb_printf(b, "%s{\"rank\":%d,\"camp\":%d,\"name\":\"%s\",\"urg\":%d,\"pop\":%d,\"score\":%.2f,\"status\":%d,\"depot\":%d,\"depotName\":\"%s\",\"dist\":%.2f,\"eta\":%.1f,\"weight\":%d,\"vdp\":%.1f,\"vgreedy\":%.1f,\"vfrac\":%.1f,\"path\":[",
                  r ? "," : "", a->rank, a->camp, G->name[a->camp], G->urgency[a->camp], G->pop[a->camp], a->score,
                  a->status, a->depot, a->depot >= 0 ? G->name[a->depot] : "", a->dist_km, a->eta_min, a->load_w,
                  a->v_dp, a->v_greedy, a->v_frac);
        for (int i = 0; i < a->path_len; i++) sb_printf(b, "%s%d", i ? "," : "", a->path[i]);
        sb_printf(b, "],\"load\":[");
        int first = 1;
        for (int t = 0; t < NITEMS; t++) {
            if (!a->load[t]) continue;
            sb_printf(b, "%s{\"item\":%d,\"qty\":%d}", first ? "" : ",", t, a->load[t]);
            first = 0;
        }
        sb_printf(b, "]}");
    }
    sb_printf(b, "]}");
    free(p);
}

static void api_flow(Sb *b, const char *q) {
    int tpd = clampi(qint(q, "trucks", 3), 1, 10);
    int m = G->m, n = G->n, demand = 0, supply = 0;
    int *ef = calloc(m + 1, sizeof(int)), *cf = calloc(n, sizeof(int));
    char *cut = calloc(m + 1, 1);
    double t0 = now_us();
    int total = maxflow_supply(G, tpd, ef, cf, cut, &demand, &supply);
    double us = now_us() - t0;
    int nsat = 0, nflood = 0;
    for (int i = 0; i < m; i++) { nsat += cut[i] == 1; nflood += cut[i] == 2; }
    const char *lim = total >= demand ? "All demand is met"
                    : (nsat && nflood) ? "Flooded roads and road bottlenecks"
                    : nflood ? "Flooded roads"
                    : nsat ? "Road bottleneck" : "Depot truck capacity";
    sb_printf(b, "{\"total\":%d,\"demand\":%d,\"supply\":%d,\"limiting\":\"%s\",\"nsat\":%d,\"nflood\":%d,\"us\":%.1f,\"edges\":[",
              total, demand, supply, lim, nsat, nflood, us);
    int first = 1;
    for (int i = 0; i < m; i++) {
        if (!ef[i] && cut[i] != 1) continue;
        sb_printf(b, "%s{\"i\":%d,\"flow\":%d,\"cut\":%d}", first ? "" : ",", i, ef[i], cut[i] == 1);
        first = 0;
    }
    sb_printf(b, "],\"camps\":[");
    first = 1;
    for (int i = 0; i < n; i++) {
        if (G->type[i] != T_CAMP) continue;
        sb_printf(b, "%s{\"id\":%d,\"name\":\"%s\",\"got\":%d,\"want\":%d}", first ? "" : ",", i, G->name[i], cf[i], (G->pop[i] + 99) / 100);
        first = 0;
    }
    sb_printf(b, "]}");
    free(ef); free(cf); free(cut);
}

static void api_repair(Sb *b) {
    int *chosen = malloc((G->m + 1) * sizeof(int));
    double cost = 0; int before = 0;
    int cnt = kruskal_repair(G, chosen, &cost, &before);
    char *isch = calloc(G->m + 1, 1);
    for (int i = 0; i < cnt; i++) isch[chosen[i]] = 1;
    int blocked = 0;
    for (int i = 0; i < G->m; i++) blocked += G->e[i].blocked;
    sb_printf(b, "{\"blocked\":%d,\"components\":%d,\"cost\":%.1f,\"repair\":[", blocked, before, cost);
    for (int i = 0; i < cnt; i++) {
        const Edge *e = &G->e[chosen[i]];
        sb_printf(b, "%s{\"i\":%d,\"u\":%d,\"v\":%d,\"cost\":%.1f,\"uName\":\"%s\",\"vName\":\"%s\"}", i ? "," : "",
                  chosen[i], e->u, e->v, e->repair, G->name[e->u], G->name[e->v]);
    }
    sb_printf(b, "],\"deferred\":[");
    int first = 1;
    for (int i = 0; i < G->m; i++) {
        if (!G->e[i].blocked || isch[i]) continue;
        sb_printf(b, "%s{\"i\":%d,\"cost\":%.1f}", first ? "" : ",", i, G->e[i].repair);
        first = 0;
    }
    sb_printf(b, "]}");
    free(chosen); free(isch);
}

static void api_hub(Sb *b) {
    int n = G->n;
    double *D = malloc((size_t)n * n * sizeof(double));
    double t0 = now_us();
    floyd_warshall(G, D);
    double us = now_us() - t0;
    double *cost = malloc(n * sizeof(double));
    for (int v = 0; v < n; v++) {
        double c = 0;
        for (int j = 0; j < n; j++) {
            if (G->type[j] != T_CAMP) continue;
            double d = D[(size_t)v * n + j];
            if (!REACHABLE(d)) { c = INF; break; }
            c += G->urgency[j] * d;
        }
        cost[v] = c;
    }
    int bj = -1, bd = -1;
    for (int v = 0; v < n; v++) {
        if (!REACHABLE(cost[v])) continue;
        if (G->type[v] == T_JUNCTION && (bj < 0 || cost[v] < cost[bj])) bj = v;
        if (G->type[v] == T_DEPOT && (bd < 0 || cost[v] < cost[bd])) bd = v;
    }
    sb_printf(b, "{\"us\":%.1f,", us);
    if (bj >= 0) sb_printf(b, "\"hub\":{\"id\":%d,\"name\":\"%s\",\"cost\":%.1f},", bj, G->name[bj], cost[bj]);
    else sb_printf(b, "\"hub\":null,");
    if (bd >= 0) sb_printf(b, "\"depot\":{\"id\":%d,\"name\":\"%s\",\"cost\":%.1f},", bd, G->name[bd], cost[bd]);
    else sb_printf(b, "\"depot\":null,");
    double gain = (bj >= 0 && bd >= 0 && cost[bd] > 0) ? (1.0 - cost[bj] / cost[bd]) * 100.0 : 0;
    sb_printf(b, "\"gain\":%.1f}", gain);
    free(D); free(cost);
}

static void api_path(Sb *b, const char *q) {
    int n = G->n;
    int src = clampi(qint(q, "src", 0), 0, n - 1), dst = clampi(qint(q, "dst", 1), 0, n - 1);
    double *d1 = malloc(n * sizeof(double)), *d2 = malloc(n * sizeof(double));
    int *p1 = malloc(n * sizeof(int)), *p2 = malloc(n * sizeof(int));
    const int reps = 300;
    double t0 = now_us();
    for (int r = 0; r < reps; r++) dijkstra_heap(G, src, d1, p1);
    double heap_us = (now_us() - t0) / reps;
    t0 = now_us();
    for (int r = 0; r < reps; r++) dijkstra_array(G, src, d2, p2);
    double arr_us = (now_us() - t0) / reps;
    int path[MAXPATH];
    int len = REACHABLE(d1[dst]) ? path_nodes(G, src, dst, p1, path, MAXPATH) : 0;
    sb_printf(b, "{\"src\":%d,\"dst\":%d,\"reachable\":%d,\"dist\":%.2f,\"eta\":%.1f,\"heapUs\":%.2f,\"arrayUs\":%.2f,\"path\":[",
              src, dst, REACHABLE(d1[dst]), REACHABLE(d1[dst]) ? d1[dst] : 0.0,
              REACHABLE(d1[dst]) ? d1[dst] / 35.0 * 60.0 : 0.0, heap_us, arr_us);
    for (int i = 0; i < len; i++) sb_printf(b, "%s%d", i ? "," : "", path[i]);
    sb_printf(b, "]}");
    free(d1); free(d2); free(p1); free(p2);
}

static void api_bench(Sb *b) {
    static const int sizes[] = { 100, 200, 300, 400, 600 };
    sb_printf(b, "{\"rows\":[");
    for (int s = 0; s < 5; s++) {
        int n = sizes[s];
        Graph *g = scenario_generate(1000u + (unsigned)n, n, 3, n / 5, 3, 0);
        double *d = malloc(n * sizeof(double));
        int *pv = malloc(n * sizeof(int));
        double t0, heap, arr, fw, kr, mf, kn, so;

        int reps = 200;
        t0 = now_us(); for (int r = 0; r < reps; r++) dijkstra_heap(g, 0, d, pv);  heap = (now_us() - t0) / reps;
        t0 = now_us(); for (int r = 0; r < reps; r++) dijkstra_array(g, 0, d, pv); arr = (now_us() - t0) / reps;

        double *D = malloc((size_t)n * n * sizeof(double));
        t0 = now_us(); floyd_warshall(g, D); fw = now_us() - t0;
        free(D);

        graph_strike(g, 5, g->m / 6);
        int *ch = malloc((g->m + 1) * sizeof(int)); double cost; int cb;
        t0 = now_us(); for (int r = 0; r < reps; r++) kruskal_repair(g, ch, &cost, &cb); kr = (now_us() - t0) / reps;
        free(ch);
        graph_clear_blocks(g);

        int *ef = calloc(g->m + 1, sizeof(int)), *cf = calloc(n, sizeof(int)); char *ct = calloc(g->m + 1, 1);
        int dm, sp;
        t0 = now_us(); maxflow_supply(g, 3, ef, cf, ct, &dm, &sp); mf = now_us() - t0;
        free(ef); free(cf); free(ct);

        int items = n / 2; if (items > 120) items = 120;
        int *w = malloc(items * sizeof(int)); double *v = malloc(items * sizeof(double)); char *tk = malloc(items);
        for (int i = 0; i < items; i++) { w[i] = 1 + (i * 7) % 40; v[i] = 10 + (i * 13) % 90; }
        t0 = now_us(); knapsack01(items, w, v, 1000, tk); kn = now_us() - t0;
        free(w); free(v); free(tk);

        int cnt = n * 200;
        double *key = malloc(cnt * sizeof(double)); int *ix = malloc(cnt * sizeof(int));
        unsigned sd = 17;
        for (int i = 0; i < cnt; i++) { sd = sd * 1664525u + 1013904223u; key[i] = (sd >> 8) % 100000; ix[i] = i; }
        t0 = now_us(); merge_sort_idx(key, ix, cnt, 0); so = now_us() - t0;
        free(key); free(ix);

        sb_printf(b, "%s{\"n\":%d,\"m\":%d,\"heap\":%.2f,\"array\":%.2f,\"floyd\":%.2f,\"kruskal\":%.2f,\"maxflow\":%.2f,\"knapsack\":%.2f,\"sort\":%.2f,\"sortN\":%d}",
                  s ? "," : "", n, g->m, heap, arr, fw, kr, mf, kn, so, cnt);
        free(d); free(pv); graph_free(g);
    }
    sb_printf(b, "]}");
}

static void rebuild(unsigned seed) {
    graph_free(G);
    g_seed = seed;
    G = scenario_generate(seed, SC_N, SC_DEPOTS, SC_CAMPS, SC_K, 1);
}

/* ---------------- HTTP plumbing ---------------- */
static int send_all(sock_t c, const char *p, size_t n) {
    while (n > 0) {
        int k = send(c, p, (int)(n > 65536 ? 65536 : n), 0);
        if (k <= 0) return -1;
        p += k; n -= (size_t)k;
    }
    return 0;
}

static void respond(sock_t c, int code, const char *ctype, const char *body, size_t len) {
    char h[320];
    const char *msg = code == 200 ? "OK" : code == 404 ? "Not Found" : "Bad Request";
    int n = snprintf(h, sizeof h,
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
        code, msg, ctype, len);
    send_all(c, h, (size_t)n);
    send_all(c, body, len);
}

static void serve_index(sock_t c) {
    char path[640];
    const char *tries[] = { "%s/index.html", "../%s/index.html" };
    for (int t = 0; t < 2; t++) {
        snprintf(path, sizeof path, tries[t], g_web);
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
        char *buf = malloc((size_t)len + 1);
        size_t got = fread(buf, 1, (size_t)len, f);
        fclose(f);
        respond(c, 200, "text/html; charset=utf-8", buf, got);
        free(buf);
        return;
    }
    const char *msg = "web/index.html not found. Run relief from the project folder or pass --web <folder>.";
    respond(c, 404, "text/plain", msg, strlen(msg));
}

static void handle(sock_t c) {
    char buf[8192];
    int got = 0;
    while (got < (int)sizeof buf - 1) {
        int k = recv(c, buf + got, (int)sizeof buf - 1 - got, 0);
        if (k <= 0) break;
        got += k; buf[got] = 0;
        if (strstr(buf, "\r\n\r\n")) break;
    }
    if (got <= 0) return;
    char method[8], target[1024];
    if (sscanf(buf, "%7s %1023s", method, target) != 2) return;
    char *qs = strchr(target, '?');
    if (qs) *qs++ = 0; else qs = (char *)"";

    if (strcmp(method, "GET") != 0) { respond(c, 400, "text/plain", "GET only", 8); return; }
    if (strcmp(target, "/") == 0 || strcmp(target, "/index.html") == 0) { serve_index(c); return; }
    if (strcmp(target, "/favicon.ico") == 0) { respond(c, 200, "image/x-icon", "", 0); return; }
    if (strncmp(target, "/api/", 5) != 0) { respond(c, 404, "text/plain", "not found", 9); return; }

    const char *r = target + 5;
    Sb b; sb_init(&b);
    if (!strcmp(r, "state")) api_state(&b);
    else if (!strcmp(r, "dispatch")) api_dispatch(&b, qs);
    else if (!strcmp(r, "flow")) api_flow(&b, qs);
    else if (!strcmp(r, "repair")) api_repair(&b);
    else if (!strcmp(r, "hub")) api_hub(&b);
    else if (!strcmp(r, "path")) api_path(&b, qs);
    else if (!strcmp(r, "bench")) api_bench(&b);
    else if (!strcmp(r, "toggle")) {
        int i = qint(qs, "edge", -1);
        if (i >= 0 && i < G->m) G->e[i].blocked ^= 1;
        sb_printf(&b, "{\"ok\":true}");
    } else if (!strcmp(r, "strike")) {
        int closed = graph_flood(G, (unsigned)qint(qs, "seed", 1), clampi(qint(qs, "pct", 85), 0, 100),
                                 clampi(qint(qs, "slides", 2), 0, 20));
        sb_printf(&b, "{\"ok\":true,\"closed\":%d}", closed);
    } else if (!strcmp(r, "clear")) {
        graph_clear_blocks(G);
        sb_printf(&b, "{\"ok\":true}");
    } else if (!strcmp(r, "new")) {
        rebuild((unsigned)clampi(qint(qs, "seed", 1), 1, 100000));
        sb_printf(&b, "{\"ok\":true}");
    } else {
        respond(c, 404, "application/json", "{\"error\":\"unknown endpoint\"}", 28);
        free(b.s);
        return;
    }
    respond(c, 200, "application/json", b.s, b.len);
    free(b.s);
}

int main(int argc, char **argv) {
    int port = 8080;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--port") && i + 1 < argc) port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--web") && i + 1 < argc) snprintf(g_web, sizeof g_web, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc) g_seed = (unsigned)atoi(argv[++i]);
    }
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { fprintf(stderr, "WSAStartup failed\n"); return 1; }
#endif
    G = scenario_generate(g_seed, SC_N, SC_DEPOTS, SC_CAMPS, SC_K, 1);

    sock_t s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == BADSOCK) { fprintf(stderr, "socket failed\n"); return 1; }
    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&yes, sizeof yes);
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((unsigned short)port);
    if (bind(s, (struct sockaddr *)&addr, sizeof addr) < 0) {
        fprintf(stderr, "Could not listen on port %d. Is ReliefNet already running? Try --port 8081.\n", port);
        return 1;
    }
    listen(s, 16);
    printf("ReliefNet is running.\nOpen http://localhost:%d in your browser. Press Ctrl+C to stop.\n", port);
    fflush(stdout);
    for (;;) {
        sock_t c = accept(s, NULL, NULL);
        if (c == BADSOCK) continue;
        handle(c);
        CLOSESOCK(c);
    }
}
