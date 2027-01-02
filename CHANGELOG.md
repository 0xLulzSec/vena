# Changelog

## Unreleased

- Queue compaction automation: the persistent queue event log now
  compacts itself before appends and on open (256+ events and >~4x
  live jobs, or >1 MiB of mostly history; `queue_persist_maybe_compact`
  / `queue_compact_due` expose the check). Replay and appends are
  bounded and fail-closed — malformed/forged/out-of-bounds events
  (duplicate push, pop of non-pending, mid-log snapshot, viral MAX
  id/`run_at`/attempts) reject the open instead of silently dropping
  jobs, append failures roll back in-memory state, and queue
  capacity/name/payload/`run_at`/attempts/ids are hard-capped with
  saturating backoff.
- `@vena/client` is a publishable npm package: adapters are subpath
  exports with optional bounded peer dependencies, version pinned to
  the framework, zero dependencies, no lifecycle scripts, and every
  shipped file SHA-256-pinned in `clients/package-manifest.json`.
  `scripts/npm-adapter.mjs` verifies fail-closed (checksum drift,
  stray files, unpinned peers, traversal) and packs a deterministic
  tarball. Client/proxy URL handling rejects traversal and embedded
  credentials; the OpenAPI client generator rejects code-injection
  specs. CI verifies pins, checksums, and adversarial tests.

- `vena-image`: WebP encode (own lossless VP8L encoder in the shim:
  subtract-green, frequency-built Huffman, LZ77; quality ignored),
  AVIF encode (own AVIF container mux around a runtime-loaded system
  libaom AV1 bitstream, identity-matrix GBR 4:4:4, auxiliary alpha
  item, fails closed when libaom is absent), EXIF orientation
  (JPEG APP1 / PNG eXIf) applied before every transform with
  display dimensions in `info()`, and a content-keyed disk variant
  cache (`cached_variant`, `cached_img_response`, `cache_prune`)
  that re-validates cached files before serving them. `img_response`
  now accepts `fmt=webp|avif` and rejects unknown formats and
  out-of-range dimensions with HTTP 400 instead of substituting
  JPEG. Input/output caps are fail-closed (64 MiB input, 16384 px
  per axis, 64 Mpix, 16 Mpix for WebP/AVIF encode). Corrected the
  documented input list: stb_image does not decode WebP.

## v0.4.1 — 2027-01-01

- Upgraded to Blood 0.0.29: workspace pin, package lock refs,
  `queue_persist_push` IoError propagation, `.Scheduler` cap for
  vena-http. Packages declare version `0.4.1`.

Reconciles the local tree with GitHub `main` (77905ec): the three
passes below were local-only, plus README/LICENSE/known-limits
corrections (core caps Clock/Fs/Net, stb attribution, fetch example
pinned to the published `@v0.4.0`), `queue_persist_push` error
propagation, and the `strlen` FFI symbol in vena-sqlite. Workspace
is now 119 tests, all passing in one full workspace run
(`blood test --timeout 120`; the docs crypto tests can exceed the
default 30 s timeout on a loaded machine).

### Cold start below Axum on both shapes (sixth pass)

- Deferred migration bookkeeping (`run_actor_boot` /
  `run_pool_with_conn_boot`): when schema and seed already exist
  and only the migration record is missing, that commit runs on
  the writer task before any write is served, while health and
  WAL reads are not gated on it. Empty/absent schema still
  migrates and seeds synchronously before the gate opens.
  One-probe boot (`query_i64s`), `migrate_applied` /
  `migrate_applied_seed`, DB init overlapping config/bind/App
  construction, `synchronous` set before `journal_mode=WAL`,
  `NOMUTEX` connections, token pools minted in one CSPRNG draw.
- Cold start on instabox (tight poll, interleaved, 60 rounds
  per session, paired vs Axum): quiet restart 0.85 vs 0.96 ms
  (paired -0.12 ms, faster 55/60), quiet fresh seeded 1.39 vs
  1.50 ms (paired -0.13 ms, faster 50/60); noisy restart 1.36
  vs 1.50 ms, fresh seeded 2.75 vs 2.87 ms. See BENCHMARK.md
  sixth pass.

### ASVS critical fixes

- Session tokens are 32-byte CSPRNG values pre-minted into a pool
  (store open + adapter refill), never derived from a secret, user
  id, or counter; an empty pool fails closed. Default session TTL
  is 7 days. Cookies are `Secure` by default with explicitly named
  insecure development variants, and cookie names/values are
  sanitized against header break-out.
