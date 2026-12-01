#define _POSIX_C_SOURCE 200809L
#include "algos.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
double now_us(void) {
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1e6 / (double)f.QuadPart;
}
#else
#include <time.h>
double now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e6 + (double)t.tv_nsec / 1e3;
}
#endif

/* ------------------------------------------------------------------ */
/*  Relief item catalogue                                              */
/* ------------------------------------------------------------------ */
const char *ITEM_NAME[NITEMS] = {
    "Water crate (20 L)", "Food ration box", "Medical kit", "Blanket bale",
    "Tent", "Hygiene and formula kit", "Generator", "Purification tablets"
};
const int ITEM_W[NITEMS] = { 20, 15,  8, 10, 25,  5, 40,  1 };
const int ITEM_V[NITEMS] = { 60, 50, 90, 30, 45, 40, 70, 35 };

/* ------------------------------------------------------------------ */
/*  Tiny deterministic PRNG so every seed gives the same scenario      */
/* ------------------------------------------------------------------ */
static unsigned rng_next(unsigned *s) { *s = *s * 1664525u + 1013904223u; return *s >> 8; }
static double   rng_f(unsigned *s)    { return rng_next(s) / 16777216.0; }

/* ------------------------------------------------------------------ */
/*  Graph                                                              */
/* ------------------------------------------------------------------ */
Graph *graph_new(int n, int mcap) {
    Graph *g = calloc(1, sizeof *g);
    g->n = n; g->mcap = mcap; g->m = 0;
    g->x = calloc(n, sizeof(double));
    g->y = calloc(n, sizeof(double));
    g->type = calloc(n, sizeof(int));
    g->name = calloc(n, 28);
    g->pop = calloc(n, sizeof(int));
    g->urgency = calloc(n, sizeof(int));
    g->need = calloc(n, sizeof(double[NITEMS]));
    g->trucks = calloc(n, sizeof(int));
    g->stock = calloc(n, sizeof(int[NITEMS]));
    g->e = calloc(mcap > 0 ? mcap : 1, sizeof(Edge));
    g->head = malloc(n * sizeof(int));
    for (int i = 0; i < n; i++) g->head[i] = -1;
    g->nxt = malloc((size_t)2 * (mcap > 0 ? mcap : 1) * sizeof(int));
    return g;
}

void graph_free(Graph *g) {
    if (!g) return;
    free(g->x); free(g->y); free(g->type); free(g->name); free(g->pop);
    free(g->urgency); free(g->need); free(g->trucks); free(g->stock);
    free(g->e); free(g->head); free(g->nxt); free(g);
}

int graph_add_edge(Graph *g, int u, int v, double dist, int cap, double repair) {
    if (g->m >= g->mcap) return -1;
    int i = g->m++;
    g->e[i].u = u; g->e[i].v = v; g->e[i].dist = dist;
    g->e[i].cap = cap; g->e[i].blocked = 0; g->e[i].repair = repair;
    g->nxt[2 * i]     = g->head[u]; g->head[u] = 2 * i;
    g->nxt[2 * i + 1] = g->head[v]; g->head[v] = 2 * i + 1;
    return i;
}

int half_to(const Graph *g, int he)   { return (he & 1) ? g->e[he >> 1].u : g->e[he >> 1].v; }
int half_from(const Graph *g, int he) { return (he & 1) ? g->e[he >> 1].v : g->e[he >> 1].u; }

static int uf_find(int *p, int x) {
    while (p[x] != x) { p[x] = p[p[x]]; x = p[x]; }
    return x;
}

static void add_road(Graph *g, char *adj, int i, int j, unsigned *s) {
    double dx = g->x[i] - g->x[j], dy = g->y[i] - g->y[j];
    double km = sqrt(dx * dx + dy * dy) * 0.05;       /* 1000 map units = 50 km */
    int cap = 10 + (int)(rng_next(s) % 51);           /* 10..60 t/h             */
    double rep = km * (30.0 + rng_f(s) * 70.0);       /* Rs lakh                */
    if (graph_add_edge(g, i, j, km, cap, rep) >= 0) {
        adj[(size_t)i * g->n + j] = 1;
        adj[(size_t)j * g->n + i] = 1;
    }
}

