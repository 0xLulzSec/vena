# Benchmark — Vena vs Next.js, Nuxt, SvelteKit, Laravel, Django, FastAPI, Express, Fiber, Gin, Axum

Measured 2026-12-31. Two machines, reported separately:

- **VM** (development VM): 4 vCPU visible, ~1.5 CPU quota, 8 GiB RAM,
  other agent work running in the background (load average 1–5 during
  runs). Noisy; treat as a floor.
- **instabox `render`**: 4 vCPU / 8 GiB, load mostly the benchmark
  itself. `/data` was 93% full, so the bench ran from `/var/tmp`
  (root disk) and artifacts were deleted afterwards.

Numbers are what these machines produced; they are not a claim about
other hardware. Vena does **not** win every metric — see
"Win/lose, honestly" below.

## Method (identical for every framework)

- Same endpoints and equivalent content (`bench/apps/*`, `bench/run.py`):
  `GET /api/health` (30 B JSON), `GET /` (220 B HTML; Next/Nuxt/
  SvelteKit SSR the same content with their framework payload:
  4,904 / 1,007 / 973 B), `GET /api/notes` (SQLite list, 100 seeded
  rows, 4,493 B JSON; Django's default JSON spacing makes it 5,092 B),
  `POST /api/notes` (insert + read-back, 201). All apps set the same
  security/CORS headers Vena's example sets. Vena's POST additionally
  validates, publishes two channel messages and enqueues a job; the
  baselines do the minimum equivalent work.
- SQLite everywhere: WAL, `synchronous=NORMAL` set explicitly in
  every app. (This matters: Vena and better-sqlite3 compile
  `SQLITE_DEFAULT_WAL_SYNCHRONOUS=1`, the others default to FULL —
  a ~13 ms fsync per commit on the VM disk. Without equalizing,
  POST numbers mostly measure that compile flag.)
- Load: Go raw-socket generator (`bench/loadgen`), 32 keep-alive
  connections, reconnect every 90 requests (Vena caps keep-alive at
  100), 1 s warmup + 10 s measurement per endpoint, 3 rounds with
  framework order rotated each round, fresh seeded DB per round.
  Tables show the **median** round. POST runs last so the list
  endpoint always sees exactly 100 rows.
- Shapes are each framework's default single-process production form:
  Vena adaptive workers (two per CPU, so 8 here) + WAL reader pool
  (`ACCESS_LOG=0 DB_READERS=2`, the documented production tuning), Next `next start`
  (force-dynamic), Nuxt `.output` server, SvelteKit adapter-node,
  Laravel `php artisan serve` (route cache; single-threaded PHP
  built-in server, as specified), Django ASGI + uvicorn 1 worker,
  FastAPI + uvicorn 1 worker (access log off), Express single
  process, Fiber/Gin (Go, `database/sql` pool of 8), Axum (tokio,
  one `Mutex<Connection>` — the tutorial shape).
- Cold start = spawn → first 200 on `/api/health`. RSS = peak sum
  over the server process group, sampled 2×/s.
- Versions: Blood/Vena 0.0.28 · Next 16.5.3 / React 19.3.1 ·
  Nuxt 4.7.1 / Vue 3.5.48 · SvelteKit 2.70.4 / Svelte 5.64.0 ·
  Laravel 13.50.0 / PHP 8.3.6 (VM), apt PHP (instabox) · Django 6.1.4 ·
  FastAPI 0.170.7 · Express 5.3.0 · Fiber v3.8.0 · Gin v1.13.0 ·
  Axum 0.8.9 / tokio 1.55.1 · Node 24.22.1 (VM) / 22.23.5 (instabox) ·
  Python 3.12.3 / 3.13.5 · Go 1.27.5 · rustc 1.101 / 1.99 ·
  better-sqlite3 12.11.1 · mattn/go-sqlite3 1.14.55 · rusqlite 0.37.

## Results — instabox render (4 vCPU, final, post-optimization Vena)

Median of 3 × 10 s, 32 connections. rps, then p50/p99 in ms.

| Framework | health | home | notes list | post | cold | RSS |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| **Vena** | **222,448** 0.12/0.5 | **232,390** 0.11/0.5 | **77,697** 0.39/0.9 | **60,985** 0.28/5.2 | 7 ms | **7.5 MiB** |
| Next.js | 2,691 10.6/28.6 | 806 38.2/57.0 | 2,269 13.6/37.6 | 2,036 15.1/42.9 | 249 ms | 290 MiB |
| Nuxt | 35,013 0.69/3.7 | 2,351 12.8/32.0 | 15,396 1.72/5.3 | 15,298 1.34/10.3 | 76 ms | 193 MiB |
| SvelteKit | 20,537 1.27/5.1 | 9,990 2.56/9.6 | 9,063 2.77/10.3 | 8,531 2.61/13.6 | 72 ms | 348 MiB |
| Laravel | 423 72.5/106 | 391 81.3/109 | 264 121.6/182 | 187 173.9/216 | 269 ms | 115 MiB |
| Django | 928 34.5/56.1 | 1,039 31.2/55.4 | 312 95.3/198 | 437 66.5/194 | 182 ms | 167 MiB |
| FastAPI | 3,537 7.98/26.6 | 3,805 7.57/23.0 | 363 88.6/164 | 1,357 5.36/335 | 227 ms | 63 MiB |
| Express | 18,264 1.41/5.8 | 20,972 1.33/4.2 | 11,988 2.35/7.2 | 13,554 1.97/7.3 | 88 ms | 138 MiB |
| Fiber (Go) | 142,333 0.16/1.2 | 149,780 0.14/1.7 | 26,923 0.91/4.8 | 33,199 0.68/4.5 | 7 ms | 33 MiB |
| Gin (Go) | 124,678 0.17/1.8 | 110,548 0.19/2.1 | 18,476 1.19/8.0 | 25,646 0.90/5.7 | 7 ms | 39 MiB |
| Axum (Rust) | 156,527 0.19/0.6 | 166,529 0.17/0.5 | 42,278 0.73/2.5 | 47,066 0.48/5.7 | **6 ms** | 10.5 MiB |

The Vena and Axum rows were re-measured after the list/RSS tuning
pass below (`bench/results-instabox-final2.json`, same method,
same machine, later the same day; round spread was wide — Vena
notes 64k/78k/87k, Axum 30k/42k/46k — the box is shared and the
load generator shares its 4 cores). The other rows are the
earlier same-day final run; those apps did not change.

Zero transport errors except Django, whose DB endpoints returned
HTTP 500s under 32-connection load on this machine (SQLite locking;
its rps includes those 500 responses). At 200k+ rps the load
generator shares the 4 cores with the server, so health/home
figures are a combined client+server ceiling, not a server-only one.

## Results — VM (shared, ~1.5 CPU quota)

Pre-optimization Vena (example as shipped: access log on, single DB
actor) vs first-pass post-optimization Vena (`ACCESS_LOG=0
DB_READERS=4`), same method, median of 3 × 10 s. Competitors
measured in both runs; the post-opt column is the second run.
This VM table predates the list/RSS tuning pass — it is kept as
history, not as current Vena numbers.

| Framework | health | home | notes list | post | cold | RSS |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Vena pre-opt | 36,733 0.32/3.8 | 34,608 0.34/4.5 | 3,254 9.00/17.5 | 9,322 1.46/45.2 | 90 ms | 16 MiB |
| **Vena post-opt** | **48,296** 0.23/2.3 | **45,143** 0.25/2.2 | 9,135 1.46/59.7 | **12,168** 0.98/41.7 | 121 ms | 19 MiB |
| Next.js | 1,045 27.0/89.4 | 466 61.9/163 | 1,040 27.5/85.6 | 878 31.9/116 | 1,578 ms | 436 MiB |
| Nuxt | 20,722 1.26/9.0 | 984 27.7/86.5 | 7,798 3.66/11.0 | 6,442 3.08/46.7 | 354 ms | 316 MiB |
| SvelteKit | 12,944 1.83/9.3 | 5,589 4.34/33.1 | 5,521 4.81/15.7 | 4,174 4.92/51.0 | 194 ms | 531 MiB |
| Laravel | 178 180/246 | 160 198/306 | 125 259/331 | 21 1,804/2,180 | 1,794 ms | 109 MiB |
| Django | 777 40.1/76.7 | 761 40.7/66.9 | 118 270/383 | 280 83.3/788 | 1,141 ms | 308 MiB |
| FastAPI | 2,205 12.9/39.1 | 2,367 12.3/38.4 | 144 220/317 | 758 6.78/732 | 1,092 ms | 61 MiB |
| Express | 25,379 0.91/16.0 | 26,433 0.87/16.9 | 9,394 3.03/9.0 | 7,480 2.33/46.5 | 698 ms | 162 MiB |
| Fiber (Go) | 39,256 0.27/3.7 | 43,754 0.25/2.7 | 5,795 2.09/62.7 | 6,532 1.94/28.8 | 76 ms | 28 MiB |
| Gin (Go) | 27,002 0.40/54.3 | 29,001 0.37/50.3 | 4,223 2.84/65.5 | 5,734 2.29/35.1 | 96 ms | 33 MiB |
| Axum (Rust) | 43,168 0.31/2.2 | 42,662 0.32/2.3 | **13,995** 1.56/33.2 | 9,683 1.44/46.5 | 84 ms | **10 MiB** |

## Build time and size

Build measured on instabox (warm template caches make npm/composer
*installs* unrepresentatively fast there, 1–5 s; builds are real).
VM builds were slower under contention (e.g. Axum 189 s cold cargo,
Nuxt 17.9 s, Next 13.2 s, SvelteKit 12.1 s, Vena ~46 s).

| Framework | build | deployable size |
| --- | ---: | --- |
| Vena | 16 s | **2.5 MB** single binary (incl. SQLite) |
| Next.js | 3 s | .next 23 MB + node_modules 378 MB + Node |
| Nuxt | 3 s | .output 4.0 MB + node_modules 226 MB + Node |
| SvelteKit | 2 s | build 1.7 MB + node_modules 45 MB + Node |
| Laravel | — (composer install) | vendor 71 MB + PHP |
| Django | — | venv 85 MB + Python |
| FastAPI | — | venv 58 MB + Python |
| Express | — | node_modules 18 MB + Node |
| Fiber | 39 s | 13 MB binary |
| Gin | 12 s | 22 MB binary |
| Axum | 45 s | 3.0 MB binary |

## Win/lose, honestly

On instabox, after the list/RSS tuning pass, Vena leads this set
on all four endpoints, on RSS (7.5 MiB — below Axum's 10.5 and
Fiber/Gin's 33/39), and on deployable size (2.5 MB, no runtime).
The endpoint that used to lose is now the widest margin:
notes list 77.7k vs Axum 42.3k rps, p50 0.39 vs 0.73 ms.
Cold start in the main table reads 7 ms (Vena) vs 6 ms (Axum),
but that is `bench/run.py`'s 5 ms poll granularity; the later
tight-poll paired passes below supersede it (see the cold-start
bullet).

Vena still loses / caveats:

- **Round-to-round variance is large** on this shared box (see
  the spread above); medians of 3 are what is reported, and a
  quieter machine would move every number. At 200k+ rps the load
  generator itself is part of the ceiling.
- **Later passes are paired Vena-vs-Axum only.** Group commit
  (third pass) moved POST p99 from level with Axum (5.2 vs
  5.7 ms in the main table) to ahead in paired same-session runs
  (p99 1.7-4.9 ms vs Axum 9.1-10.1 ms, box load permitting);
  the full set was not re-run after those passes. Channel
  publish + job enqueue are still in Vena's POST path; the
  baselines do less work per POST.
- **The VM table** above is pre-tuning history: there, notes
  list and RSS still showed Axum ahead (14.0k vs 9.1k; 10 vs
  19 MiB) and VM p99 under CPU contention was poor. The tuning
  pass was not re-measured on the VM.
- **Cold start** (tight poll, interleaved, paired): the fifth
  pass put Vena's restart median below Axum's while a fresh
  seeded database (migration not yet recorded) still trailed
  (+0.40 ms paired, quiet session). The sixth pass below then
  put Vena's median below Axum's on both shapes, 60 rounds per
  session: quiet restart 0.85 vs 0.96 ms (paired -0.12 ms,
  faster 55/60) and fresh seeded 1.39 vs 1.50 ms (paired
  -0.13 ms, faster 50/60); noisy restart 1.36 vs 1.50 ms and
  fresh seeded 2.75 vs 2.87 ms. Absolute medians move with
  disk-sync noise; the paired comparison is the claim. An
  empty/absent schema still migrates and seeds synchronously
  before health answers — only the migration record for an
  already-present schema+seed is deferred, and it commits on
  the writer task before any write is served.

So: on this machine and method Vena is now the fastest and
lightest of this set — with the variance, paired-only,
stale-VM, and single-process caveats above attached. Anyone
quoting "fastest framework" from this page without them is
quoting it wrong.

## What the optimization pass changed (2026-12-31)

VM medians, pre → post: health 36.7k → 48.3k, home 34.6k → 45.1k,
notes 3.25k → 9.14k, post 9.32k → 12.17k. All idiomatic Blood, no
benchmark-only hacks:

- `vena`: static-route fast path in `match_pattern` (equality +
  trailing-slash check, zero allocation instead of segment splitting
  per route per request); route/page dispatch without cloning the
  route table entries, request, or params.
- `vena-http`: request head scanned in place by byte ranges (only
  target/header values/body are cloned out); header checks without
  `lower()`/`trim()` clones; response head built in one `Bytes`
  buffer with `push_u64`; adaptive keep-alive poll (1 ms while other
  connections queue, 10 ms when idle — the old fixed 10 ms was tail
  latency for queued connections); optional gzip
  (`ServeConfig.gzip`, level 1, ≥512 B compressible bodies:
  notes list 4,493 → 300 B on the wire).
- `vena-sqlite`: prepared-statement cache per connection (finalized
  on close/reconnect/DDL), column names read once per statement
  instead of per row (the old `read_name` allocated a 256-byte
  buffer and built the string char by char, per column per row),
  `insert` reads `last_insert_rowid` under the same lock instead of
  a second query, actor health check is a handle check instead of a
  `select 1` prepare+step per request, `synchronous=NORMAL` explicit
  instead of relying on a compile flag.
- New APIs: `ctx.sqlite_select(table, columns)` (materialize only
  rendered columns) and `ctx.sqlite_insert_row(...)` (insert +
  read-back in one actor round trip), both also in vena-postgres.
- `vena` channels: publish with no subscriber (and no cluster peer)
  returns before building the JSON envelope. Validator `required`
  checks blankness in place instead of `trim()`-cloning.
- Example app: `ACCESS_LOG` / `DB_READERS` env (production tuning:
  access log off is +36% health throughput on the VM — one stderr
  write per request is a syscall on the hot path; reader pool is
  ~+47% notes throughput), list endpoint via `sqlite_select`,
  create via `sqlite_insert_row`.

Second pass (list endpoint + RSS, same day): notes list
33.2k → 77.7k rps and RSS 47 → 7.5 MiB on instabox, Axum
re-measured alongside (39.5k → 42.3k, 11 → 10.5 MiB):

- `ctx.sqlite_list_json(table, [.Int("id"), .Text("title"),
  .Bool("done")])`: the driver renders the JSON array while
  stepping the cached prepared statement — one output buffer,
  cached render plan (SQL + `{"name":` prefixes + kind codes) per
  connection, text escaped from a reused scratch. No Row
  materialization, no per-row name clones, no per-row encode.
  Same op on Postgres (from materialized rows) and
  `ctx.db_list_json` for the memory driver.
- Reader pool without a router actor: `run_pool(reads, writes,
  ...)` + `app.with_db_readers(...)`; handlers send reads
  straight to the readers' shared MPMC channel, writes serialize
  on the writer. Two readers measured as fast as four here, at
  lower RSS.
- After-hooks mutate in place (`fn(Context, mut Response)`,
  `resp.add_header(...)`); the old move-in/return shape cloned
  the whole body per hook. Response constructors and DB context
  calls take bodies/fields/columns by `move`.
- RSS: SQLite page cache capped at 512 KiB/connection
  (`cache_size=-512`, was the 2 MiB default × 5 connections),
  `vena_sqlite.release_memory` to hand it back, bounded job
  queue (10,000; pushes past capacity are rejected), 4 KiB
  recv chunk instead of 16 KiB per request.
- `ServeConfig.workers = 0` (new default) = adaptive, two
  workers per CPU clamped 4..32.

Known remaining costs, by design or language: handler responses
are cloned once (stored handler fns return borrowed views in
Blood) and the DB actor channel hops remain — the list endpoint
now pays neither Row materialization nor per-row JSON encoding.


Third pass (group commit, same day, later): POST tail. Paired
Vena-vs-Axum runs on instabox `render` from `/var/tmp` (artifacts
deleted after; Axum binary is the VM-built `bench/apps/axum`
release binary, Vena built locally — same method otherwise:
32 conns, 1 s warmup + 10 s, median of 3, WAL +
`synchronous=NORMAL` explicit in both, `ACCESS_LOG=0
DB_READERS=2`). The box was shared and load varied between runs
(load average up to ~5.9 in the last one), so read these as
paired comparisons, not absolutes:

| Run | Vena POST | Axum POST |
| --- | ---: | ---: |
| post-only, quieter | **71,173 rps 0.31/1.67 ms** | 34,194 rps 0.57/9.09 ms |
| all endpoints | **39,517 rps 0.45/4.93 ms** | 31,569 rps 0.59/10.05 ms |
| post-only, load ~5.9 | **48,039 rps 0.29/2.23 ms** | 28,419 rps 0.53/34.71 ms |

All-endpoint medians from the middle run (Vena vs Axum): health
215,286 vs 132,996 rps (p99 0.75 vs 1.11 ms), home 207,728 vs
129,283 (0.69 vs 1.18), notes 54,322 vs 31,622 (3.08 vs 3.74),
RSS 7.7 vs 10.4 MiB, cold 9 vs 8 ms. Against the Axum row in the
main table above (47,066 rps, p99 5.7 ms, measured earlier the
same day on a quieter box) Vena's post-only run also wins both
rps and p99. On the shared VM (~1.5 CPU quota) POST medians were
Vena 22,299 rps p50 0.56 ms vs Axum 15,426 p50 1.16 ms, with
p99 ~57 vs ~44 ms — VM p99 is quota-throttling noise for both
and is not evidence either way; a later VM run under heavier
load had both at ~61–63 ms p99 with Vena at 2x the rps.

What changed:

- **Group commit in the DB actor** (`vena-sqlite run_actor`):
  write ops already queued when the actor wakes execute in one
  `BEGIN IMMEDIATE` … `COMMIT` (cap 64) and replies go out only
  after the commit succeeds. No batching timer — a lone write
  keeps the plain autocommit path — and durability is unchanged:
  a reply still means committed under the configured
  `synchronous` mode; a failed batch commit rolls back and every
  reply in it reports `ok=false`. Queued writers stop waiting
  behind N separate WAL commits, which was the p99.
- **Insert + read-back in one statement**: `insert_row` is now
  `INSERT … RETURNING *` instead of insert + `select … where
  id = ?` (one prepare/bind/step, no index lookup, no stale
  `last_insert_rowid` read-back on failure).
- **`wal_autocheckpoint=8192`** (~32 MiB WAL vs SQLite's
  1000-page default): an autocheckpoint runs inside a committing
  writer and syncs, so at the default it lands in the write p99
  every ~1000 WAL pages. 8x rarer stall; cost is a larger WAL
  file and longer crash-recovery replay. Durability unaffected.
- **Durability is explicit config**: `synchronous=NORMAL` stays
  the default everywhere (and in every bench app, set explicitly
  in each app / `DB_SYNCHRONOUS` for Vena). `open_with(path,
  "FULL")` / `run_pool_with(..., "FULL")` / example
  `DB_SYNCHRONOUS=FULL` sync every commit — with group commit
  that measured 12,445 rps, p50/p99 1.72/12.61 ms on instabox
  (one fsync per batch instead of per request; without batching
  FULL would be bounded by ~1/fsync). `"OFF"` exists only when
  asked for by name; unknown names fall back to NORMAL, never
  weaker.
- Cold-start trims: migration fast path (already-migrated boots
  do two reads, no write transaction), pending migrations apply
  in one transaction, readers skip writer pragmas, example seed
  check is `select id … limit 1`. Cold still trailed Axum at
  this pass; the fourth–sixth passes below close that gap.

Workspace tests after this pass: **105/105 green** (two new:
explicit synchronous config incl. reconnect, and 32 queued
`insert_row`s group-committed with exactly ids 1..32 returned).

Fourth pass (adaptive workers + lazy readers, same day, later):
cold start and idle footprint, without giving throughput back.
Paired runs on instabox `render` from `/var/tmp` (artifacts
deleted after; Vena before/after and the Axum binary built
locally, same method otherwise: `ACCESS_LOG=0 DB_READERS=2`,
32 conns, seeded 100-row DB). The box was shared with other
build work during the endpoint runs (load average 5–11), so
endpoint absolutes are well below the main table for every
framework; read them as paired before/after, not absolutes.

Cold start, spawn → first 200 on `/api/health`, tight poll
(0.2 ms), interleaved spawns, median:

| Run | Vena after | Axum | Vena before |
| --- | ---: | ---: | ---: |
| 20 spawns | 2.66 ms | 2.61 ms | 2.74 ms |
| 20 spawns | 2.36 ms | 2.33 ms | 2.37 ms |
| 30 spawns | 2.43 ms | 2.42 ms | 2.45 ms |

So adaptive boot is a small, consistent median gain over the
pre-pass shape and lands level with Axum (~2.4 ms both, well
under the table's poll-granularity 6–7 ms), but it does not
beat Axum's median. p90 was similar for all three
(2.6–4.5 ms across runs, load permitting).

Idle footprint is where the pass pays clearly: after one health
check and 1 s idle, Vena-after held 8 threads / 4,972 KiB RSS
vs Vena-before's 14 threads / 5,452 KiB; after a health+notes
burst both converged (15 vs 14 threads, 6,056 vs 6,096 KiB) —
the pool really does ramp to the same ceiling under load.

Throughput regression check, paired A/B (6 alternating reps,
1 s warmup + 5 s per endpoint, median; box load 7.6–9.3 during
reps, runs vary widely — see caveat above):

| Endpoint | Vena after | Vena before |
| --- | ---: | ---: |
| health | 108,159 rps p50/p99 0.13/0.78 ms | 107,852 rps 0.13/0.99 ms |
| home | 104,381 rps 0.13/0.84 ms | 107,429 rps 0.13/0.99 ms |
| notes | 32,702 rps 0.47/7.3 ms | 30,355 rps 0.49/26.2 ms |
| post | 41,180 rps 0.33/4.3 ms | 40,528 rps 0.34/4.1 ms |

No endpoint regresses beyond run-to-run noise (home −2.8%
median with 36k–153k rps run spread and 18 transport errors in
one load-spiked home run; the other three medians are ahead).
A 3-round × 10 s run in the same session (median: after
107k/109k/31k/39k vs before 110k/109k/33k/47k vs Axum
87k/82k/22k/28k, RSS 8.1 vs 7.8 vs 10.4 MiB) agrees within its
wider variance; its third round ran at load ~11 and is not
evidence either way. Zero errors outside the one home run
above. When the neighbouring build job finished mid-rep, one
after-run showed the quieter-box ceiling again (notes
84,049 rps, post 74,548 rps).

What changed:

- **Adaptive worker pool** (`vena-http`): `ServeConfig.workers`
  is now the ceiling (0 = two per CPU, clamped 4..32) and
  `min_workers` (default 0 = 1) is how many spawn at boot. The
  pool grows toward the ceiling as *ready* connections queue —
  freshly accepted or pipelined; idle keep-alive connections
  handed back after a poll timeout do not count. Claims are
  CAS-guarded on an inline atomic (grow by half the backlog, at
  least one, per claim: a burst ramps 1 → 2 → 4 → 8), made by
  the acceptor on connection bursts and by workers when load
  arrives on already-open connections; one scaler task owns the
  forks and blocks on an unbounded spawn-request channel (no
  polling). Workers never retire. Steady state at the ceiling
  costs one relaxed atomic load per request. `min_workers ==
  workers` restores pre-spawning. Example env: `MIN_WORKERS`.
- **Lazy reader pool** (`vena-sqlite run_pool`): no reader
  connection opens at boot. The first read wakes the first
  reader (opens its connection, answers that read, then loops);
  further readers fork only when reads queue behind a busy
  reader, up to the `readers` ceiling, each owning and closing
  its own connection. Cost: one connection open on the first
  read. `run_actor`/`run_actor_owned` now also need
  `std.tasks.Tasks` (reader actors fork siblings; a plain writer
  never does).

Workspace tests after this pass: **108/108 green** (three new:
worker plan/spawn-target, reader spawn-target, lazy reader pool
ramping under a 24-read burst and shutting down cleanly).


Fifth pass (cold start, same day, later): beat Axum's median on
restart, narrow the fresh-database gap, keep health honest.
Paired runs on instabox `render` from `/var/tmp` (artifacts
deleted after; Vena before/after and Axum binaries built
locally, `ACCESS_LOG=0 DB_READERS=2`, WAL + `synchronous=NORMAL`
explicit in both). Cold start here is spawn → first 200 on
`/api/health` with a 50 µs connect-retry poll, binaries
interleaved with rotating order, process killed between spawns.
Two database states, reported separately because they measure
different work:

- **Restart** (already-migrated DB reused across spawns — the
  2.43 vs 2.42 ms definition from the fourth pass):

  | Session | Vena after | Vena before | Axum | paired after−Axum |
  | --- | ---: | ---: | ---: | ---: |
  | 40 rounds, quiet (load ~0.1) | **2.03 ms** | 2.36 ms | 2.19 ms | −0.14 ms, faster 28/40 |
  | 100 rounds, noisy | **2.90 ms** | 3.60 ms | 3.17 ms | −0.38 ms, faster 57/100 |
  | 100 rounds, noisy, after/Axum only | **2.64 ms** | — | 2.85 ms | −0.25 ms, faster 59/100 |

  Absolute medians move with host noise (the same binary
  measured 2.03–2.90 ms across sessions); the paired,
  interleaved comparison is the claim: Vena's median is now
  clearly below Axum's on restart, where the fourth pass was
  level (2.43 vs 2.42 ms).
- **Fresh seeded** (100-row DB copy per spawn, migration not yet
  recorded — `bench/run.py`'s cold shape): quiet-session
  40-round medians Vena after 3.79 ms, before 5.60 ms, Axum
  3.27 ms (paired after−Axum +0.40 ms); a later disk-noisy
  60-round session measured 7.78 / 12.37 / 6.27 ms (paired
  +1.71 ms). Vena still loses this shape: it converts the
  database to WAL and commits the migration transaction before
  health answers, syncs the Axum baseline never pays because it
  runs no migrations and no seed check. The gap narrowed
  roughly 4×, it did not close, and disk-sync latency on this
  box dominates the absolute numbers.

Idle footprint after one health check + 1 s: 7 threads /
~4.9 MiB (fourth pass: 8 / 4,972 KiB).

Throughput regression check, paired rotating reps (3 reps,
1 s warmup + 5 s per endpoint, 32 connections, median; box load
rose under the load generator itself):

| Endpoint | Vena after | Vena before | Axum |
| --- | ---: | ---: | ---: |
| health | 207,552 rps p99 0.62 ms | 218,483 p99 0.71 | 115,063 p99 1.73 |
| home | 202,593 p99 0.80 | 217,625 p99 0.68 | 128,559 p99 1.41 |
| notes | **71,691** p99 1.18 | 61,322 p99 2.14 | 31,035 p99 3.88 |
| post | **79,415** p99 1.70 | 51,703 p99 2.81 | 30,395 p99 10.56 |

Zero transport errors. Health/home medians are within
run-to-run noise of before (−5%/−7% with wide rep spread);
notes/post medians are ahead. Nothing regresses beyond noise.

What changed:

- **Readiness-gated parallel boot** (`vena-http serve_gated`):
  the listener binds and workers build their Apps immediately,
  but nothing is accepted — health included — until the caller
  notifies a `WaitFlag` gate; early connections wait in the
  listen backlog. The example forks the server, then
  opens/migrates/seeds the DB and starts the actor/pool on the
  main task, and only then opens the gate, so HTTP setup and DB
  initialization overlap without health ever answering before
  every endpoint can be served. The gate is signalled even if
  initialization fails (the actor's reconnect path owns
  recovery, as in serial boot), and a bind failure exits
  instead of hanging at the gate (verified).
- **One SQLite open per process** (`vena-sqlite
  run_pool_with_conn`): the pool adopts the connection boot
  migrated/seeded on as its writer instead of close (a WAL
  checkpoint) + reopen. Pass `db.share()`; the pool closes the
  connection and releases that share, the caller releases its
  own handle.
- **Cheaper migrate + initialized probe**: `migrate` reads
  applied names in one lightweight query (no `sqlite_master`
  probe, no Row materialization) and applies pending migrations
  as one exec batch in one transaction (rollback on failure,
  tested). New `vena_sqlite.exists(db, sql, params)` is a
  prepare+bind+one-step probe; the example's restart path is a
  single `exists` verifying migration-recorded AND seed-present
  before skipping schema construction entirely — anything else
  takes the full migrate + seed path before the gate opens.
- **Idle-aware worker claims + lazy scaler**: backlog counts
  only ready connections no idle worker can take
  (`pool_backlog`), so the cold-start first connection no longer
  spawns a second worker to build a second App in contention
  with the first response. The scaler task itself forks lazily
  on the first spawn claim; a server that never grows never
  pays for the thread.
- **Lazy first reader, thread included**: the pool task itself
  waits for the first read and becomes reader #1; no reader
  thread exists at boot. Workers fork before the SSE task, and
  the listening line prints from the SSE task instead of the
  acceptor's path. `App.add`/`add_doc`/`page`/`before`/`after`
  reserve route/page/hook capacity on first push (App build is
  on the cold-start path, once per worker).

Workspace tests after this pass: **110** (two new: `exists`
probe + migrate batch rollback, pool adopting an already-open
writer connection). The full-suite run on the shared VM went
109/110 with the unrelated docs crypto test exceeding its 30 s
default timeout under contention; that test passes alone with
a longer timeout, so no clean one-shot full-suite green is
claimed.

Sixth pass (cold start, fresh seeded): Vena now beats Axum's
median on both shapes. Same instabox method as the fifth pass
(spawn -> first 200 on `/api/health`, 50 us connect-retry poll,
interleaved rotating order, `ACCESS_LOG=0 DB_READERS=2`, WAL +
`synchronous=NORMAL` both sides), 60 rounds per session:

| Session | Shape | Vena | Axum | paired Vena-Axum |
| --- | --- | ---: | ---: | ---: |
| quiet | restart | **0.85 ms** | 0.96 ms | -0.12 ms, faster 55/60 |
| quiet | fresh seeded | **1.39 ms** | 1.50 ms | -0.13 ms, faster 50/60 |
| noisy | restart | **1.36 ms** | 1.50 ms | -0.08 ms, faster 38/60 |
| noisy | fresh seeded | **2.75 ms** | 2.87 ms | -0.46 ms, faster 43/60 |

Absolute medians move with disk-sync noise; the paired
interleaved comparison is the claim. Fifth pass fresh seeded
was 3.79 vs 3.27 ms (paired +0.40 ms).

What changed:

- **Deferred migration bookkeeping** (`vena-sqlite
  run_actor_boot` / `run_pool_with_conn_boot`): when the schema
  and seed already exist and only the migration record is
  missing, that commit runs on the writer task before any write
  is served — no write can observe the unrecorded state — while
  health and WAL reads are not gated on it. Empty/absent schema
  still migrates and seeds synchronously before the gate opens.
  Verified end-to-end on a fresh seeded DB: health 200, POST
  creates note 101, migration recorded, 101 rows.
- **One-probe boot** (`vena_sqlite.query_i64s`): tracking-table
  presence + seed presence in one prepare+step; restart pays
  only the probe plus the recorded check. `migrate_applied` /
  `migrate_applied_seed` report applied-vs-already and seed
  inside the migration transaction.
- **DB init overlaps everything**: `boot_db` forks before
  session-pool minting, config parsing, listener bind, and App
  construction; the gate still opens only after it returns and
  the actor/pool starts.
- **Pragma order**: `synchronous` is set before
  `journal_mode=WAL`, so WAL conversion syncs under the
  configured mode instead of SQLite's FULL default (profiled
  ~0.4 ms on this box). Connections open `NOMUTEX` (externally
  serialized by their `Shared<Mutex<...>>`).
- **Session/CSRF token pools** mint in one CSPRNG draw sliced
  into tokens instead of 32 separate draws. Their `Random`
  wiring is propagated to the tests that open stores.

## Caveats

- Single-process shapes only. Cluster mode (Node), multiple uvicorn
  workers, PHP-FPM/Octane, or a connection pool in Axum would move
  several numbers; they were measured as documented above.
- Laravel is `php artisan serve` as specified — a dev server.
  Production Laravel (FPM/Octane) is a different measurement.
- Django/FastAPI notes-list numbers (~120–360 rps) reflect
  threadpool + per-thread SQLite connections contending on the WAL
  index at 32 connections; single-connection latency is far better.
- The VM run shares ~1.5 CPU with the load generator and other
  work; instabox numbers are the cleaner comparison, and even there
  the generator shares the 4 cores.

## Reproduce

```sh
./bench/setup.sh
VENA_ACCESS_LOG=0 VENA_DB_READERS=2 python3 bench/run.py --label mine --only vena,axum
```

See [bench/README.md](bench/README.md). Raw medians are in
`bench/results-*.json` (gitignored; regenerate locally).

## History

Earlier measurements (2026-12-30, threaded Python load generator,
1 seeded row, Vena vs FastAPI vs Express only) found Vena ~6.3k rps
health after a tail-latency fix (worker pinning keep-alive
connections; fixed by FIFO requeue + poll), Express ahead on GET
throughput, Vena ahead on POST, p50 and RSS. The Go load generator
and the optimization pass above supersede those numbers; the
tail-latency fix remains in `vena-http`.
