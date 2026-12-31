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
Fiber/Gin's 33/39), and on deployable size (2.5 MB, no runtime),
and is effectively tied for fastest cold start (7 ms vs Axum's
6 ms). The endpoint that used to lose is now the widest margin:
notes list 77.7k vs Axum 42.3k rps, p50 0.39 vs 0.73 ms.

Vena still loses / caveats:

- **Round-to-round variance is large** on this shared box (see
  the spread above); medians of 3 are what is reported, and a
  quieter machine would move every number. At 200k+ rps the load
  generator itself is part of the ceiling.
- **POST p99** (5.2 ms) is only level with Axum (5.7 ms) despite
  the p50 lead — WAL commit + channel publish + job enqueue are
  still in that path, and the baselines do less work per POST.
- **The VM table** above is pre-tuning history: there, notes
  list and RSS still showed Axum ahead (14.0k vs 9.1k; 10 vs
  19 MiB) and VM p99 under CPU contention was poor. The tuning
  pass was not re-measured on the VM.
- **Cold start** trails Axum by ~1 ms on instabox (7 vs 6 ms),
  inside measurement noise but consistently that way round.

So: on this machine and method Vena is now the fastest and
lightest of this set — with the variance, POST-tail, and
stale-VM caveats above attached. Anyone quoting "fastest
framework" from this page without them is quoting it wrong.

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