static const char *DEPOT_NAMES[] = { "Central Depot", "North Depot", "East Depot", "South Depot", "West Depot" };
static const char *CAMP_NAMES[] = {
    "Riverside", "Hillcrest", "Lakeview", "Old Bridge", "Greenfield", "Stonebridge",
    "Maple Ridge", "Harbor Point", "Cedar Flats", "Sunrise Colony", "Valley School",
    "Mill Town", "Orchard Lane", "Terrace Village"
};

/*
 * Random geometric road network:
 *  - nodes placed with minimum spacing (depots spread further apart)
 *  - every node linked to its k nearest neighbours
 *  - extra shortest links added until the whole map is one connected component
 */
Graph *scenario_generate(unsigned seed, int n, int nd, int nc, int k, int named) {
    if (k > 8) k = 8;
    if (nd + nc > n) nc = n - nd;
    Graph *g = graph_new(n, n * k + n + 8);
    unsigned s = seed * 2654435761u + 12345u;
    const double W = 1000, H = 640;
    double mind = 0.55 * sqrt((W - 80) * (H - 80) / n);

    for (int i = 0; i < n; i++) {
        double md = (i < nd) ? mind * 2.2 : mind, px = 0, py = 0;
        int tries = 0, ok;
        do {
            px = 40 + rng_f(&s) * (W - 80);
            py = 40 + rng_f(&s) * (H - 80);
            ok = 1;
            for (int j = 0; j < i; j++) {
                double dx = px - g->x[j], dy = py - g->y[j];
                if (dx * dx + dy * dy < md * md) { ok = 0; break; }
            }
        } while (!ok && ++tries < 60);
        g->x[i] = px; g->y[i] = py;
        g->type[i] = (i < nd) ? T_DEPOT : (i < nd + nc) ? T_CAMP : T_JUNCTION;
    }

    char *adj = calloc((size_t)n * n, 1);
    for (int i = 0; i < n; i++) {
        int pk[8];
        for (int t = 0; t < k; t++) {
            int best = -1; double bd = INF;
            for (int j = 0; j < n; j++) {
                if (j == i) continue;
                int dup = 0;
                for (int q = 0; q < t; q++) if (pk[q] == j) { dup = 1; break; }
                if (dup) continue;
                double dx = g->x[i] - g->x[j], dy = g->y[i] - g->y[j], d2 = dx * dx + dy * dy;
                if (d2 < bd) { bd = d2; best = j; }
            }
            pk[t] = best;
            if (best >= 0 && !adj[(size_t)i * n + best]) add_road(g, adj, i, best, &s);
        }
    }

    int *uf = malloc(n * sizeof(int));
    for (;;) {
        for (int i = 0; i < n; i++) uf[i] = i;
        for (int i = 0; i < g->m; i++) {
            int a = uf_find(uf, g->e[i].u), b = uf_find(uf, g->e[i].v);
            if (a != b) uf[a] = b;
        }
        int comps = 0;
        for (int i = 0; i < n; i++) if (uf_find(uf, i) == i) comps++;
        if (comps == 1) break;
        double bd = INF; int bi = -1, bj = -1;
        for (int i = 0; i < n; i++)
            for (int j = i + 1; j < n; j++) {
                if (uf_find(uf, i) == uf_find(uf, j)) continue;
                double dx = g->x[i] - g->x[j], dy = g->y[i] - g->y[j], d2 = dx * dx + dy * dy;
                if (d2 < bd) { bd = d2; bi = i; bj = j; }
            }
        if (bi < 0) break;
        add_road(g, adj, bi, bj, &s);
    }
    free(uf); free(adj);

    int di = 0, ci = 0, ji = 0;
    for (int i = 0; i < n; i++) {
        if (g->type[i] == T_DEPOT) {
            g->trucks[i] = 3;
            for (int t = 0; t < NITEMS; t++) g->stock[i][t] = 6 + (int)(rng_next(&s) % 9);
            if (named && di < 5) snprintf(g->name[i], 28, "%s", DEPOT_NAMES[di]);
            else snprintf(g->name[i], 28, "Depot %d", di + 1);
            di++;
        } else if (g->type[i] == T_CAMP) {
            g->pop[i] = 500 + (int)(rng_next(&s) % 3501);
            g->urgency[i] = 1 + (int)(rng_next(&s) % 10);
            for (int t = 0; t < NITEMS; t++) g->need[i][t] = 0.3 + rng_f(&s) * 2.2;
            if (named && ci < 14) snprintf(g->name[i], 28, "%s Camp", CAMP_NAMES[ci]);
            else snprintf(g->name[i], 28, "Camp %d", ci + 1);
            ci++;
        } else {
            if (named) snprintf(g->name[i], 28, "Junction %d", ++ji);
            else snprintf(g->name[i], 28, "N%d", i);
        }
    }
    return g;
}

