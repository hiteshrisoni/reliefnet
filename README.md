# ReliefNet: Disaster Relief Supply Management

A DAA (Design and Analysis of Algorithms) PBL project. A river floods a district, roads close, and a few trucks
must reach twelve relief camps. ReliefNet decides **who gets a truck first, which route it takes, what goes on
it, how much can reach the camps, which roads to reopen, and where to build a new staging base.**

All the algorithms are written from scratch in C (no libraries). A small C web server exposes them to a live
dashboard that runs in your browser.

![Dispatch after a flood](docs/screenshots/2-flood-knapsack-detail.png)

## Run it on Windows

1. Install a C compiler once (skip if you already have `gcc`):
   `winget install BrechtSanders.WinLibs.POSIX.UCRT`, then open a **new** terminal.
   Dev-C++ and Code::Blocks already include one; use their terminal.
2. Double-click **`run.bat`**. It builds the program, starts the server and opens
   <http://localhost:8080>.
3. Double-click **`test.bat`** to run the algorithm self-tests.

No compiler script? Build by hand from this folder:

```
gcc -O2 -o relief.exe src\main.c src\algos.c -lws2_32 -lm
relief.exe
```

On Linux or macOS: `make run`, then open <http://localhost:8080>. `make test` runs the tests.

The server listens on `127.0.0.1` only, so nobody else on your network can reach it.

## What to try

| Do this | What you see |
|---|---|
| Open the page | Nine trucks (3 depots × 3) head for the nine highest-priority camps. Three camps wait. |
| Click **Flood the river** | A river closes most roads that cross it. Camps get cut off. |
| Click a camp, then read the load table | The knapsack-optimal truck load, compared with greedy loading and the theoretical upper bound. |
| **Flow** tab | Max flow in tonnes per hour, and the roads that form the minimum cut. |
| **Repairs** tab, then **Reopen the recommended road** | Kruskal picks the cheapest roads that reconnect the map. Watch camps get reached again. |
| **Staging** tab | Floyd–Warshall finds the junction where a new base cuts travel the most. |
| **Routes** tab, click two places | Fastest route, with heap versus array Dijkstra timed live. |
| **Speed** tab | Every algorithm timed on maps from 100 to 600 places. |
| Click any road | Close or reopen it by hand and watch the plan update. |

Use the two sliders to change truck capacity and trucks per depot.

## The algorithms

| Algorithm | Used for | Time |
|---|---|---|
| Merge sort | Rank camps by urgency | O(n log n) |
| Dijkstra, binary heap (and plain array for comparison) | Fastest route from each depot | O((V+E) log V) and O(V²) |
| Knapsack, dynamic programming | Best load for one truck | O(n·W) |
| Greedy and fractional knapsack | Baseline and upper bound for the load | O(n log n) |
| Edmonds–Karp max flow and min cut | Tonnes per hour that can arrive, and the bottleneck roads | O(V·E²) |
| Kruskal with Union-Find | Cheapest roads to reopen | O(E log E) |
| Floyd–Warshall | Best new staging base | O(V³) |

`docs/BLUEPRINT.md` explains each one, why it was chosen, and includes viva questions with answers.
`docs/DEMO_SCRIPT.md` is a five-minute hackathon pitch.

## Project layout

```
src/algos.h, src/algos.c   every algorithm, plus the scenario generator and dispatch planner
src/main.c                 HTTP server and JSON API (Windows and Linux)
src/tests.c                self-checking tests (1,036 checks)
web/index.html             the dashboard (one file, no internet needed)
docs/                      blueprint, demo script, screenshots
build.bat run.bat test.bat Windows helpers
Makefile                   Linux and macOS
```

## API

All endpoints are `GET` and return JSON.

| Endpoint | Purpose |
|---|---|
| `/api/state` | Map, camps, depots, stock, roads |
| `/api/dispatch?cap=500&trucks=3` | Full dispatch plan |
| `/api/flow?trucks=3` | Max flow and min cut |
| `/api/repair` | Kruskal repair plan |
| `/api/hub` | Best staging junction |
| `/api/path?src=0&dst=5` | Shortest route, heap and array timings |
| `/api/bench` | Benchmark across map sizes |
| `/api/strike?seed=11` | Flood the river (the same seed gives the same flood) |
| `/api/toggle?edge=3`, `/api/clear`, `/api/new?seed=5` | Close or reopen a road, reopen all, new map |

## Troubleshooting

- **"Could not listen on port 8080"**: it is already running. Close the other window or use `relief.exe --port 8081`.
- **Blank or "Cannot reach the server"**: start with `run.bat` and keep its window open.
- **"web/index.html not found"**: run the program from the project folder, or pass `--web <folder>`.
- **Every number changed**: the *Flood the river* button uses a random seed. For a repeatable demo, open
  `http://localhost:8080/api/strike?seed=11` once, then go back to the dashboard and reload.
