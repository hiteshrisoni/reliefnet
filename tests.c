/* Self-checking tests for every algorithm. Run: make test */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include "algos.h"

static int fails = 0, checks = 0;
#define CHECK(cond, msg) do { checks++; if (!(cond)) { fails++; printf("  FAIL: %s\n", msg); } } while (0)

static void test_shortest_paths(void) {
    printf("Dijkstra (heap) == Dijkstra (array) == Floyd-Warshall\n");
    for (unsigned seed = 1; seed <= 20; seed++) {
        int n = 40 + (int)seed * 5;
        Graph *g = scenario_generate(seed, n, 3, n / 4, 3, 0);
        if (seed % 2) graph_strike(g, seed, g->m / 5);          /* also test with closed roads */
        double *D = malloc((size_t)n * n * sizeof(double));
        floyd_warshall(g, D);
        double *d1 = malloc(n * sizeof(double)), *d2 = malloc(n * sizeof(double));
        int *p1 = malloc(n * sizeof(int)), *p2 = malloc(n * sizeof(int));
        int ok = 1;
        for (int s = 0; s < n && ok; s += 7) {
            dijkstra_heap(g, s, d1, p1);
            dijkstra_array(g, s, d2, p2);
            for (int v = 0; v < n; v++) {
                double fw = D[(size_t)s * n + v];
                if (REACHABLE(d1[v]) != REACHABLE(fw) || REACHABLE(d2[v]) != REACHABLE(fw)) { ok = 0; break; }
                if (REACHABLE(fw) && (fabs(d1[v] - fw) > 1e-6 || fabs(d2[v] - fw) > 1e-6)) { ok = 0; break; }
            }
        }
        CHECK(ok, "distances disagree between the three algorithms");
        free(D); free(d1); free(d2); free(p1); free(p2); graph_free(g);
    }
}

static void test_path_reconstruction(void) {
    printf("Path reconstruction sums to the reported distance\n");
    Graph *g = scenario_generate(7, 26, 3, 12, 3, 1);
    double d[26]; int pv[26], path[MAXPATH];
    dijkstra_heap(g, 0, d, pv);
    for (int t = 1; t < 26; t++) {
        int len = path_nodes(g, 0, t, pv, path, MAXPATH);
        CHECK(len >= 2 && path[0] == 0 && path[len - 1] == t, "path endpoints wrong");
        double sum = 0;
        for (int i = 0; i + 1 < len; i++) {
            double best = INF;
            for (int he = g->head[path[i]]; he != -1; he = g->nxt[he])
                if (half_to(g, he) == path[i + 1] && g->e[he >> 1].dist < best) best = g->e[he >> 1].dist;
            sum += best;
        }
        CHECK(fabs(sum - d[t]) < 1e-6, "path length != dijkstra distance");
    }
    graph_free(g);
}

static void test_kruskal(void) {
    printf("Kruskal repair reconnects the map at minimum cost\n");
    for (unsigned seed = 1; seed <= 30; seed++) {
        Graph *g = scenario_generate(seed, 30, 3, 10, 3, 0);
        graph_strike(g, seed, g->m / 3);
        int *ch = malloc((g->m + 1) * sizeof(int)); double cost; int before;
        int cnt = kruskal_repair(g, ch, &cost, &before);
        CHECK(cnt == before - 1, "should need exactly components-1 repairs");
        for (int i = 0; i < cnt; i++) g->e[ch[i]].blocked = 0;
        double D[30 * 30];
        floyd_warshall(g, D);
        int connected = 1;
        for (int i = 0; i < 30 * 30; i++) if (!REACHABLE(D[i])) connected = 0;
        CHECK(connected, "graph still disconnected after repairs");
        free(ch); graph_free(g);
    }
}

static void test_maxflow(void) {
    printf("Max flow respects capacities, demand and conservation\n");
    for (unsigned seed = 1; seed <= 20; seed++) {
        Graph *g = scenario_generate(seed, 26, 3, 12, 3, 1);
        if (seed % 2) graph_strike(g, seed, 6);
        int *ef = calloc(g->m, sizeof(int)), *cf = calloc(g->n, sizeof(int));
        char *cut = calloc(g->m, 1);
        int dem, sup;
        int total = maxflow_supply(g, 3, ef, cf, cut, &dem, &sup);
        int sumcamp = 0;
        for (int i = 0; i < g->n; i++) sumcamp += cf[i];
        CHECK(total == sumcamp, "flow out of depots != flow into camps");
        CHECK(total <= dem && total <= sup, "flow exceeds demand or supply");
        int capok = 1;
        for (int i = 0; i < g->m; i++) if (abs(ef[i]) > g->e[i].cap) capok = 0;
        CHECK(capok, "an edge carries more than its capacity");
        /* every open road in the min cut must be saturated in the cut direction */
        int satok = 1;
        for (int i = 0; i < g->m; i++)
            if (cut[i] == 1 && abs(ef[i]) != g->e[i].cap) satok = 0;
        CHECK(satok, "an open road in the min cut is not saturated");
        free(ef); free(cf); free(cut); graph_free(g);
    }
}