void graph_strike(Graph *g, unsigned seed, int count) {
    unsigned s = seed * 2246822519u + 99u;
    int free_roads = 0;
    for (int i = 0; i < g->m; i++) if (!g->e[i].blocked) free_roads++;
    if (count > free_roads) count = free_roads;
    while (count > 0) {
        int i = (int)(rng_next(&s) % (unsigned)g->m);
        if (!g->e[i].blocked) { g->e[i].blocked = 1; count--; }
    }
}

/*
 * Flood: a river cuts the map along a random line. Each road crossing it is
 * closed with probability pct%, plus a few random landslides elsewhere.
 * Returns how many roads were closed.
 */
int graph_flood(Graph *g, unsigned seed, int pct, int landslides) {
    unsigned s = seed * 3266489917u + 4242u;
    const double PI = 3.14159265358979;
    double ang = rng_f(&s) * PI;
    double cx = 350 + rng_f(&s) * 300, cy = 220 + rng_f(&s) * 200;
    double nx = -sin(ang), ny = cos(ang);
    int closed = 0;
    for (int i = 0; i < g->m; i++) {
        if (g->e[i].blocked) continue;
        double su = (g->x[g->e[i].u] - cx) * nx + (g->y[g->e[i].u] - cy) * ny;
        double sv = (g->x[g->e[i].v] - cx) * nx + (g->y[g->e[i].v] - cy) * ny;
        if (su * sv < 0 && (int)(rng_next(&s) % 100) < pct) { g->e[i].blocked = 1; closed++; }
    }
    int before = 0;
    for (int i = 0; i < g->m; i++) before += g->e[i].blocked;
    graph_strike(g, seed + 77, landslides);
    int after = 0;
    for (int i = 0; i < g->m; i++) after += g->e[i].blocked;
    return closed + (after - before);
}

void graph_clear_blocks(Graph *g) {
    for (int i = 0; i < g->m; i++) g->e[i].blocked = 0;
}

/* ------------------------------------------------------------------ */
/*  Merge sort (stable) on an index array                              */
/* ------------------------------------------------------------------ */
static void msort(const double *key, int *a, int *t, int lo, int hi, int desc) {
    if (hi - lo < 2) return;
    int mid = (lo + hi) / 2;
    msort(key, a, t, lo, mid, desc);
    msort(key, a, t, mid, hi, desc);
    int i = lo, j = mid, k = lo;
    while (i < mid && j < hi) {
        int left = desc ? key[a[i]] >= key[a[j]] : key[a[i]] <= key[a[j]];
        t[k++] = left ? a[i++] : a[j++];
    }
    while (i < mid) t[k++] = a[i++];
    while (j < hi)  t[k++] = a[j++];
    memcpy(a + lo, t + lo, (size_t)(hi - lo) * sizeof(int));
}

void merge_sort_idx(const double *key, int *idx, int n, int desc) {
    if (n < 2) return;
    int *t = malloc((size_t)n * sizeof(int));
    msort(key, idx, t, 0, n, desc);
    free(t);
}

