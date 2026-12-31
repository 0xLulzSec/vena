# Changelog

## Unreleased — list-endpoint + RSS tuning

- `ctx.sqlite_list_json(table, [.Int("id"), .Text("title"), .Bool("done")])`:
  the driver renders the JSON array while stepping the prepared
  statement — one buffer, cached render plan per connection, no Row
  materialization, no per-row encode. Same op on Postgres (renders
  from materialized rows) and `ctx.db_list_json` for the memory driver.
- Reader pools without a router: `run_pool(reads, writes, ...)` +
  `app.with_db_readers(...)`; handlers send reads straight to the
  readers' shared channel. (Breaking: run_pool signature.)
- After-hooks mutate in place: `fn(Context, mut Response)` +
  `resp.add_header(...)` — the old move-in/return shape cloned the
  whole body per hook. (Breaking: hook signature.)
- Response constructors and DB context calls take bodies/fields/
  columns by `move` instead of cloning them.
- Bounded job queue (10,000 default, `queue_open_with_capacity`):
  pushes past capacity are rejected instead of growing RSS without
  limit when nothing drains the queue. `queue_push` returns `bool`.
- SQLite page cache capped at 512 KiB/connection;
  `vena_sqlite.release_memory` frees it on demand.
- `ServeConfig.workers = 0` (new default) = adaptive, two workers
  per CPU clamped 4..32.
- Measured on instabox (median 3×10 s, 32 conns, Axum alongside):
  notes list 33.2k → 77.7k rps (Axum 42.3k), RSS 47 → 7.5 MiB
  (Axum 10.5). See BENCHMARK.md. 103/103 tests green.

## v0.4.0 — realtime streaming, cluster auth, pool health

- Long-lived SSE push in vena-http (`app.sse(pattern, topic_template)`,
  reserved `/__vena/sse?topic=`, heartbeat, slow-consumer drop,
  streams multiplexed on one task — workers never pinned) and
  streaming SSE over HTTP/2 (official http package streaming mode,
  multiplexed with normal requests on one connection).
- WebSocket over TLS (`wss://`) in vena-tls: echo, channels
  join/leave/track/publish, presence, LiveView patches, ping/pong.
- Cluster: shared-secret HMAC frame auth (constant-time, rejected
  before dedup), heartbeat loop, remote-presence TTL expiry.
- DB pools: health-check (`ping`) + automatic reconnect for SQLite
  and Postgres (writes never retried); Postgres IPv6 literals,
  bracket/zone forms, AAAA hostnames.
- Packaging: `.Scheduler` declared in vena_http (and peers) so
  standalone apps fetched by git tag build — proven with a local
  tag simulation for a fresh app and vena-crypto.
- Benchmark re-measured after the tail-latency fix (see
  BENCHMARK.md); p99 45-62 ms at 32 connections, zero errors.
- 97/97 tests green on Blood 0.0.28.

## Unreleased

- Documentation site (`docs/`): Vena serving its own docs — landing, 11 topics, server-side search + JSON API, SSG prerender.
- BENCHMARK.md: identical-endpoint measurements vs FastAPI and Express.
- vena-http tail-latency fix: connections return to the worker queue after every request (round-robin), idle keep-alive no longer pins workers, single write per response, `ServeConfig.access_log`.

## v0.3.0 — roadmap complete

- HTTP/2 adapter `vena-http2`: h2c prior-knowledge and HTTPS ALPN
  h2, both verified live (CA-checked curl).
- Reader pools for SQLite (WAL) and Postgres behind the same DB
  actor protocol; Postgres hostname DNS, sslmode
  disable/prefer/require TLS (verified against pg_stat_ssl), pool.
- Cluster channel fan-out across processes (TCP peer sync,
  presence merge, dedup) and persistent queues (append-only event
  log, restart-safe delay/retry/dead-letter).