static void test_knapsack(void) {
    printf("Knapsack: greedy <= DP <= fractional bound, DP load fits\n");
    unsigned s = 5;
    for (int round = 0; round < 200; round++) {
        int n = 5 + round % 40, W = 50 + (round * 13) % 400;
        int *w = malloc(n * sizeof(int)); double *v = malloc(n * sizeof(double)); char *tk = malloc(n);
        for (int i = 0; i < n; i++) {
            s = s * 1664525u + 1013904223u; w[i] = 1 + (int)((s >> 8) % 40);
            s = s * 1664525u + 1013904223u; v[i] = 1 + (double)((s >> 8) % 100);
        }
        double dp = knapsack01(n, w, v, W, tk), fr, gr = knapsack_greedy(n, w, v, W, &fr);
        int wt = 0; double val = 0;
        for (int i = 0; i < n; i++) if (tk[i]) { wt += w[i]; val += v[i]; }
        CHECK(wt <= W, "DP overloaded the truck");
        CHECK(fabs(val - dp) < 1e-9, "DP value mismatch with chosen items");
        CHECK(gr <= dp + 1e-9, "greedy beat the optimum");
        CHECK(dp <= fr + 1e-9, "DP exceeded fractional upper bound");
        free(w); free(v); free(tk);
    }
}

static void test_sort(void) {
    printf("Merge sort is sorted and stable\n");
    int n = 5000; double *k = malloc(n * sizeof(double)); int *ix = malloc(n * sizeof(int));
    unsigned s = 3;
    for (int i = 0; i < n; i++) { s = s * 1664525u + 1013904223u; k[i] = (s >> 8) % 50; ix[i] = i; }
    merge_sort_idx(k, ix, n, 0);
    int ok = 1, stable = 1;
    for (int i = 1; i < n; i++) {
        if (k[ix[i - 1]] > k[ix[i]]) ok = 0;
        if (k[ix[i - 1]] == k[ix[i]] && ix[i - 1] > ix[i]) stable = 0;
    }
    CHECK(ok, "ascending order broken");
    CHECK(stable, "equal keys were reordered");
    merge_sort_idx(k, ix, n, 1);
    ok = 1;
    for (int i = 1; i < n; i++) if (k[ix[i - 1]] < k[ix[i]]) ok = 0;
    CHECK(ok, "descending order broken");
    free(k); free(ix);
}

static void test_planner(void) {
    printf("Dispatch planner: priorities, stock and capacity\n");
    Graph *g = scenario_generate(7, 26, 3, 12, 3, 1);
    Plan *p = malloc(sizeof *p);
    plan_dispatch(g, 500, 3, p);
    CHECK(p->n == 12, "expected 12 camps");
    CHECK(p->served + p->cutoff + p->nostock == p->n, "every camp needs a status");
    CHECK(p->served <= 9, "more trucks used than exist");
    int ok = 1;
    for (int i = 1; i < p->n; i++) if (p->a[i - 1].score < p->a[i].score) ok = 0;
    CHECK(ok, "camps are not in priority order");
    for (int i = 0; i < p->n; i++)
        if (p->a[i].status == 0) {
            CHECK(p->a[i].load_w <= 500, "truck overloaded");
            CHECK(p->a[i].v_dp + 1e-9 >= p->a[i].v_greedy, "DP worse than greedy");
        }
    graph_strike(g, 3, 10);
    plan_dispatch(g, 500, 3, p);
    CHECK(p->served + p->cutoff + p->nostock == p->n, "status counts after flood");
    free(p); graph_free(g);
}

int main(void) {
    test_shortest_paths();
    test_path_reconstruction();
    test_kruskal();
    test_maxflow();
    test_knapsack();
    test_sort();
    test_planner();
    printf("\n%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