/* ------------------------------------------------------------------ */
/*  Dijkstra                                                           */
/* ------------------------------------------------------------------ */
typedef struct { double d; int v; } HNode;

static void hpush(HNode *h, int *sz, double d, int v) {
    int i = (*sz)++;
    while (i > 0) {
        int p = (i - 1) / 2;
        if (h[p].d <= d) break;
        h[i] = h[p]; i = p;
    }
    h[i].d = d; h[i].v = v;
}

static HNode hpop(HNode *h, int *sz) {
    HNode top = h[0], last = h[--(*sz)];
    int i = 0;
    for (;;) {
        int c = 2 * i + 1;
        if (c >= *sz) break;
        if (c + 1 < *sz && h[c + 1].d < h[c].d) c++;
        if (h[c].d >= last.d) break;
        h[i] = h[c]; i = c;
    }
    h[i] = last;
    return top;
}

void dijkstra_heap(const Graph *g, int src, double *dist, int *prev) {
    int n = g->n;
    for (int i = 0; i < n; i++) { dist[i] = INF; prev[i] = -1; }
    HNode *h = malloc(((size_t)2 * g->m + n + 2) * sizeof(HNode));
    int sz = 0;
    dist[src] = 0;
    hpush(h, &sz, 0, src);
    while (sz > 0) {
        HNode t = hpop(h, &sz);
        if (t.d > dist[t.v]) continue;               /* stale entry */
        for (int he = g->head[t.v]; he != -1; he = g->nxt[he]) {
            const Edge *ed = &g->e[he >> 1];
            if (ed->blocked) continue;
            int w = half_to(g, he);
            double nd = t.d + ed->dist;
            if (nd < dist[w]) { dist[w] = nd; prev[w] = he; hpush(h, &sz, nd, w); }
        }
    }
    free(h);
}

void dijkstra_array(const Graph *g, int src, double *dist, int *prev) {
    int n = g->n;
    char *done = calloc(n, 1);
    for (int i = 0; i < n; i++) { dist[i] = INF; prev[i] = -1; }
    dist[src] = 0;
    for (int it = 0; it < n; it++) {
        int u = -1; double best = INF;
        for (int i = 0; i < n; i++) if (!done[i] && dist[i] < best) { best = dist[i]; u = i; }
        if (u < 0) break;
        done[u] = 1;
        for (int he = g->head[u]; he != -1; he = g->nxt[he]) {
            const Edge *ed = &g->e[he >> 1];
            if (ed->blocked) continue;
            int w = half_to(g, he);
            double nd = dist[u] + ed->dist;
            if (nd < dist[w]) { dist[w] = nd; prev[w] = he; }
        }
    }
    free(done);
}

int path_nodes(const Graph *g, int src, int dst, const int *prev, int *out, int maxlen) {
    if (src != dst && prev[dst] < 0) return 0;
    int tmp[4096], c = 0, v = dst;
    tmp[c++] = v;
    while (v != src && c < 4096) { v = half_from(g, prev[v]); tmp[c++] = v; }
    if (c > maxlen) return 0;
    for (int i = 0; i < c; i++) out[i] = tmp[c - 1 - i];
    return c;
}

/* ------------------------------------------------------------------ */
/*  Floyd-Warshall                                                     */
/* ------------------------------------------------------------------ */
void floyd_warshall(const Graph *g, double *D) {
    int n = g->n;
    for (size_t i = 0; i < (size_t)n * n; i++) D[i] = INF;
    for (int i = 0; i < n; i++) D[(size_t)i * n + i] = 0;
    for (int i = 0; i < g->m; i++) {
        if (g->e[i].blocked) continue;
        int u = g->e[i].u, v = g->e[i].v;
        D[(size_t)u * n + v] = D[(size_t)v * n + u] = g->e[i].dist;
    }
    for (int k = 0; k < n; k++)
        for (int i = 0; i < n; i++) {
            double dik = D[(size_t)i * n + k];
            if (dik >= INF) continue;
            for (int j = 0; j < n; j++) {
                double nd = dik + D[(size_t)k * n + j];
                if (nd < D[(size_t)i * n + j]) D[(size_t)i * n + j] = nd;
            }
        }
}