- Image optimization `vena-image` (stb): resize, thumbnail,
  convert, srcset variants, /img route helper.
- Multi-model admin (guard, pagination, search, 422 validation);
  LiveView per-node diffs, form submit and debounced input binding.
- Core caps are now Clock/Fs/Net (cluster sockets, queue files);
  all package edges grant them. 75/75 tests green on Blood 0.0.28.


## v0.2.1 — packaging fix

- `vena` declares `caps: [.Clock]` (for `vena.unix_now`) and every
  adapter grants it on the `vena` edge, so standalone apps fetched
  by git tag check cleanly. Found by building a standalone app
  against the v0.2.0 tag.


## v0.2.0 — roadmap batch

- Codegen v2: per-method `route.blood` exports (`get`/`post`/…,
  other methods 405), typed params (`[id:int]` → generated
  `Option<i64>` accessor), `vena dev` kills its child on signal.
- Security pack: session TTL expiry + rotation, CSRF middleware,
  rate-limit middleware (429 + Retry-After); adapters stamp
  `ctx.now` per request.
- Queue delays, exponential-backoff retries, dead-lettering.
- Template components (escaped by default), admin CRUD generator
  from schema, islands placeholder + loader (JS/TS today,
  WASM-ready API).
- Packages fetchable standalone from the git tag
  (`blood pkg add github:0xLulzSec/vena@v0.2.0 --path vena`).
- 58/58 workspace tests green on Blood 0.0.28; demo app verified
  live (per-method 405, typed-param page).


## v0.1.0 — first public release

Vena is a full-stack web framework in pure Blood: the best ideas of
Next.js/Nuxt/SvelteKit, Laravel/Rails, Django, FastAPI, Phoenix,
Astro, Nest/Spring, and Fiber/Gin/Axum, rebuilt as one native binary
with no Node/PHP/Python runtime.

### Included

- **Core** — declarative + file-based routing (`app/page.blood`,
  `[id]`, `[...slug]`, route groups), SSR pages with layouts, custom
  404, 405 + `Allow`, middleware (before/after, short-circuit),
  sub-app mounting, SSG prerender.
- **API** — typed JSON handlers, validation with 422 error bags,
  auto-generated OpenAPI 3.1 + docs page.
- **Data** — schema builder, migrations, bound-parameter query
  builder, in-memory driver, and SQLite persistence behind a DB actor
  (vendored public-domain amalgamation, checksum-verified fetch).
- **Auth** — sessions with BLAKE3 tokens, HttpOnly cookies, argon2id
  password hashing.
- **Realtime** — WebSocket routes (pure-Blood SHA-1 + frame codec),
  SSE, queues/jobs.
- **Server** — pure-Blood HTTP/1.1 adapter: concurrent workers,
  keep-alive, static assets with traversal guard, HEAD, security
  headers, CORS + preflight.
- **CLI** — `vena new`, `vena gen` (file-route codegen), `vena dev`
  (watch + restart), `vena build` (single native binary).
- **Interop** — `@vena/client` JS/TS client, typed client generation
  from OpenAPI, adapters for Next.js, React, Vue/Nuxt,
  Svelte/SvelteKit, Angular; INTEROP.md for backend frameworks.
- **Channels + LiveView** — topic broadcast, presence, server-rendered
  LiveView patches over WebSocket.
- **Postgres** — pure-Blood wire-protocol driver (SCRAM-SHA-256)
  behind the same DB actor protocol, verified live on PostgreSQL 16.
- **HTTPS** — `vena-tls` TLS 1.3 in the binary via `tls.awslc`,
  CA-verified live.
- **Example + demo apps**, 43/43 workspace tests green on Blood
  0.0.28.

### Known limits

See "Known limits and roadmap" in the README. Blood itself is
pre-alpha and its crypto/TLS are unaudited upstream; Vena is an
active development project, not production-hardened yet.

Contributors and sponsors welcome — see CONTRIBUTING.md.