- CSRF fails closed: no security store, a secret under 16
  characters, or an invalid token means 403 on mutating requests,
  including login posts (signed pre-session double-submit token).
  Exempt prefixes match on the normalized path only. Rate limiting
  trusts forwarded client headers only with `trust_proxy: true`.
- HTTP framing refuses request-smuggling shapes (duplicate or
  non-decimal `Content-Length`, any `Transfer-Encoding`, obs-fold,
  bare CR/LF, duplicate `Host`, oversized bodies) with 400 and
  connection close; response rendering strips CR/LF and controls
  from header values and drops invalid or adapter-owned headers.
- CORS is allowlist-first (`app.with_cors([...])` reflects exact
  origins with `Vary: Origin`); `*` requires the explicit
  `app.cors_allow_any_public()` opt-in.

### Cold start beats Axum on restart (readiness gate)

- `vena-http serve_gated(config, gate)`: listener binds and
  workers build Apps immediately, nothing is accepted (health
  included) until the `WaitFlag` gate is notified. The example
  overlaps HTTP setup with DB open/migrate/seed + pool start and
  opens the gate only when every endpoint can be served.
- `vena-sqlite run_pool_with_conn(...)` adopts the boot
  connection as pool writer (one SQLite open per process, no
  checkpoint+reopen); `vena_sqlite.exists(...)` probe;
  `migrate` is one applied-names read + one exec batch in one
  transaction. Example restart is a single initialized probe.
- Idle-aware worker claims (first connection is not a backlog),
  lazy scaler task, pool task becomes first reader (no reader
  thread at boot), listening line off the acceptor path,
  route/page/hook capacity reserved on first push.
- Cold start on instabox (tight poll, interleaved): restart
  median now below Axum (quiet 40 rounds: 2.03 vs 2.19 ms;
  paired −0.25…−0.38 ms in two noisy 100-round sessions).
  Fresh unmigrated DB still trailed Axum at that point
  (migration commit before health; gap narrowed ~4x) — closed
  by the sixth pass below. Idle 7 threads / ~4.9 MiB.
  Throughput paired medians: no regression beyond noise.
  See BENCHMARK.md fifth pass.
- 119 tests in the full workspace run noted above.

### Adaptive workers + lazy readers (cold start)

- `vena-http` worker pool is adaptive: `ServeConfig.workers` is
  the ceiling (0 = two per CPU, clamped 4..32), new
  `min_workers` (default 0 = 1) spawns at boot, and the pool
  grows toward the ceiling as ready connections queue (acceptor
  claims on bursts, workers claim for load on open keep-alive
  connections, one scaler task forks; idle keep-alive does not
  grow the pool, workers never retire). `min_workers == workers`
  pre-spawns as before. Example env: `MIN_WORKERS`.
- `vena-sqlite run_pool` readers are lazy: none open at boot,
  first read wakes the first reader, siblings fork under read
  backlog up to the ceiling. (Breaking: `run_actor` /
  `run_actor_owned` now need `std.tasks.Tasks`.)
- Cold start on instabox, tight-poll medians: Vena 2.43 ms vs
  Axum 2.42 ms vs pre-pass Vena 2.45 ms (30 spawns) — level with
  Axum, not ahead. Idle after one health check: 8 threads /
  4,972 KiB vs 14 / 5,452 KiB before; paired A/B throughput
  medians show no regression beyond noise. See BENCHMARK.md
  fourth pass.
- 108/108 tests green.

### Group commit (POST tail)

- DB actor group commit: queued writes execute in one transaction
  (cap 64), replies only after commit; no batching timer, lone
  writes keep autocommit, failed batch commit rolls back with
  `ok=false` replies. POST p99 vs Axum: level (5.2 vs 5.7 ms) →
  ahead in paired instabox runs (1.7 vs 9.1 ms post-only).
- `insert_row` is one `INSERT … RETURNING *` statement.
- Explicit durability config: `open_with` / `run_pool_with` /
  example `DB_SYNCHRONOUS` (default `NORMAL`, `FULL` measured at
  12.4k POST rps with group commit, `OFF` only by name, unknown
  names fall back to NORMAL). `wal_autocheckpoint=8192`.
- Cold-start trims: migration fast path + one-transaction
  migrations, reader pragma trim, `limit 1` seed check. Cold
  still trails Axum's minimal baseline by ~1–3 ms (structural:
  migrations + pool + 8 workers vs one connection, three routes).
- 105/105 tests green. See BENCHMARK.md third pass.

### List-endpoint + RSS tuning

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