/* ------------------------------------------------------------------ */
/*  Kruskal: cheapest set of closed roads to reopen so the map is      */
/*  connected again. Open roads cost 0, so they are merged first.      */
/* ------------------------------------------------------------------ */
int kruskal_repair(const Graph *g, int *chosen, double *total_cost, int *comps_before) {
    int n = g->n;
    int *uf = malloc(n * sizeof(int));
    for (int i = 0; i < n; i++) uf[i] = i;
    for (int i = 0; i < g->m; i++) {
        if (g->e[i].blocked) continue;
        int a = uf_find(uf, g->e[i].u), b = uf_find(uf, g->e[i].v);
        if (a != b) uf[a] = b;
    }
    int comps = 0;
    for (int i = 0; i < n; i++) if (uf_find(uf, i) == i) comps++;
    if (comps_before) *comps_before = comps;

    int *idx = malloc((size_t)(g->m + 1) * sizeof(int));
    double *key = malloc((size_t)(g->m + 1) * sizeof(double));
    int nb = 0;
    for (int i = 0; i < g->m; i++) { key[i] = g->e[i].repair; if (g->e[i].blocked) idx[nb++] = i; }
    merge_sort_idx(key, idx, nb, 0);

    int cnt = 0; double total = 0;
    for (int q = 0; q < nb && comps > 1; q++) {
        int i = idx[q];
        int a = uf_find(uf, g->e[i].u), b = uf_find(uf, g->e[i].v);
        if (a != b) { uf[a] = b; chosen[cnt++] = i; total += g->e[i].repair; comps--; }
    }
    if (total_cost) *total_cost = total;
    free(uf); free(idx); free(key);
    return cnt;
}

/* ------------------------------------------------------------------ */
/*  Edmonds-Karp max flow with min cut                                 */
/*  Super-source -> depots (trucks*25 t/h), camps -> super-sink        */
/*  (population/100 t/h). Roads are undirected: paired arcs, both      */
/*  carrying the road capacity.                                        */
/* ------------------------------------------------------------------ */
typedef struct { int to, cap, next; } FArc;

static void add_pair(FArc *a, int *hd, int *cnt, int u, int v, int c1, int c2) {
    a[*cnt].to = v; a[*cnt].cap = c1; a[*cnt].next = hd[u]; hd[u] = (*cnt)++;
    a[*cnt].to = u; a[*cnt].cap = c2; a[*cnt].next = hd[v]; hd[v] = (*cnt)++;
}

