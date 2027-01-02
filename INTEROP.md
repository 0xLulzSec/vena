# Vena interoperability

Vena adapts the best ideas of existing frameworks — and it is built to
**work with them**, not replace your whole stack on day one. Every
integration below is a standard protocol or a thin adapter in
[`clients/`](clients/), verified live against the example app.

## Any frontend (React, Vue, Svelte, Angular, Next.js, Nuxt, SvelteKit)

`@vena/client` is a zero-dependency JS/TS client (browsers, Node 18+,
Deno, Bun):

```js
import { createClient } from "@vena/client";

const vena = createClient({ baseUrl: "http://127.0.0.1:3000" });
const notes = await vena.get("/api/notes");
const note  = await vena.post("/api/notes", { title: "hello", done: false });
vena.ws("/ws/echo", (msg) => console.log(msg));
vena.sse("/api/events", (name, data) => console.log(name, data));
```

Validation errors arrive as `VenaError` with `status` (422) and the
parsed error bag in `body`. Session cookies are included by default
(`credentials: "include"`), and Vena's CORS middleware covers
cross-origin browser calls.

### Typed client from OpenAPI

```sh
node clients/gen-client.mjs http://127.0.0.1:3000/api/openapi.json > vena-client.ts
```

Generates one typed function per route (`getApiNotes`,
`postApiNotes(body)`, `getApiNotesById(id)`, ...) on top of
`@vena/client`.

### Framework adapters (`clients/adapters/`)

| Framework | Adapter | Shape |
|---|---|---|
| Next.js | `next.js` | `venaServer()` for Server Components, `venaProxy()` catch-all Route Handler (cookies forwarded, no CORS) |
| React | `react.js` | `useVena(client, path)` hook |
| Vue / Nuxt | `vue.js` | `useVena(client, path)` composable |
| Svelte / SvelteKit | `svelte.js` | `venaStore(client, path)` readable store |
| Angular | `angular.ts` | `VenaService` injectable returning Observables |

A plain-JS demo page lives in `clients/demo/index.html`.

## Any backend (Laravel, Rails, Django, FastAPI, Phoenix, Nest, ...)

- **HTTP/JSON both ways.** Vena serves typed JSON APIs with an
  auto-generated OpenAPI 3.1 document (`/api/openapi.json` in the
  example) — point your framework's OpenAPI client generator at it, or
  call it with its HTTP client.
- **WebSocket / SSE** are wire-standard; any framework's client can
  subscribe.
- **SQLite file** is shared ground: another framework can read the same
  database file Vena writes (WAL mode), for migrations, reporting, or a
  gradual migration.
- **Reverse proxy** (Nginx, Caddy, Cloudflare) in front of Vena is the
  recommended production shape; TLS terminates there.

## Not yet

Postgres/Redis drivers, GraphQL, gRPC, OAuth/SSO shared auth, and
WASM islands for embedding React/Vue components inside Vena SSR are on
the roadmap — see Known limits in the README. Adapters above are thin
by design and ship inside the publishable `@vena/client` npm package
as subpath exports (`@vena/client/adapters/next`, `.../react`,
`.../vue`, `.../svelte`, `.../angular`), with each framework as an
optional, bounded peer dependency; the package version is pinned to
the framework version and every shipped file is SHA-256-pinned in
`clients/package-manifest.json` (verified fail-closed by
`scripts/npm-adapter.mjs`).
