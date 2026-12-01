/*
 * ReliefNet - Disaster Relief Supply Management
 * DAA PBL: algorithm engine (pure C, no external libraries)
 *
 * Algorithms implemented here:
 *   1. Dijkstra (binary min-heap)     O((V+E) log V)
 *   2. Dijkstra (plain array)         O(V^2)
 *   3. Floyd-Warshall                 O(V^3)
 *   4. Kruskal MST + Union-Find       O(E log E)
 *   5. Edmonds-Karp max flow / min cut O(V E^2)
 *   6. 0/1 knapsack (DP)              O(n W)
 *   7. Greedy + fractional knapsack   O(n log n)
 *   8. Merge sort                     O(n log n)
 */
#ifndef ALGOS_H
#define ALGOS_H

#define NITEMS    8      /* relief item types                         */
#define MAXCAMPS  64     /* planner limit                             */
#define MAXPATH   64     /* longest route stored per assignment       */
#define INF       1e18
#define REACHABLE(d) ((d) < 1e17)

/* node types */
#define T_JUNCTION 0
#define T_DEPOT    1
#define T_CAMP     2

extern const char *ITEM_NAME[NITEMS];
extern const int   ITEM_W[NITEMS];   /* kg each        */
extern const int   ITEM_V[NITEMS];   /* base utility   */

typedef struct {
    int    u, v;
    double dist;      /* km                                   */
    int    cap;       /* tonnes / hour                        */
    int    blocked;   /* 1 = road closed by the disaster      */
    double repair;    /* cost (Rs lakh) to reopen             */
} Edge;

typedef struct {
    int n, m, mcap;
    double *x, *y;
    int    *type;
    char  (*name)[28];
    int    *pop, *urgency;          /* camps  */
    double (*need)[NITEMS];         /* camps: how badly each item is needed */
    int    *trucks;                 /* depots */
    int   (*stock)[NITEMS];         /* depots */
    Edge   *e;
    int    *head, *nxt;             /* adjacency, half-edge 2i: u->v, 2i+1: v->u */
} Graph;

/* ---------- graph ---------- */
Graph *graph_new(int n, int mcap);
void   graph_free(Graph *g);
int    graph_add_edge(Graph *g, int u, int v, double dist, int cap, double repair);
Graph *scenario_generate(unsigned seed, int n, int nd, int nc, int k, int named);
void   graph_strike(Graph *g, unsigned seed, int count);   /* block random roads */
int    graph_flood(Graph *g, unsigned seed, int pct, int landslides);  /* river flood + landslides */
void   graph_clear_blocks(Graph *g);
int    half_to(const Graph *g, int he);
int    half_from(const Graph *g, int he);

/* ---------- shortest paths ---------- */
void dijkstra_heap (const Graph *g, int src, double *dist, int *prev);
void dijkstra_array(const Graph *g, int src, double *dist, int *prev);
int  path_nodes(const Graph *g, int src, int dst, const int *prev, int *out, int maxlen);
void floyd_warshall(const Graph *g, double *D);            /* D is n*n */

/* ---------- spanning tree ---------- */
int kruskal_repair(const Graph *g, int *chosen, double *total_cost, int *comps_before);

/* ---------- flow ---------- */
/* returns max flow in tonnes/hour; fills edge_flow[m] (net u->v), camp_flow[n],
 * cut[m]: 0 = not in min cut, 1 = open road in the min cut, 2 = flooded road in the min cut */
int maxflow_supply(const Graph *g, int trucks_per_depot, int *edge_flow,
                   int *camp_flow, char *cut, int *demand, int *supply_cap);

/* ---------- knapsack ---------- */
double knapsack01(int n, const int *w, const double *v, int W, char *take);
double knapsack_greedy(int n, const int *w, const double *v, int W, double *frac_bound);

/* ---------- sorting ---------- */
void merge_sort_idx(const double *key, int *idx, int n, int descending);

/* ---------- dispatch planner ---------- */
typedef struct {
    int    rank, camp, depot;
    int    status;                 /* 0 served, 1 cut off, 2 no trucks/stock */
    double score, dist_km, eta_min;
    int    path[MAXPATH], path_len;
    int    load[NITEMS], load_w;
    double v_dp, v_greedy, v_frac;
} Assignment;

typedef struct {
    int        n, served, cutoff, nostock;
    double     total_value, weighted_eta;
    Assignment a[MAXCAMPS];
} Plan;

void plan_dispatch(const Graph *g, int cap_kg, int trucks_per_depot, Plan *out);

/* ---------- misc ---------- */
double now_us(void);

#endif
