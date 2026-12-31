# Vena benchmark harness

Head-to-head apps and runner for [../BENCHMARK.md](../BENCHMARK.md).
Every app serves the same four endpoints over the same SQLite schema
(100 seeded `notes` rows, WAL, `synchronous=NORMAL`):

- `GET /api/health` — small JSON
- `GET /` — small HTML page (SSR for Next/Nuxt/SvelteKit)
- `GET /api/notes` — list 100 rows as JSON
- `POST /api/notes` — insert + read-back, JSON body

## Run

```sh
./bench/setup.sh        # install + build all apps (timings in bench/.tools/)
python3 bench/run.py --label my-run --rounds 3 --dur 10 --warmup 1
```

`run.py` starts each framework on a fresh seeded DB, warms up 1 s,
measures 10 s per endpoint with the Go load generator in `loadgen/`
(32 keep-alive connections, reconnect every 90 requests), rotates
framework order each round, and reports the median round plus cold
start (spawn → first 200) and peak RSS of the process group.
Results land in `bench/results-<label>.json`.

Vena tuning knobs (env): `VENA_WORKERS` (unset = adaptive
ceiling, two per CPU), `VENA_MIN_WORKERS` (unset = start with 1
worker and grow under load), `VENA_ACCESS_LOG` (default 1;
production: 0),
`VENA_DB_READERS` (default 0 = single DB actor; production: 2 =
WAL reader pool), `VENA_DB_SYNCHRONOUS` (default `NORMAL` — the
explicit durability mode every app in this bench runs; changing
it changes the durability being measured, so label such runs).

`setup-instabox.sh` is the same setup for the instabox `render`
machine (system toolchains, `/var/tmp/vena-bench`).
