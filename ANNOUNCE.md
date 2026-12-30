# Vena v0.3.0 — a full-stack framework in pure Blood 🩸

I built Vena: the best ideas of Next.js, Laravel, Rails, Django,
FastAPI, Phoenix, Astro, and Nest — rebuilt in pure Blood, deploying
as a single native binary. No Node, PHP, or Python runtime.

What's in v0.3.0:

- File-based routing (per-method exports, typed params), SSR +
  layouts, API routes, middleware, SSG
- Typed JSON APIs, validation, auto-generated OpenAPI + docs
- SQLite + Postgres DB actors with reader pools, migrations,
  Postgres sslmode TLS
- Auth/sessions with expiry + rotation, CSRF, rate limiting
- Channels, presence, LiveView per-node diffs, cluster fan-out
- Queues with delays/retries, persistent event-log queue
- HTTP/1.1, HTTP/2 (h2c + TLS ALPN), HTTPS TLS 1.3 in the binary
- Multi-model admin, template components, islands, image
  optimization
- CLI: `vena new / gen / dev / build`
- `@vena/client` JS/TS + adapters for Next.js, React, Vue, Svelte,
  Angular — it works with your existing stack
- Fetch it standalone: `blood pkg add github:0xLulzSec/vena@v0.3.0 --path vena`
- 75/75 tests green on Blood 0.0.28

Repo: https://github.com/0xLulzSec/vena (MIT)

It's an active development project and Blood is pre-alpha, so expect
movement — but contributors and sponsors are very welcome. Good first
areas are listed in CONTRIBUTING.md.

Vena is an independent open-source project, not affiliated with or
endorsed by Anomaly. Built with Blood, a programming language by
Anomaly.
