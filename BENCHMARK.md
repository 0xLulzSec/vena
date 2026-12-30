# Benchmark — Vena vs FastAPI vs Express

Measured 2026-12-30 in the development VM. Numbers are what this
machine produced; they are not a claim about other hardware.

## Setup

- VM: 4 vCPU visible, ~8 GiB RAM, other agent work running in the
  background during measurement (results varied run to run).
- Vena: `example` app built with Blood 0.0.28
  (`blood build example`), 8 HTTP workers, SQLite DB actor
  (WAL), binary **2,155,888 bytes (~2.1 MB)** including SQLite.
- FastAPI 0.170.6 + uvicorn, 1 worker, Python 3.12.3, venv 33 MB.
- Express 5.3.0, Node v24.22.1, single process, `node_modules`
  4.1 MB (plus the Node runtime itself).
- Identical endpoints and response bodies on all three:
  `GET /api/health` (small JSON), `GET /` (small HTML page),
  `GET /api/notes` (SQLite list, 1 seeded row),
  `POST /api/notes` (SQLite insert + read-back, JSON body).
  Vena's example additionally runs security-header/CORS middleware,
  validation, a queue enqueue and channel publishes on POST; the
  baselines do the minimum equivalent work.
- Load: custom Python raw-socket generator (no wrk/hey/ab in the
  VM), 32 keep-alive connections, reconnecting every 90 requests
  (Vena closes a connection after 100), 3 s warmup + 3 × 10 s runs
  per endpoint. Table shows the **median** run. Zero errors in all
  recorded runs.

## Results (median of 3 × 10 s, 32 connections)

| Endpoint | Vena req/s | FastAPI req/s | Express req/s |
| --- | ---: | ---: | ---: |
| GET /api/health | 6,250 | 1,791 | 10,636 |
| GET / | 5,882 | 1,954 | 11,235 |
| GET /api/notes | 3,998 | 1,348 | 5,991 |
| POST /api/notes | 4,162 | 1,872 | 3,247 |

| Endpoint | Vena p50 / p99 (ms) | FastAPI p50 / p99 (ms) | Express p50 / p99 (ms) |
| --- | --- | --- | --- |
| GET /api/health | 0.42 / 294 | 16.7 / 46.9 | 2.27 / 15.4 |
| GET / | 0.45 / 290 | 15.2 / 44.8 | 2.13 / 15.6 |
| GET /api/notes | 0.75 / 474 | 23.0 / 48.3 | 4.53 / 15.3 |
| POST /api/notes | 0.83 / 417 | 15.6 / 28.4 | 9.13 / 28.4 |

RSS after the full run: Vena **17.7 MB**, FastAPI 49.6 MB,
Express 158 MB.

## Reading these numbers honestly

- Vena is ~2.2–3.5× FastAPI (single uvicorn worker) on throughput
  and far lower on median latency and memory, in one 2.1 MB binary.
- Express (single Node process) beats Vena on GET throughput in
  this setup; Vena beats Express on POST /api/notes and on median
  latency everywhere.
- Vena's **p99 was bad under 32 connections** (290–474 ms) while
  p50 stayed sub-millisecond. Root cause found and fixed the same
  day (see "Tail-latency fix" below): a worker pinned a keep-alive
  connection for its whole lifetime, so queued connections waited
  for a worker to finish up to 100 requests elsewhere. The table
  above predates the fix; re-measure before quoting p99 from it.
- The load generator is Python threads on the same VM; at these
  rates it also consumes CPU, so absolute numbers are a floor for
  all three, not a ceiling measurement.
- FastAPI with multiple uvicorn workers and Express with cluster
  mode would scale further; they were measured in their default
  single-process shape, as was Vena (one process, 8 workers).
- Other Blood frameworks (Artery, Bloodline, Vein, aorte) were
  **not measured** — fetching and running each was out of scope
  for this pass.

## Tail-latency fix (2026-12-30, after the table above)

Diagnosis: with 8 workers and 32 keep-alive connections, 24
connections sat in the accept queue while each worker served one
connection for up to 100 requests. The first request on a queued
connection waited ~300 ms — exactly the p99 tail (p95 stayed
~2 ms). Sequentially-arriving idle keep-alive connections also
pinned every worker in `recv`, starving fresh connections
indefinitely.

Fix in `vena-http`: connections are handed back to the worker
queue after every request (FIFO round-robin), workers `poll`
10 ms for readability instead of blocking in `recv` on an idle
socket, head+body go out in one write, the accept queue cap rose
from `workers*16` to at least 256, and the per-request access log
became `ServeConfig.access_log` (default on; it was measured not
to be the cause).

Before/after on `GET /api/health`, 32 keep-alive connections,
10 s runs interleaved old/new binary, same VM:

| Load client | Before req/s | Before p50/p99 | After req/s | After p50/p99 |
| --- | ---: | --- | ---: | --- |
| Python threads (as above) | ~5,500 | 0.70 / ~330 ms | ~6,300 | 2.5 / ~52 ms |
| Python asyncio | ~8,200 | 0.71 / ~227 ms | ~10,900 | 2.4 / ~16 ms |

p50 rises under saturation because queueing is now shared fairly
instead of concentrated on queued connections; throughput rises
with it. The threaded client's own CPU (105% of a core, against a
~1.5-CPU VM quota shared with the server) inflates its p99 for
every framework; the asyncio client is the cleaner tail measure.
At 8 connections (asyncio): p99 3.97 → 1.4–2.8 ms. A fresh
request behind 40 idle keep-alive connections now answers in
~41 ms instead of never. Remaining known tail: occasional
~50 ms maxima under load on this shared VM, and a client that
drips a partial request can still pin a worker in `recv`.

## Reproduce

Build the example (`blood build example -o vena-example`), run it
with `PORT`/`DB_PATH`, and drive the four endpoints above with any
keep-alive load tool at 32 connections. Baseline apps were minimal
FastAPI/Express equivalents of the same routes over SQLite (WAL).

## Re-measure after tail-latency fix (2026-12-30/31, Vena only)

Same setup (example app, 32 keep-alive connections, 3 s warmup +
3 x 10 s, median), load generator on the same VM, machine load
average ~5 at start. FastAPI/Express were not re-measured in this
pass (an earlier same-day attempt was contaminated by parallel
builds; its numbers are not quoted). Zero errors.

| Endpoint | Vena req/s | p50 / p99 (ms) |
| --- | ---: | --- |
| GET /api/health | 12,976 | 0.94 / 55.5 |
| GET / | 15,782 | 0.84 / 49.0 |
| GET /api/notes | 8,535 | 1.30 / 62.1 |
| POST /api/notes | 12,088 | 1.29 / 44.7 |

RSS after the run: 37.6 MB (notes table grew during POST runs).
p99 fell from 290-474 ms (pre-fix table above) to 45-62 ms.
Absolute throughput is not directly comparable with the first
table: machine load and access-log state differed. The p99
improvement direction is the claim; re-measure all three
frameworks on an idle machine before quoting a new comparison.