int maxflow_supply(const Graph *g, int tpd, int *edge_flow, int *camp_flow,
                   char *cut, int *demand, int *supply_cap) {
    int n = g->n, m = g->m, S = n, T = n + 1, N = n + 2, cnt = 0;
    FArc *a = malloc((size_t)2 * (m + n) * sizeof(FArc));
    int *hd = malloc(N * sizeof(int));
    int *carc = malloc(n * sizeof(int));
    for (int i = 0; i < N; i++) hd[i] = -1;

    for (int i = 0; i < m; i++) {
        int c = g->e[i].blocked ? 0 : g->e[i].cap;
        add_pair(a, hd, &cnt, g->e[i].u, g->e[i].v, c, c);        /* arc 2i is u->v */
    }
    int dem = 0, sup = 0;
    for (int i = 0; i < n; i++) {
        carc[i] = -1;
        if (g->type[i] == T_DEPOT) { add_pair(a, hd, &cnt, S, i, tpd * 25, 0); sup += tpd * 25; }
        else if (g->type[i] == T_CAMP) {
            int d = (g->pop[i] + 99) / 100;
            carc[i] = cnt;
            add_pair(a, hd, &cnt, i, T, d, 0);
            dem += d;
        }
    }

    int *par = malloc(N * sizeof(int)), *q = malloc(N * sizeof(int));
    int total = 0;
    for (;;) {
        for (int i = 0; i < N; i++) par[i] = -2;
        par[S] = -1;
        int qh = 0, qt = 0;
        q[qt++] = S;
        while (qh < qt && par[T] == -2) {
            int u = q[qh++];
            for (int e = hd[u]; e != -1; e = a[e].next)
                if (a[e].cap > 0 && par[a[e].to] == -2) { par[a[e].to] = e; q[qt++] = a[e].to; }
        }
        if (par[T] == -2) break;                       /* no augmenting path: done */
        int b = INT_MAX;
        for (int v = T; v != S; v = a[par[v] ^ 1].to) if (a[par[v]].cap < b) b = a[par[v]].cap;
        for (int v = T; v != S; v = a[par[v] ^ 1].to) { a[par[v]].cap -= b; a[par[v] ^ 1].cap += b; }
        total += b;
    }

    /* after the final BFS, par[i] != -2 marks the source side of the min cut */
    for (int i = 0; i < m; i++) {
        int crossing = (par[g->e[i].u] != -2) != (par[g->e[i].v] != -2);
        edge_flow[i] = g->e[i].blocked ? 0 : g->e[i].cap - a[2 * i].cap;
        cut[i] = !crossing ? 0 : g->e[i].blocked ? 2 : 1;   /* 1 = saturated open road, 2 = flooded road */
    }
    for (int i = 0; i < n; i++) camp_flow[i] = carc[i] >= 0 ? a[carc[i] ^ 1].cap : 0;
    if (demand) *demand = dem;
    if (supply_cap) *supply_cap = sup;
    free(a); free(hd); free(carc); free(par); free(q);
    return total;
}

/* ------------------------------------------------------------------ */
/*  Knapsack                                                           */
/* ------------------------------------------------------------------ */
double knapsack01(int n, const int *w, const double *v, int W, char *take) {
    size_t cols = (size_t)W + 1;
    double *dp = calloc((size_t)(n + 1) * cols, sizeof(double));
    for (int i = 1; i <= n; i++) {
        int wi = w[i - 1];
        for (int c = 0; c <= W; c++) {
            double best = dp[(size_t)(i - 1) * cols + c];
            if (c >= wi) {
                double alt = dp[(size_t)(i - 1) * cols + (c - wi)] + v[i - 1];
                if (alt > best) best = alt;
            }
            dp[(size_t)i * cols + c] = best;
        }
    }
    int c = W;
    for (int i = n; i >= 1; i--) {
        if (dp[(size_t)i * cols + c] != dp[(size_t)(i - 1) * cols + c]) { take[i - 1] = 1; c -= w[i - 1]; }
        else take[i - 1] = 0;
    }
    double best = dp[(size_t)n * cols + W];
    free(dp);
    return best;
}

/* greedy by value/weight ratio; also returns the fractional-knapsack upper bound */
double knapsack_greedy(int n, const int *w, const double *v, int W, double *frac_bound) {
    int *idx = malloc((size_t)n * sizeof(int));
    double *ratio = malloc((size_t)n * sizeof(double));
    for (int i = 0; i < n; i++) { idx[i] = i; ratio[i] = v[i] / w[i]; }
    merge_sort_idx(ratio, idx, n, 1);
    int room = W; double whole = 0, frac = 0;
    for (int q = 0; q < n; q++) {
        int i = idx[q];
        if (w[i] <= room) { room -= w[i]; whole += v[i]; }
    }
    room = W;
    for (int q = 0; q < n && room > 0; q++) {
        int i = idx[q];
        if (w[i] <= room) { room -= w[i]; frac += v[i]; }
        else { frac += v[i] * ((double)room / w[i]); room = 0; }
    }
    if (frac_bound) *frac_bound = frac;
    free(idx); free(ratio);
    return whole;
}

/* ------------------------------------------------------------------ */
/*  Dispatch planner                                                   */
/*  1. score camps (urgency x log population) and merge-sort them      */
/*  2. Dijkstra from every depot                                       */
/*  3. for each camp, highest priority first: nearest reachable depot  */
/*     that still has a truck and stock                                */
/*  4. fill that truck with the best load using 0/1 knapsack DP        */
/* ------------------------------------------------------------------ */
void plan_dispatch(const Graph *g, int cap, int tpd, Plan *out) {
    memset(out, 0, sizeof *out);
    int n = g->n, dep[16], nd = 0, camp[MAXCAMPS], nc = 0;
    for (int i = 0; i < n; i++) {
        if (g->type[i] == T_DEPOT && nd < 16) dep[nd++] = i;
        else if (g->type[i] == T_CAMP && nc < MAXCAMPS) camp[nc++] = i;
    }
    out->n = nc;

    double **dist = malloc(nd * sizeof(double *));
    int **prev = malloc(nd * sizeof(int *));
    int trucks[16];
    int (*stock)[NITEMS] = malloc((size_t)(nd ? nd : 1) * sizeof(*stock));
    for (int d = 0; d < nd; d++) {
        dist[d] = malloc(n * sizeof(double));
        prev[d] = malloc(n * sizeof(int));
        dijkstra_heap(g, dep[d], dist[d], prev[d]);
        trucks[d] = tpd;
        memcpy(stock[d], g->stock[dep[d]], sizeof(int[NITEMS]));
    }

    double score[MAXCAMPS]; int ord[MAXCAMPS];
    for (int c = 0; c < nc; c++) {
        score[c] = g->urgency[camp[c]] * (1.0 + log10((double)g->pop[camp[c]]));
        ord[c] = c;
    }
    merge_sort_idx(score, ord, nc, 1);

    double wsum = 0;
    for (int r = 0; r < nc; r++) {
        int c = ord[r], node = camp[c];
        Assignment *a = &out->a[r];
        a->rank = r + 1; a->camp = node; a->depot = -1; a->score = score[c];

        int any = 0, best = -1; double bd = INF;
        for (int d = 0; d < nd; d++) {
            if (REACHABLE(dist[d][node])) any = 1;
            int sw = 0;
            for (int t = 0; t < NITEMS; t++) sw += stock[d][t] * ITEM_W[t];
            if (trucks[d] > 0 && sw >= 10 && dist[d][node] < bd) { bd = dist[d][node]; best = d; }
        }
        if (best < 0) {
            a->status = any ? 2 : 1;
            if (any) out->nostock++; else out->cutoff++;
            continue;
        }

        a->status = 0;
        a->depot = dep[best];
        a->dist_km = bd;
        a->eta_min = bd / 35.0 * 60.0;                    /* trucks average 35 km/h */
        a->path_len = path_nodes(g, dep[best], node, prev[best], a->path, MAXPATH);

        int wt[128], ty[128], ni = 0; double val[128]; char take[128];
        for (int t = 0; t < NITEMS; t++)
            for (int q = 0; q < stock[best][t] && ni < 128; q++) {
                wt[ni] = ITEM_W[t]; ty[ni] = t;
                val[ni] = ITEM_V[t] * g->need[node][t];
                ni++;
            }
        a->v_dp = knapsack01(ni, wt, val, cap, take);
        a->v_greedy = knapsack_greedy(ni, wt, val, cap, &a->v_frac);
        for (int i = 0; i < ni; i++) if (take[i]) { a->load[ty[i]]++; a->load_w += wt[i]; }
        for (int t = 0; t < NITEMS; t++) stock[best][t] -= a->load[t];
        trucks[best]--;

        out->served++;
        out->total_value += a->v_dp;
        out->weighted_eta += g->urgency[node] * a->eta_min;
        wsum += g->urgency[node];
    }
    out->weighted_eta = wsum > 0 ? out->weighted_eta / wsum : 0;

    for (int d = 0; d < nd; d++) { free(dist[d]); free(prev[d]); }
    free(dist); free(prev); free(stock);
}
