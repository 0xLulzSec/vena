<p align="center">
  <img src="assets/logo-white.svg" alt="Vena — full-stack framework in pure Blood" width="560">
</p>

# Vena

**A full-stack web framework written in pure [Blood](https://blood-lang.org/):
the best ideas of the frameworks people already love, rebuilt as one
native binary — no Node, no PHP, no Python runtime.**

Vena adapts what made Next.js, Laravel, Rails, Django, FastAPI, Phoenix,
Astro, Nest, Spring, Fiber, and Axum great, and re-implements those ideas
on top of Blood's ownership model, typed effects, capability security,
and native compilation. The result is a framework that feels familiar to
any full-stack developer, but deploys as a single file and checks most
of your mistakes at compile time.

> **Status: active development project — contributors and sponsors welcome.**
> Vena is being built in the open, phase by phase, and every feature
> below is verified by tests or live checks before it is claimed here.
> Blood 0.0.29 (pre-alpha upstream). Workspace tests: **119 tests**
> (`./scripts/fetch-sqlite.sh` once, then `blood test`; the
> docs crypto tests may need a longer `--timeout` on a loaded
> machine). The bundled
> example app — SSR pages, JSON API, SQLite
> persistence, sessions, queues, SSE, WebSockets, OpenAPI, admin page —
> compiles to a **~2.5 MB native binary** including the vendored SQLite
> amalgamation. "Vena" is a working name (the vein that carries blood);
> it may change before the first release.
>
> **Contributors:** start with [CONTRIBUTING.md](CONTRIBUTING.md) —
> good first areas are listed there, and design discussions are open.
> **Sponsors:** Vena is free and MIT-licensed; sponsorship funds
> development time, CI, and documentation. See
> [Sponsors](#sponsors) below.

## Table of contents

- [Why Vena](#why-vena)
- [What Vena adapts from other frameworks](#what-vena-adapts-from-other-frameworks)
- [Feature overview](#feature-overview)
- [Quick start](#quick-start)
- [Core concepts](#core-concepts)
- [Routing](#routing)
- [Pages, layouts, and static generation](#pages-layouts-and-static-generation)
- [API handlers and responses](#api-handlers-and-responses)
- [Middleware](#middleware)
- [Validation](#validation)
- [OpenAPI and API docs](#openapi-and-api-docs)
- [Database: schema, migrations, queries](#database-schema-migrations-queries)
- [SQLite persistence and the DB actor](#sqlite-persistence-and-the-db-actor)
- [Auth and sessions](#auth-and-sessions)
- [Queues and jobs](#queues-and-jobs)
- [Realtime: SSE and WebSockets](#realtime-sse-and-websockets)
- [Static assets](#static-assets)
- [The `vena` CLI](#the-vena-cli)
- [Server configuration](#server-configuration)
- [Example app tour](#example-app-tour)
- [Working with other frameworks](#working-with-other-frameworks)
- [Channels, LiveView, Postgres, and HTTPS](#channels-liveview-postgres-and-https)
- [Security, templates, admin, islands](#security-templates-admin-islands)
- [HTTP/2, pools, cluster, images](#http2-pools-cluster-images)
- [Architecture and design rules](#architecture-and-design-rules)
- [Repository layout](#repository-layout)
- [Testing](#testing)
- [Deployment](#deployment)
- [Security notes](#security-notes)
- [Development status](#development-status)
- [Benchmark](#benchmark)
- [Known limits and roadmap](#known-limits-and-roadmap)
- [Contributing](#contributing)
- [Sponsors](#sponsors)
- [License](#license)

## Why Vena

Most full-stack frameworks ask you to pick a trade-off:

- **Productivity vs. performance** — Laravel/Rails/Django are productive
  but ship an interpreter; Go/Rust frameworks are fast but make you
  assemble the batteries yourself.
- **Frontend vs. backend** — Next.js unified them, but on top of a
  JavaScript runtime and a large dependency tree.
- **Type safety vs. speed of development** — FastAPI and Axum showed
  types can drive validation and docs, but the rest of the stack
  (auth, queues, admin, realtime) is still bring-your-own.

Vena's bet is that Blood removes the trade-off:

1. **One native binary.** Your whole app — framework, SQLite, static
   file serving, WebSockets — compiles to a single executable.
   Deployment is copying a file. There is no runtime to install, no
   `node_modules`, no virtualenv, no PHP-FPM.
2. **Ownership instead of garbage collection or borrow-checker pain.**
   Handlers are plain functions `fn(ctx: vena.Context) -> vena.Response`.
   Dependencies (database, sessions, queue) travel as data inside the
   context; the framework releases them after each request.
3. **Capability security.** Every Blood package declares what it may
   touch (`caps: [.Net, .Fs, ...]`). The Vena core declares only
   `Clock`/`Fs`/`Net` (cluster sockets, queue files). The HTTP
   adapter and SQLite driver ask for exactly
   what they use, and your app grants it explicitly.
4. **Compile-time everything.** Routes, JSON schemas, validation
   entry points, and handler signatures are checked by the Blood
   compiler — not discovered at runtime in production.
5. **Batteries included, adapted from the best.** File-based routing
   and layouts from Next.js, ORM/migrations/queues/auth from Laravel,
   admin and security defaults from Django, type-driven validation and
   OpenAPI from FastAPI, channels from Phoenix, islands thinking from
   Astro, module/DI structure from Nest/Spring, and a speed-first
   middleware router from Fiber/Axum.

## What Vena adapts from other frameworks

| Borrowed from | What Vena takes | Where it lives |
|---|---|---|
| Next.js / Nuxt / SvelteKit | File-based routing (`app/users/[id]/page.blood`), SSR pages, layouts, API routes, middleware, static generation | `vena` core, `vena gen` |
| Laravel / Rails | Convention over configuration, schema builder, migrations, queues/jobs, auth, validation error bags, CLI generators | `vena/db.blood`, `vena/queue.blood`, `vena/auth.blood`, `vena-cli` |
| Django | Admin page pattern, batteries-included security headers, forms/validation defaults | `vena/validate.blood`, example `/admin` |
| FastAPI | Type-driven JSON bodies, validation, automatic OpenAPI 3.1 document and docs page | `ctx.body_json<T>()`, `app.openapi(...)`, `/docs` |
| Phoenix | Channels/WebSockets, server-sent events, actor-style DB worker | `vena/ws.blood`, `vena-sqlite` actor |
| Astro | Static-first pages, prerendering, islands roadmap (WASM) | `App.prerender` |
| Nest / Spring | Modules, guards/interceptors as middleware, dependency injection mapped to Blood services | `AppFactory` service, before/after hooks |
| Fiber / Gin / Axum | Speed-first middleware router, typed handlers, extractors via `Context` | `vena` core router |

What Blood adds that none of them have:

- **Stored handler functions cannot capture and cannot carry ambient
  services.** This sounds like a restriction; in practice it forces a
  clean architecture: state is explicit data in `Context`, and effectful
  work (FFI, sockets) happens in framework-owned workers. See
  [Architecture and design rules](#architecture-and-design-rules).
- **Linear resources.** An `App` that holds shared database/session
  handles must be closed (`app.close()`); the compiler enforces it.
  Connections, channels, and sinks cannot be silently leaked or
  double-freed.
- **Typed failure rows.** Functions declare what can fail
  (`fails { std.json.Bad }`); unhandled failures do not compile.

## Feature overview

Implemented and verified end-to-end (unit tests plus live `curl` /
WebSocket client checks against the example app):

- **Router** — static segments, `{param}`, trailing `{rest...}`
  catch-all, 404 with custom page, 405 with `Allow` header, `mount`
  sub-apps under a prefix, OPTIONS preflight handling.
- **SSR pages + layouts + not-found page**, HTML escaping helper
  (`vena.esc`), static prerendering (`App.prerender`).
- **File-based routing convention** — `app/page.blood` → `/`,
  `app/users/[id]/page.blood` → `/users/{id}`,
  `app/docs/[...slug]/page.blood` → `/docs/{slug...}`,
  `app/(marketing)/about/page.blood` → `/about`,
  `app/api/users/route.blood` → `/api/users`; `vena gen` turns the
  tree into registration code.
- **Middleware** — `before` hooks that may short-circuit (auth gates,
  CORS preflight), `after` hooks that may rewrite responses (security
  headers, CORS, request stamps).
- **Context** — route params, query string (URL-decoded), headers
  (case-insensitive), cookies, raw body, typed JSON body
  (`ctx.body_json<T>()`), plus database/session/queue access.
- **Responses** — text, HTML, raw JSON, typed JSON (`vena.json`),
  errors, redirects, custom headers, cookies, binary bodies, SSE.
- **Concurrent HTTP/1.1 server** — worker pool (each worker builds its
  own `App` through the `AppFactory` service), keep-alive, pipelining,
  HEAD support, 1 MiB request cap, static assets with traversal guard
  and cache headers.
- **Data layer** — schema builder, migrations, query builder with bound
  parameters, SQL generation, in-memory driver, and a **SQLite driver**
  (vendored public-domain amalgamation, WAL mode, tracked migrations)
  behind a DB actor thread.
- **Validation** — Laravel-style error bag, 422 JSON responses.
- **OpenAPI 3.1** generated from the route table, plus a docs page.
- **Auth/sessions** — server-side session store shared across workers,
  32-byte CSPRNG session tokens, Secure HttpOnly cookies, argon2id
  password hashing.
- **Queues/jobs** — `ctx.enqueue(name, payload)`, FIFO job store.
- **Realtime** — Server-Sent Events and WebSockets (pure-Blood SHA-1
  handshake, frame codec, ping/pong, per-route message handlers).
- **CLI** — `vena new`, `vena gen`, `vena dev` (watch + restart),
  `vena build` (one native binary).
- **Security defaults** — security-headers and CORS middleware hooks,
  bound SQL parameters everywhere (injection-tested), static-file
  traversal guard, HTML escaping.

## Quick start

### Prerequisites

- Blood 0.0.29 (`blood` on your `PATH`). Vena is developed and tested
  against this version; Blood is pre-alpha, so expect API movement
  upstream.
- A C compiler toolchain for `blood build` (Blood links native code;
  the SQLite amalgamation is compiled as part of your app when you use
  `vena-sqlite`).

### Run the example app

From the repository root:

```sh
./scripts/fetch-sqlite.sh   # once: SQLite amalgamation (public domain, checksum-verified)
blood build example.main -o /tmp/vena-example
PORT=3000 DB_PATH=example.db /tmp/vena-example
# vena listening on http://0.0.0.0:3000 (N workers)
```

Then:

```sh
curl http://127.0.0.1:3000/                    # SSR home page in layout
curl http://127.0.0.1:3000/users/42            # dynamic page
curl http://127.0.0.1:3000/api/health          # {"ok":true,"framework":"vena"}
curl http://127.0.0.1:3000/api/notes           # SQLite-backed list
curl -X POST -d '{"title":"hello vena"}' http://127.0.0.1:3000/api/notes
curl http://127.0.0.1:3000/api/openapi.json    # generated OpenAPI 3.1
curl http://127.0.0.1:3000/docs                # API docs page
curl http://127.0.0.1:3000/admin               # admin table over notes
curl http://127.0.0.1:3000/api/events          # server-sent events
curl http://127.0.0.1:3000/public/style.css    # static asset
```

Notes persist in `example.db` across restarts (WAL mode). Delete the
file to start fresh; migrations and the seed note run automatically.

### Build the CLI and scaffold your own app

```sh
blood build vena_cli.main -o /tmp/vena
/tmp/vena new my-app
```

`vena new` creates:

```text
my-app/
  package.blood          # app package, deps on vena + vena_http
  main.blood             # AppFactory layer + server entry point
  app/
    layout.blood         # root layout
    page.blood           # GET /
    api/health/route.blood
  public/
    style.css
```

Blood path dependencies must live in one workspace, so add `"my-app"`
to the `members` list in the root `workspace.blood`, then:

```sh
/tmp/vena gen my-app              # app/** -> routes.gen.blood + route table
/tmp/vena dev app.main my-app     # run + restart on .blood changes
/tmp/vena build app.main my-app dist/app   # one native binary
```

Until Vena is published as a git-tagged package, apps live inside this
workspace. That is a Blood packaging constraint, not a Vena one; see
[Known limits](#known-limits-and-roadmap).

### Hello, Vena

A page is a function from context to HTML string:

```blood
namespace app

pub fn page(ctx: vena.Context) -> str {
    "<h1>Hello from Vena</h1>"
}
```

An API handler is a function from context to response:

```blood
namespace app.api.health

@derive(std.Json)
priv struct Health { ok: bool }

pub fn handler(ctx: vena.Context) -> vena.Response {
    vena.json(200, Health { ok: true })
}
```

And the app is assembled declaratively:

```blood
let app = vena.App.new()
app.with_layout(layout)
app.page("/", home)
app.page("/users/{id}", user)
app.get("/api/health", health)
app.post("/api/notes", create_note)
app.ws("/ws/echo", echo_ws)
```

## Core concepts

### The App

`vena.App` is the route table plus everything handlers need: pages,
API routes, WebSocket routes, middleware, layout, not-found page, and
shared handles for the in-memory DB, sessions, queue, and DB actor.
Registration methods mutate the app during setup:

```blood
pub fn App.new() -> App
pub fn App.get/post/put/patch/delete(mut app, pattern, handler)
pub fn App.add(mut app, method, pattern, handler)
pub fn App.add_doc(mut app, method, pattern, summary, handler)  // + OpenAPI summary
pub fn App.page(mut app, pattern, page)
pub fn App.ws(mut app, pattern, handler)
pub fn App.with_layout(mut app, layout)
pub fn App.with_not_found(mut app, page)
pub fn App.before(mut app, hook)
pub fn App.after(mut app, hook)
pub fn App.mount(mut app, prefix, sub_app)
pub fn App.with_db / with_sessions / with_queue / with_db_actor / with_db_readers(...)
pub fn App.handle(app, move request) -> Response   // transport-agnostic core
pub fn App.close(move app)                          // releases shared handles
```

`App.handle` is pure: `Request -> Response`, no sockets. The HTTP
adapter (`vena-http`) is a separate package that parses wire bytes,
calls `handle`, and renders the response. That split is why the core
can be unit-tested without a server and why other transports
(tests, prerendering, future HTTP/2) reuse the same app.

Because an `App` holds shared handles, it is a **linear** value: the
compiler requires every owner to consume it, normally with
`app.close()`. Server workers do this for you; tests and tools should
close apps they build.

### The AppFactory service

Stored handler functions are not `Portable` in Blood — an `App` cannot
cross threads. So each server worker builds its own `App` through a
shareable service:

```blood
pub shareable service AppFactory {
    fn build() -> App from {};
}
```

Your app provides a layer. Shared state (database handles, session
store, queue, DB actor sink) lives in the layer and is cloned into
each worker's app:

```blood
pub layer MyApp(move db: ..., move sessions: ..., move queue: ...): vena.AppFactory {
    fn build() -> vena.App {
        let app = build_app()
        app.with_db(db.share())
        app.with_sessions(sessions.share())
        app.with_queue(queue.share())
        move app
    }
}
```

This is Vena's dependency-injection story, adapted from Nest/Spring
but expressed with Blood services instead of decorators or reflection.

### Context

Handlers receive a borrowed `vena.Context`. It carries the request and
every dependency a handler is allowed to use:

```blood
ctx.param("id")            // Option<str>  route parameter
ctx.query("q")             // Option<str>  URL-decoded query value
ctx.header("x-key")        // Option<str>  case-insensitive
ctx.cookie("vena_session") // Option<str>
ctx.body()                 // str          raw request body
ctx.body_json<NoteInput>() // T            typed JSON, fails { std.json.Bad }
ctx.session_user()         // Option<i64>  logged-in user id
ctx.create_session(user_id, secret) -> str   // session token
ctx.enqueue("job-name", payload) -> bool
ctx.db_insert / db_find / db_all / db_where / db_update / db_delete / db_count
ctx.sqlite_insert / sqlite_find / sqlite_all / sqlite_where /
    sqlite_update / sqlite_delete / sqlite_count
```

The framework owns the context and releases its handles after the
response is built. Handlers never close anything.

### Request and Response

```blood
pub struct Request {
    method: Method,                 // Get Post Put Patch Delete Head Options
    path: str,
    query: Vec<(str, str)>,
    headers: Vec<(str, str)>,
    body: str,
    http_version: str,
}

pub struct Response {
    status: u16,
    content_type: str,
    headers: Vec<(str, str)>,
    body: str,
    bytes: Vec<u8>,                 // binary body when non-empty
}
```

Response constructors:

```blood
vena.Response.text(200, "plain")
vena.Response.html(200, "<h1>hi</h1>")
vena.Response.raw_json(200, "{\"ok\":true}")
vena.json(201, Note { id: 1, title: "hi", done: false })  // typed JSON
vena.Response.error(404, "not found")        // {"error":"not found"}
vena.Response.redirect("/login")             // 307
vena.Response.bytes(200, "image/png", bytes) // binary
vena.Response.sse(events)                    // text/event-stream
resp.with_header("x-powered-by", "vena")
resp.with_cookie("vena_session", token, 86400)  // HttpOnly, Secure, SameSite=Lax
```

Always escape user input interpolated into HTML with `vena.esc(text)`
(escapes `& < > " '`).

## Routing

### Declarative routes

Patterns are slash-separated segments: static text, `{param}`, and a
trailing `{rest...}` catch-all.

```blood
app.page("/", home)
app.page("/users/{id}", user)              // ctx.param("id")
app.page("/docs/{slug...}", docs)          // ctx.param("slug") = "a/b/c"
app.get("/api/notes", list_notes)
app.post("/api/notes", create_note)
app.get("/api/notes/{id}", get_note)
app.delete("/api/notes/{id}", delete_note)
```

Semantics:

- API routes are matched before pages.
- Pages render on `GET` (and `HEAD`, via the adapter).
- A path that matches under another method returns **405** with an
  `Allow` header listing the valid methods.
- `OPTIONS` on a known path runs `before` middleware (CORS preflight)
  and otherwise returns 204.
- Unknown paths render the custom not-found page with status 404, or
  a JSON `{"error":"not found"}` when no page is registered.
- `app.mount("/admin", sub_app)` merges a sub-app's routes and pages
  under a prefix — the module system for larger apps.

### File-based routing

The convention mirrors Next.js app router. `vena.file_route(path)`
maps files to patterns:

| File | Pattern |
|---|---|
| `app/page.blood` | `/` |
| `app/users/page.blood` | `/users` |
| `app/users/[id]/page.blood` | `/users/{id}` |
| `app/docs/[...slug]/page.blood` | `/docs/{slug...}` |
| `app/(marketing)/about/page.blood` | `/about` (route group) |
| `app/api/users/route.blood` | `/api/users` |
| `app/layout.blood` | — (layout, not a route) |

Namespaces follow the directory tree, sanitized to Blood identifiers:
`app/users/[id]/page.blood` declares `namespace app.users.id` with
`pub fn page(ctx: vena.Context) -> str`;
`app/api/notes/route.blood` declares `namespace app.api.notes` with
`pub fn handler(ctx: vena.Context) -> vena.Response`.

`vena gen` scans `app/**/*.blood`, prints the route table, and writes
`routes.gen.blood`:

```blood
// Generated by `vena gen`. Do not edit.
namespace app.routes_gen

pub fn register(mut a: vena.App) {
    a.get("/api/health", app.api.health.handler)
    a.post("/api/health", app.api.health.handler)
    a.page("/", app.page)
}
```

Current convention limit: a `route.blood` handler is registered for
both GET and POST; branch on `ctx.request.method` inside. Per-method
exports (`pub fn get`, `pub fn post`) are planned for codegen v2.

## Pages, layouts, and static generation

Pages return HTML strings. A layout wraps every page (including the
not-found page):

```blood
priv fn layout(ctx: vena.Context, move children: str) -> str {
    "<html><head><title>Vena</title></head><body><nav>Vena</nav>${children}</body></html>"
}

priv fn user(ctx: vena.Context) -> str {
    let id: str = ctx.param("id") ?? "?"
    "<h1>User ${vena.esc(id)}</h1>"
}

app.with_layout(layout)
app.page("/users/{id}", user)
app.with_not_found(not_found_page)
```

There is no template language yet — pages are Blood functions and
string interpolation, with `vena.esc` for untrusted values. This keeps
the whole stack one language and lets the compiler check your views.

Static generation (Astro/Next.js style) prerenders paths to HTML at
build time:

```blood
let pages: Vec<(str, str)> = app.prerender(["/", "/about", "/users/42"])
// write each (path, html) to dist/<static_file_name(path)>
vena.static_file_name("/")        // "index.html"
vena.static_file_name("/about")   // "about/index.html"
```

## API handlers and responses

Typed JSON in and out, FastAPI style. Define structs, derive
`std.Json`, and let the compiler own the schema:

```blood
@derive(std.Json)
priv struct NoteInput { title: str, done: bool = false }

@derive(std.Json)
priv struct Note { id: i64, title: str, done: bool }

priv fn create_note(ctx: vena.Context) -> vena.Response {
    let input = try { ctx.body_json<NoteInput>()? }
        catch { _ => NoteInput { title: "", done: false } }
    // validate, insert, respond 201...
    vena.json(201, Note { id: 1, title: input.title, done: input.done })
}
```

Malformed JSON fails with the typed error `std.json.Bad`; the pattern
above turns it into an empty input so validation produces the 422.

## Middleware

Two hook kinds, registered in order:

```blood
// before: return .Some(response) to short-circuit, .None to continue
priv fn require_key(ctx: vena.Context) -> Option<vena.Response> {
    if ctx.request.path.starts_with("/api") && ctx.header("x-key") is .None {
        return .Some(vena.Response.error(401, "x-key required"))
    }
    .None
}

// after: rewrite every response
// after-hooks mutate the response in place (no body clone per hook)
priv fn stamp(ctx: vena.Context, mut resp: vena.Response) {
    resp.add_header("x-powered-by", "vena")
}

app.before(require_key)
app.after(stamp)
app.after(vena.security_headers)
app.with_cors(["https://app.example.com"])  // exact origins only
app.before(vena.cors_preflight)
app.after(vena.cors_headers)
```

CORS reflects only origins listed in `app.with_cors(...)`, with
`Vary: Origin`. A genuinely public, credential-free API can opt in
to `Access-Control-Allow-Origin: *` explicitly with
`app.cors_allow_any_public()`; there is no permissive default.

`before` hooks also run for pages and for `OPTIONS` preflight on known
paths. `after` hooks run for short-circuited responses too, so
security/CORS headers are never skipped.

## Validation

Laravel-style validator with an error bag:

```blood
let v = vena.Validator.new()
v.required("title", input.title)
v.min_len("title", input.title, 3)
v.max_len("title", input.title, 120)
v.email("email", input.email)
v.integer("age", input.age)
if !v.ok() { return v.error_response() }
```

`error_response()` returns status **422** with a JSON error bag:

```json
{"errors":{"title":"title must be at least 3 characters"}}
```

Rules today: `required`, `min_len`, `max_len`, `email`, `integer`.
More rules (URL, range, uniqueness against the DB, nested fields) are
roadmap items; the validator is plain data, so custom rules are just
functions that push `(field, message)` into `v.errors`.

## OpenAPI and API docs

Register routes with summaries and Vena generates an OpenAPI 3.1
document from the route table — paths grouped by pattern, methods and
summaries included, pages listed as HTML endpoints:

```blood
app.add_doc(.Get, "/api/notes", "List notes", list_notes)
app.add_doc(.Post, "/api/notes", "Create note", create_note)

priv fn openapi(ctx: vena.Context) -> vena.Response {
    let app = build_app()
    let spec: str = app.openapi("My API", "1.0.0")
    app.close()
    vena.Response.raw_json(200, spec)
}

priv fn docs(ctx: vena.Context) -> str {
    let app = build_app()
    let page: str = app.docs_page("My API", "1.0.0")
    app.close()
    page
}
```

The example serves these at `/api/openapi.json` and `/docs`.
Request/response schemas derived from handler types are a roadmap
item; today the document carries paths, methods, and summaries.

## Database: schema, migrations, queries

### Schema builder and migrations

```blood
let notes = vena.Table.new("notes")
notes.id()                 // integer primary key
notes.text("title")        // text not null
notes.integer("views")
notes.real("rating")
notes.boolean("done")      // boolean not null default false
notes.unique_text("slug")
notes.nullable_text("bio")
notes.timestamps()         // created_at / updated_at text

vena.create_table_sql(notes)
// create table if not exists notes (id integer primary key,
//   title text not null, done boolean not null default false, ...)

let migration = vena.Migration.create_table("create_notes", notes)
```

Column kinds: `text`, `integer`, `real`, `boolean`, with `primary`,
`unique`, `nullable`, and SQL defaults. Migrations carry `up`/`down`
SQL lists; the SQLite driver tracks applied migrations in a
`vena_migrations` table and skips ones already applied.

### Query builder and SQL generation

All generated SQL uses bound `?` parameters — values are never
interpolated into SQL strings.

```blood
let q = vena.Query.new("notes")
q.where_eq("done", .Bool(false))
q.where_op("id", ">", .Int(10))
q.order("id")
q.limit(20)
let built = q.to_sql()
// ("select * from notes where done = ? and id > ? order by id limit 20",
//  [Bool(false), Int(10)])

vena.insert_sql("notes", [("title", .Text("hi")), ("done", .Bool(true))])
// ("insert into notes (title, done) values (?, ?)", [...])

vena.update_sql("notes", 7, [("done", .Bool(true))])
// ("update notes set done = ? where id = ?", [Bool(true), Int(7)])
```

Values are `vena.DbValue`: `.Null`, `.Int(i64)`, `.Real(f64)`,
`.Text(str)`, `.Bool(bool)`. Rows are `vena.Row` with typed accessors:

```blood
row.int("id")       // i64
row.text("title")   // str
row.bool("done")    // bool
row.get("rating")   // Option<DbValue>
```

### In-memory driver

For tests, prototypes, and ephemeral apps:

```blood
let db = vena.db_open()                       // shared handle
app.with_db(db.share())                       // per worker, via factory layer

ctx.db_insert("notes", [("title", .Text("first")), ("done", .Bool(false))])  // -> id
ctx.db_find("notes", id)                      // Option<Row>
ctx.db_all("notes")                           // Vec<Row>
ctx.db_where("notes", "done", .Bool(true))
ctx.db_update("notes", id, [("done", .Bool(true))])
ctx.db_delete("notes", id)
ctx.db_count("notes")
```

The store is a mutex-guarded shared map; auto-increment ids start at
1 per table. Data does not survive restarts — that is what the SQLite
driver is for, with the same handler-facing shape.

## SQLite persistence and the DB actor

`vena-sqlite` is a separate package so the core stays dependency-free.
It vendors the public-domain SQLite amalgamation (`sqlite3.c`/`sqlite3.h`)
and compiles it into your binary — no system library, no runtime
dependency. WAL mode, foreign keys, and a 5 s busy timeout are enabled
on open.

The interesting constraint: **stored Blood handler functions cannot
call FFI or ambient services.** So handlers never touch SQLite
directly. Instead, a DB actor thread owns the connection and handlers
send it data requests over a channel — the Phoenix/Erlang actor model,
applied to the database:

```text
handler (any worker) --DbRequest--> channel --> DB actor thread --> SQLite
handler              <--DbReply---- reply channel
```

Wiring in `main`:

```blood
provide { std.sys.Host, std.os.Libc, std.tasks.PoolTasks, vena_sqlite.Sqlite } {
    let db = vena_sqlite.open("app.db")
    let notes = vena.Table.new("notes")
    notes.id(); notes.text("title"); notes.boolean("done"); notes.timestamps()
    let _ = vena_sqlite.migrate(db, [vena.Migration.create_table("create_notes", notes)])

    let requests = std.sync.Channel.new<vena.DbRequest>(128)
    let sink = requests.sink()
    provide { MyApp(move std.sync.Shared.new_mutex(sink), ...) } {
        scope {
            let actor = fork { vena_sqlite.run_actor(requests, db) }
            vena_http.serve(config)?
            // on shutdown: close channel, join actor, close db
        }
    }
}
```

The factory layer shares the actor sink into each worker's app
(`app.with_db_actor(...)`), and handlers use the SQLite-prefixed
context API, which mirrors the in-memory one:

```blood
let id: i64 = ctx.sqlite_insert("notes",
    [("title", .Text(input.title.clone())), ("done", .Bool(input.done))])
let row = ctx.sqlite_find("notes", id)
let rows = ctx.sqlite_all("notes")
// List endpoints: render straight to JSON in the driver (one buffer,
// no Row materialization). Column variants carry the JSON types.
let json: str = ctx.sqlite_list_json("notes",
    [.Int("id"), .Text("title"), .Bool("done")])
let done_rows = ctx.sqlite_where("notes", "done", .Bool(true))
ctx.sqlite_update("notes", id, [("done", .Bool(true))])
ctx.sqlite_delete("notes", id)
ctx.sqlite_count("notes")
```

Driver-level API (for `main`, migrations, seeds, and tools — these
need the `vena_sqlite.Sqlite` service provided at the root):

```blood
vena_sqlite.open(path) -> Shared<Mutex<SqliteConn>>   // synchronous=NORMAL
vena_sqlite.open_with(path, "FULL")                   // explicit durability
vena_sqlite.run_pool_with(reads, writes, path, readers, "FULL")
vena_sqlite.run_pool_with_conn(reads, writes, db.share(), path, readers, "NORMAL")
vena_sqlite.migrate(db, migrations) -> bool
vena_sqlite.exists(db, sql, params) -> bool  // prepare+bind+one step, no Row
vena_sqlite.exec_sql(db, sql) -> bool
vena_sqlite.query(db, sql, params) -> Vec<Row>
vena_sqlite.insert / find / all / where_eq / update / delete / count
vena_sqlite.close(db)
vena_sqlite.run_actor(requests, db)
```

Notes:

- One connection, serialized through the actor — or a reader pool
  for read-heavy apps: `vena_sqlite.run_pool(reads, writes, path, 2)`
  plus `app.with_db_readers(reads.sink())`. Handlers send read ops
  straight to the readers' shared channel (no router hop); writes
  serialize on the writer. Readers are lazy: no reader connection
  or thread exists at boot — the pool task itself waits for the
  first read and becomes reader #1 — and more fork only when
  reads queue behind a busy reader, up to the pool size. Cold
  start pays for the writer connection alone, at the cost of one
  connection open on the first read. If boot already opened (and
  migrated/seeded) a connection, hand it to the pool with
  `run_pool_with_conn(reads, writes, db.share(), path, readers,
  "NORMAL")` instead of closing and reopening it: one SQLite open
  per process, no WAL checkpoint in the boot path. Page cache is
  capped at 512 KiB per connection (`pragma cache_size=-512`);
  `vena_sqlite.release_memory` returns it to the OS on demand.
- **Group commit:** write ops already queued when the actor wakes
  run in one transaction (`BEGIN IMMEDIATE` … `COMMIT`, cap 64)
  and replies are sent only after that commit succeeds — the WAL
  commit/sync/checkpoint cost is shared by the batch instead of
  paid per request, which is the POST tail under concurrency.
  There is no batching timer: a lone write takes the plain
  autocommit path with no added latency, and durability is
  unchanged (a reply still means committed under the configured
  synchronous mode; a failed batch commit rolls back and every
  reply in it reports `ok=false`). Insert + read-back
  (`ctx.sqlite_insert_row`) is one `INSERT … RETURNING *`
  statement, no second lookup by id.
- **Durability is explicit config:** `synchronous=NORMAL` by
  default (WAL synced at checkpoint; power loss can roll back the
  last transactions, never corrupt). `vena_sqlite.open_with(path,
  "FULL")` / `run_pool_with(..., "FULL")` sync every commit (group
  commit amortizes the fsync); `"EXTRA"` adds directory syncs;
  `"OFF"` removes syncing entirely (crash can corrupt — demos
  only, only when asked for by name). Unknown names fall back to
  NORMAL, never weaker. The example app exposes this as
  `DB_SYNCHRONOUS` (default `NORMAL`). Connections also set
  `wal_autocheckpoint=8192` (~32 MiB WAL, vs SQLite's 1000-page
  default): an autocheckpoint runs inside a committing writer, so
  the default lands in the write p99; the larger interval makes
  that stall 8× rarer at the cost of a bigger WAL file and longer
  crash-recovery replay. Durability is unaffected either way.
- Boolean columns come back as integers (`0`/`1`) from SQLite; use
  `row.int("done")` or store booleans and compare accordingly. The
  example maps them back to JSON booleans.
- Injection safety is tested: hostile strings are bound, never
  executed.

## Auth and sessions

Server-side sessions. The session store is shared across workers;
tokens are 32 bytes from the operating-system CSPRNG
(`std.sys.Random`), hex-encoded and delivered as a Secure HttpOnly
cookie. Tokens are never derived from the user id, a counter, or a
caller-supplied secret. Because stored handler functions cannot
carry the Random service, tokens are pre-minted into a pool where
the service is available (store open, adapter dispatch) and
handlers pop one; an empty pool fails closed with an empty token
instead of issuing a weak one. The default store expires sessions
after 7 days when the adapter supplies a clock.

```blood
// wiring: app.with_sessions(sessions.share()) in the factory layer

priv fn login(ctx: vena.Context) -> vena.Response {
    let input = try { ctx.body_json<LoginInput>()? } catch { _ => LoginInput { user_id: 0 } }
    if input.user_id <= 0 { return vena.Response.error(422, "user_id required") }
    let token: str = ctx.create_session(input.user_id, "")  // "" if no token available
    vena.Response.raw_json(200, "{\"ok\":true}")
        .with_cookie("vena_session", token, 86400)
}

priv fn me(ctx: vena.Context) -> vena.Response {
    match ctx.session_user() {
        .Some(user_id) => vena.Response.raw_json(200, "{\"user_id\":${user_id}}"),
        .None => vena.Response.error(401, "not logged in"),
    }
}
```

Password hashing uses argon2id (19 MiB, 2 iterations) with a
constant-time comparison:

```blood
let hash: str = vena.hash_password(password, salt)
let ok: bool = vena.verify_password(password, salt, hash)
```

> Blood's cryptography is pre-alpha and unaudited upstream. Treat
> password storage as experimental until that changes; the API shape
> (salt in, hex hash out) is designed to survive a backend swap.

Session expiry, rotation, remember-me, OAuth, and user registration
flows are roadmap items built on these primitives.

## Queues and jobs

Handlers enqueue named jobs with a string payload (JSON by convention);
the store is FIFO and shared across workers:

```blood
let queued: bool = ctx.enqueue("note-created", "{\"id\":${id}}")
```

Worker side primitives:

```blood
let queue = vena.queue_open()
app.with_queue(queue.share())          // factory layer

let accepted: bool = vena.queue_push(queue, "send-email", payload)
let job: Option<vena.Job> = vena.queue_pop(queue)   // { name, payload }
vena.queue_len(queue)
```

Run a worker loop in `main` (a fork that pops and processes), exactly
like the DB actor. The store is bounded (10,000 jobs by default,
`queue_open_with_capacity(n)`, 0 = unbounded): pushes past capacity
are rejected (`false` / id 0) instead of growing memory without
limit when no worker drains the queue. Name (256 B), payload
(64 KiB), `run_at`, attempt counts, and job ids are likewise hard
capped, so viral MAX values saturate or reject instead of
overflowing.

The persistent queue (`queue_persist_open(path)`) replays an
append-only JSON-lines event log and **compacts it automatically**:
before an append and on open, a log holding at least 256 events and
more than ~4x the live jobs (or over 1 MiB of mostly history) is
rewritten as a snapshot, so it cannot grow forever
(`queue_persist_maybe_compact` / `queue_compact_due` expose the
check; `queue_persist_compact` remains for manual use). Replay is
fail-closed — a malformed, forged, or out-of-bounds event (duplicate
push, pop of a non-pending job, mid-log snapshot, viral MAX id or
`run_at`) rejects the whole open instead of silently dropping jobs,
and an append failure rolls the in-memory mutation back.

## Realtime: SSE and WebSockets

### Server-Sent Events

```blood
priv fn events(ctx: vena.Context) -> vena.Response {
    vena.Response.sse([
        "{\"type\":\"hello\"}",
        "{\"type\":\"notes\",\"count\":${ctx.sqlite_count("notes")}}",
    ])
}
// content-type: text/event-stream
// data: {"type":"hello"}
// data: {"type":"notes","count":2}
```

`vena.sse_event(name, data)` formats named events. Long-lived SSE
push is wired in vena-http (`app.sse(pattern, topic_template)`,
`/__vena/sse?topic=`, heartbeat, channels publish flows to open
streams without pinning workers) and over HTTP/2 streaming.
Batch SSE responses
are batch-formatted; long-lived streaming push shares the same wire
format and is a roadmap item.

### WebSockets

Register a message handler per route; it receives the context (so DB,
sessions, and queue all work) and the text message, and returns the
reply text:

```blood
priv fn echo_ws(ctx: vena.Context, message: str) -> str {
    "echo:${message} (notes=${ctx.sqlite_count("notes")})"
}

app.ws("/ws/echo", echo_ws)
```

The adapter performs the upgrade handshake (pure-Blood SHA-1 +
base64 `Sec-WebSocket-Accept`, verified against the RFC 6455 test
vector), decodes masked client frames (7/16/64-bit lengths), answers
ping with pong, and handles close frames. Verified with a raw-socket
WebSocket client: `101 Switching Protocols`, multiple messages on one
connection, DB access from inside the handler.

Server-push channels (broadcast, presence, LiveView-style diffs) are
the next realtime step; the transport and handler model are in place.

## Static assets

Configure a directory and URL prefix on the server; files are served
with content types by extension, `cache-control: public, max-age=3600`,
and a traversal guard (`..` and `.` segments are rejected):

```blood
vena_http.ServeConfig {
    port: 3000,
    workers: 0,   // 0 = adaptive ceiling: two per CPU (clamped 4..32),
                  // grown into from min_workers under load
    static_dir: "public",
    static_prefix: "/public/",
}
```

Supported types include HTML, CSS, JS, JSON, SVG, PNG, JPEG, GIF,
WebP, ICO, WOFF2, TXT, and WASM; anything else is
`application/octet-stream`. Binary bodies are served byte-exact.
Image optimization (resize/format negotiation, Next.js style) is a
roadmap item.

## The `vena` CLI

The CLI is itself a Blood program (`vena-cli`, ~492 KB binary):

```text
vena — full-stack framework in pure Blood

  vena new <name>          scaffold a new app
  vena gen [dir]           scan app/** and generate routes.gen.blood
  vena dev [entry] [dir]   run the app, restart on .blood changes
  vena build [entry] [dir] [out]  compile the app to one native binary
```

- **`vena new <name>`** — scaffolds `package.blood`, `main.blood`
  (factory layer + server), `app/layout.blood`, `app/page.blood`,
  `app/api/health/route.blood`, and `public/style.css`. Remember to
  add the app to `workspace.blood` members.
- **`vena gen [dir]`** — scans `dir/app/**/*.blood`, prints the route
  table (`PAGE /`, `API /api/health`, ...), writes
  `dir/routes.gen.blood`.
- **`vena dev [entry] [dir]`** — spawns `blood run <entry>` in `dir`,
  polls `.blood` file fingerprints every 500 ms, restarts on change.
  If the app exits, dev waits for the next change instead of
  crash-looping. Verified end-to-end: edit a page, the new HTML is
  served after automatic restart. Known limit: killing `vena dev`
  does not yet kill its child app process.
- **`vena build [entry] [dir] [out]`** — compiles the app to a single
  native binary at `dir/out` (default `dist/app`), creating parent
  directories as needed.

## Server configuration

```blood
pub struct ServeConfig {
    port: u16 = 3000,
    workers: u64 = 0,      // ceiling; 0 = two per CPU, clamped 4..32
    min_workers: u64 = 0,  // spawned at boot; 0 = 1, grows under load
    static_dir: str = "",
    static_prefix: str = "/public/",
}

vena_http.serve(config)        // concurrent worker pool, AppFactory
vena_http.serve_gated(config, gate)  // bind + build Apps now, accept on gate notify
vena_http.serve_app(app, config)  // sequential single-app server (tests/tools)
```

Server behavior:

- The worker pool is adaptive: it boots with `min_workers`
  workers (default 1, so cold start builds one App, not eight)
  and grows toward the `workers` ceiling as ready connections
  queue up beyond the idle workers — the first connection of a
  cold start is not a backlog and does not spawn a second App
  build. Claims are made by the acceptor on connection bursts
  and by workers when load arrives on already-open keep-alive
  connections; one scaler task forks the claimed workers and
  itself forks lazily on the first claim. Idle keep-alive
  connections do not grow the pool, and workers never retire
  once spawned. Set `min_workers == workers` to pre-spawn the
  whole pool. Workers pull connections from a bounded channel
  (capacity `max(256, workers * 64)`); excess connections are
  closed rather than queued unboundedly.
- `serve_gated(config, gate)` overlaps boot initialization with
  HTTP setup without lying about readiness: the listener binds
  and workers build their Apps immediately, but nothing is
  accepted — health checks included — until the caller calls
  `gate.notify_all()` (`std.sync.WaitFlag`); early connections
  wait in the listen backlog. Signal even if initialization
  fails, or the server waits at the gate forever. The example
  app forks the gated server, then opens/migrates/seeds SQLite
  and starts the DB pool, then opens the gate.
- Keep-alive with pipelining; up to 100 requests per connection;
  `connection: close` and HTTP/1.0 semantics honored.
- Request size cap 1 MiB. Bad requests get JSON 400.
- HEAD is served by dispatching as GET and stripping the body while
  keeping `content-length`.
- Each response is logged to stderr as `<status> <bytes>b`, plus a
  startup line and `101 websocket <path>` for upgrades.
- A blocked/slow connection occupies one worker; others keep serving
  (verified: health check answered in 0.03 s while another connection
  hung mid-request).

## Example app tour

`example/` is a complete app exercising nearly every feature. Routes:

| Route | What it shows |
|---|---|
| `GET /` | SSR home page inside the root layout, static CSS |
| `GET /users/{id}` | Dynamic page parameter, HTML escaping |
| `GET /slow` | CPU-bound page (concurrency checks) |
| `GET /docs` | Generated API docs page |
| `GET /admin` | Admin table over the notes table (Django-style) |
| `GET /api/health` | Typed JSON response |
| `GET /api/notes` | List notes from SQLite |
| `POST /api/notes` | Validation (422 error bag), insert, enqueue job, 201 |
| `GET /api/notes/{id}` | Fetch one, 404 JSON when absent |
| `DELETE /api/notes/{id}` | Delete, 404 when absent |
| `GET /api/openapi.json` | Generated OpenAPI 3.1 document |
| `POST /api/login` | Create session, HttpOnly cookie |
| `GET /api/me` | Session user or 401 |
| `GET /api/events` | Server-sent events with live note count |
| `WS /ws/echo` | WebSocket echo with DB access in the handler |
| `GET /public/style.css` | Static asset with cache headers |

Environment: `PORT` (default 3000), `DB_PATH` (default `example.db`).
On first run it migrates the `notes` table and seeds one note.

`demo-app/` is the scaffold proof: an app generated by `vena new`,
routes produced by `vena gen`, served by `vena dev`, and compiled by
`vena build` — kept in-tree so scaffold regressions are visible.

## Working with other frameworks

Vena is built to work with the stack you already have. The
zero-dependency [`@vena/client`](clients/) JS/TS client, a typed
client generator from OpenAPI (`clients/gen-client.mjs`), and thin
adapters for **Next.js, React, Vue/Nuxt, Svelte/SvelteKit, and
Angular** live in [`clients/`](clients/). The client is a
publishable npm package (version pinned to the framework, adapters
as `@vena/client/adapters/*` subpath exports with optional bounded
peer dependencies, zero runtime dependencies, no lifecycle
scripts); `node scripts/npm-adapter.mjs verify` pins every shipped
file by SHA-256 and fails closed on drift, and `pack` writes a
deterministic tarball. Any backend (Laravel,
Rails, Django, FastAPI, Phoenix, Nest) integrates over HTTP/JSON +
OpenAPI, WebSocket/SSE, or the shared SQLite file. Full guide:
[INTEROP.md](INTEROP.md).

## Channels, LiveView, Postgres, and HTTPS

- **Channels + presence** — `app.with_channels(vena.channels_open())`,
  then `ctx.publish(topic, message)` from any handler broadcasts to
  WebSocket subscribers; `ctx.presence(topic)` lists who is in.
  Clients join with `join:<topic>` / `track:<topic>|<who>` frames or
  `?topic=room:1&who=alice`. Verified live with two raw-socket
  clients.
- **LiveView** — `app.live("/live", render)` re-renders on the server
  and pushes HTML patches over `/__vena/live` when state changes;
  `data-vena-event` clicks round-trip to `app.live_events(...)`.
  Client: `clients/js/live.js` (also inlined by the page).
- **Postgres** — `vena-postgres` is a pure-Blood wire-protocol driver
  (trust/cleartext/MD5/SCRAM-SHA-256, bound params) behind the same
  DB actor protocol as SQLite: handlers do not change, only the
  actor does. Verified live against PostgreSQL 16.
- **HTTPS** — `vena-tls` serves the same app over TLS 1.3
  (`tls.awslc`, ALPN http/1.1, keep-alive, static assets) from the
  same binary. See `vena-tls/README.md` for cert requirements
  (real leaf+chain; a lone self-signed cert is rejected).

## Security, templates, admin, islands

- **Sessions** expire (`sessions_open_with_ttl`, 7 days by default)
  and rotate (`ctx.rotate_session`); **CSRF** via
  `app.before(vena.csrf_protect)` fails closed — no security store,
  a secret under 16 characters, or an invalid token means 403 on
  mutating requests, including login posts before a session exists
  (signed pre-session double-submit token). Exempt prefixes match
  on the normalized path only. **Rate limiting** via
  `app.before(vena.rate_limit)` (429 + `Retry-After`) trusts
  forwarded client headers only with `trust_proxy: true`. Adapters
  stamp `ctx.now` per request and refill the CSPRNG token pools.
- **HTTP framing** refuses request-smuggling shapes — duplicate or
  non-decimal `Content-Length`, any `Transfer-Encoding`, obs-fold,
  bare CR/LF, duplicate `Host` — with 400 and connection close, and
  response rendering strips CR/LF and controls from header values
  so handler input cannot split a response.
- **Queues** support delays, exponential-backoff retries, and
  dead-lettering (`ctx.enqueue_delayed`, `queue_pop_at`,
  `queue_fail`).
- **Template components** are Blood functions returning `vena.Html`,
  escaped by default (`el`, `when`, `each`, slots as parameters).
- **Admin**: `app.mount("/admin", vena.admin_app(table, store))`
  generates list/detail/create/edit/delete HTML from a schema.
- **Islands**: `vena.island(name, props_json, fallback)` +
  `clients/js/island.js` hydrate only island components (lazy via
  IntersectionObserver; WASM modules via `island_wasm`).

## HTTP/2, pools, cluster, images

- **HTTP/2** — `vena-http2` serves the same app over h2c
  prior-knowledge or HTTPS ALPN `h2` (CA-verified live); HTTP/1.1
  HTTPS remains `vena-tls`.
- **Reader pools** — `vena_sqlite.run_pool(reads, writes, path, readers)`
  and `vena_postgres.run_pool(reads, writes, config, readers)`:
  handlers send reads straight to the readers' shared channel
  (`app.with_db_readers(...)`), writes to the writer; no router hop.
  Postgres also gained hostname DNS and `sslmode`
  disable/prefer/require with CA verification.
- **Cluster** — `vena.cluster_enable(channels, "node-a")` +
  peer sync/serve over TCP: broadcast and presence fan out across
  processes with dedup. **Persistent queue** —
  `queue_persist_open(path)` event log survives restarts.
- **Images** — `vena-image` resize/thumbnail/convert/srcset
  variants (stb, public domain) to PNG/JPEG/BMP/WebP/AVIF, EXIF
  orientation applied, disk variant cache, + `/img?w=&fmt=` route
  helper.
- **Admin** is multi-model with guard, pagination, search, and
  422 validation; **LiveView** diffs per node id and binds forms
  and debounced inputs.

## Architecture and design rules

Vena's architecture was shaped by three facts about Blood 0.0.28,
each proven with a spike against the real checker before building on
it:

1. **Stored handler functions cannot capture closures and cannot carry
   ambient services** (`needs { ... }`). Therefore dependencies travel
   as data inside `Context`, and effectful work (sockets, FFI) lives
   in framework-owned code, never in handler signatures.
2. **Stored functions are not `Portable`** — an `App` cannot cross
   threads. Therefore each server worker builds its own `App` through
   the shareable `AppFactory` service, and shared state is cloned in
   as mutex-guarded handles.
3. **Linear values must be consumed exactly once.** Apps, contexts,
   channels, and sinks are closed/released by their owners — mostly
   the framework, so user code rarely sees this. Where it does
   (`app.close()` in tests/tools), the compiler reminds you.

Consequences that turned out to be features:

- **The DB actor.** SQLite FFI cannot be called from handlers, so a
  dedicated thread owns the connection and handlers exchange data
  requests over channels. One writer, no lock contention in handler
  code, natural backpressure via the bounded channel.
- **Transport-agnostic core.** `App.handle(Request) -> Response` has
  no socket or FFI dependency; the core package declares only
  `Clock`/`Fs`/`Net` (cluster sockets, queue files). Adapters
  (HTTP/1.1, HTTP/2, TLS, test clients, prerenderers) are thin.
- **Explicit everything.** No globals, no reflection, no runtime
  route discovery. If it is not registered, it does not exist; if it
  is registered wrong, it does not compile.

Package boundaries:

```text
vena          core: router, pages, middleware, validation, OpenAPI,
              auth/sessions, queues, SSE/WebSocket codec, data layer
              (schema/migrations/query builder/in-memory driver).
              Zero dependencies; caps: Clock/Fs/Net only.
vena-http     HTTP/1.1 adapter: worker pool, keep-alive, static
              assets, WebSocket upgrade loop. Pure Blood on std sockets.
vena-http2    HTTP/2 adapter: h2c + HTTPS ALPN, streaming SSE.
vena-tls      HTTPS / wss:// in the binary (TLS 1.3 via tls.awslc).
vena-sqlite   SQLite driver: vendored amalgamation via FFI, migrations,
              DB actor worker, lazy reader pool.
vena-postgres Postgres wire-protocol driver, reader pool, TLS/IPv6.
vena-image    Image resize/thumbnail/convert (vendored stb headers).
vena-cli      the `vena` command: new / gen / dev / build.
clients/      JS/TS client, typed client generator, framework adapters.
docs/         Documentation site (Vena serving its own docs).
example       full-feature demo app (SQLite-backed).
demo-app      scaffold-generated proof app.
```

## Repository layout

```text
assets/               logo (SVG + PNG: light, dark, and mark)
vena/                 framework core library
  lib.blood           App, router, Context, Request/Response, middleware
  db.blood            schema, migrations, query builder, memory driver, DB actor protocol
  auth.blood          sessions, cookies, argon2id passwords
  validate.blood      Validator, OpenAPI generation, security/CORS hooks
  queue.blood         jobs queue, SSE responses
  queue_persist.blood persistent queue event log
  ws.blood            SHA-1, WebSocket accept key, frame codec
  channels.blood      channels + presence
  cluster.blood       cross-process channel fan-out
  security.blood      CSRF, rate limiting, session expiry/rotation
  template.blood      template components (escaped by default)
  admin.blood         multi-model admin generator
  islands.blood       islands hydration
  render.blood        static prerendering
  *_tests.blood       unit tests per module
vena-http/            HTTP/1.1 server adapter + tests
vena-http2/           HTTP/2 adapter (h2c + TLS ALPN) + tests
vena-tls/             HTTPS / wss:// adapter + tests
vena-sqlite/          SQLite driver + tests
  vendor/             sqlite3.c / sqlite3.h (public domain amalgamation)
vena-postgres/        Postgres driver + tests
vena-image/           image optimization + tests
  vendor/             stb headers (public domain / dual MIT)
vena-cli/             CLI (new/gen/dev/build) + codegen helpers
clients/              JS/TS client + framework adapters
docs/                 documentation site (a Vena app)
example/              full-feature example app
demo-app/             scaffold proof app
workspace.blood       workspace members
README.md             this file
CHANGELOG.md          release history
BENCHMARK.md          benchmark method and results
CONTRIBUTING.md       contributor guide
LICENSE               MIT (SQLite + stb vendored code: see License)
```

## Testing

```sh
blood test              # whole workspace: 119 tests
blood test vena         # core only
blood test vena-http    # adapter: parsing, keep-alive rules, static guard
blood test vena-sqlite  # driver CRUD, migrations, injection safety
blood check             # type/ownership/effects check
```

Test coverage highlights: page-in-layout rendering, escaped dynamic
params, catch-all routes, middleware short-circuit and header
stamping, JSON body round-trip, custom 404, 405 with `Allow`,
file-routing convention, schema/migration SQL, query-builder bound
params, in-memory CRUD, context-carried DB handles, validator error
bag, OpenAPI generation, sessions + argon2id verify, queue FIFO, SSE
format, SHA-1/WebSocket RFC 6455 vectors, frame codec (including
masked client frames), WS route replies, security/CORS hooks,
request splitting with pipelined leftovers, keep-alive rules, static
traversal guard, SQLite CRUD/migrations, and SQL-injection binding.

Beyond unit tests, features are verified live against the example
binary with `curl` and a raw-socket WebSocket client before they are
documented here: keep-alive connection reuse, static assets, HEAD,
concurrency under a hung connection, CRUD + 422 + session cookie flow,
OpenAPI grouping, SSE output, admin page, persistence across restart,
and WebSocket echo with DB access.

## Deployment

```sh
vena build app.main my-app dist/app
PORT=3000 DB_PATH=/data/app.db ./dist/app
```

That is the whole deployment story: one binary, environment variables
for port and database path, static assets served by the app itself.
For HTTPS in the binary itself, use `vena-tls` (TLS 1.3 via Blood's
`tls.awslc`, verified live with a CA-checked curl) — or put any
reverse proxy in front. Blood's TLS is pre-alpha/unaudited upstream,
so a proxy remains the conservative production shape.
The SQLite file (plus `-wal`/`-shm`) is your state — back it up like
any database file. The example binary is ~2.5 MB including SQLite;
apps without `vena-sqlite` are ~0.5 MB.

## Security notes

- **Bound parameters everywhere.** Generated SQL never interpolates
  values; injection payloads are stored as inert text (tested).
- **HTML escaping** via `vena.esc` for interpolated user input.
- **Security headers + CORS** hooks are one line each and run even on
  short-circuited responses.
- **Static traversal guard** rejects `..`/`.` segments; static files
  are confined to the configured directory/prefix.
- **Sessions** are server-side with HttpOnly, SameSite=Lax cookies;
  tokens are keyed digests, never sequential ids.
- **Capability grants** are explicit per package; the core needs none.
- **Request caps**: 1 MiB body/head buffer, bounded connection queue,
  100 requests per keep-alive connection.
- **Honest caveats**: Blood and its crypto are pre-alpha and unaudited;
  password hashing (argon2id) and session tokens should be treated as
  experimental. `vena-tls` terminates TLS 1.3 in-process; a reverse
  proxy remains the conservative production shape.
  Rate limiting, CSRF tokens, and session expiry/rotation are
  implemented (see [Security, templates, admin, islands]
  (#security-templates-admin-islands)) but opt-in — do not expose an
  admin surface publicly without your own auth middleware and the
  admin guard in front of it.

## Development status

Vena is an **active development project**, built phase by phase in
the open. Completed phases, in the order they were built and
verified:

1. Core router/SSR/API/middleware + file-routing convention
2. Server foundation: worker pool, keep-alive, static assets, HEAD
3. Data layer: schema, migrations, query builder, in-memory driver
4. Validation + OpenAPI generation
5. Auth/sessions + argon2id
6. Queues/jobs
7. SSE + admin example, `vena build`, static prerendering
8. SQLite persistence via DB actor (vendored amalgamation)
9. WebSockets (pure-Blood SHA-1, frame codec, route handlers)
10. Security defaults (headers, CORS, preflight fix)

## Benchmark

Measured 2026-12-31 on instabox `render` (4 vCPU / 8 GiB; the load
generator shared those cores, so the 200k+ req/s figures are a
combined client+server ceiling, not a server-only one). Full method,
every framework's row, variance, and caveats are in
[BENCHMARK.md](BENCHMARK.md); the summary below does not outrun it.

Method, identical for every framework: same endpoints and equivalent
content — `GET /api/health` (30 B JSON), `GET /` (220 B HTML; the
Next/Nuxt/SvelteKit SSR payloads are larger), `GET /api/notes`
(100-row SQLite list, 4,493 B JSON), `POST /api/notes` (insert +
read-back, 201) — with the same security/CORS headers. SQLite
everywhere, WAL with `synchronous=NORMAL` set explicitly in every
app. Load was a Go raw-socket generator, 32 keep-alive connections
(reconnect every 90 requests), 1 s warmup + 10 s measurement per
endpoint, 3 rounds with framework order rotated, fresh seeded DB per
round; the table is the median round. Shapes are each framework's
default single-process production form (Laravel is
`php artisan serve`, the single-threaded PHP built-in server, as
specified — production FPM/Octane is a different measurement).
Vena ran its documented production tuning
(`ACCESS_LOG=0 DB_READERS=2`, adaptive workers), and its POST
additionally validates, publishes two channel messages, and
enqueues a job; the baselines do the minimum equivalent work.
Versions: Blood/Vena 0.0.28, Next 16.5.3, Nuxt 4.7.1,
SvelteKit 2.70.4, Laravel 13.50.0, Django 6.1.4, FastAPI 0.170.7,
Express 5.3.0, Fiber v3.8.0, Gin v1.13.0, Axum 0.8.9 (runtime
versions in BENCHMARK.md).

Main instabox run (median of 3 x 10 s, 32 connections; the Vena and
Axum rows were re-measured later the same day after the list/RSS
tuning pass, the other rows are the earlier same-day final run —
those apps did not change). Axum was the runner-up on every
endpoint below:

| Endpoint | Vena req/s (p50/p99 ms) | Axum req/s (p50/p99 ms) |
| --- | ---: | ---: |
| `GET /api/health` | 222,448 (0.12/0.5) | 156,527 (0.19/0.6) |
| `GET /` | 232,390 (0.11/0.5) | 166,529 (0.17/0.5) |
| `GET /api/notes` | 77,697 (0.39/0.9) | 42,278 (0.73/2.5) |
| `POST /api/notes` | 60,985 (0.28/5.2) | 47,066 (0.48/5.7) |
| Peak RSS | 7.5 MiB | 10.5 MiB |
| Deployable size | 2.5 MB single binary (incl. SQLite) | 3.0 MB binary |
| Build time (instabox) | 16 s | 45 s |

So in that run Vena led this set on all four endpoints, RSS, and
deployable size. Cold start in the same table read 7 ms for Vena
vs 6 ms for Axum, but that is `bench/run.py`'s 5 ms poll
granularity; the tight-poll paired measurements below supersede
it. Round-to-round spread was wide on the shared box (Vena notes
64k/78k/87k, Axum 30k/42k/46k across rounds), Django's DB
endpoints returned HTTP 500s under load (SQLite locking; its rps
includes those 500s), and single-process shapes only were
measured — cluster/multi-worker/pool variants would move several
numbers. The separate VM table in BENCHMARK.md (shared, ~1.5 CPU
quota) predates the list/RSS tuning pass and is kept as history,
not as current numbers: there Axum still led notes list
(13,995 vs 9,135 req/s) and RSS (10 vs 19 MiB).

Later passes the same day were paired Vena-vs-Axum runs only (the
full set was not re-run), on the same machine and method unless
noted:

- **Group commit (POST tail):** queued writes commit in one
  transaction. POST p99 went from level with Axum in the main
  table (5.2 vs 5.7 ms) to ahead in paired runs — post-only,
  quieter box: 71,173 req/s, p99 1.67 ms vs Axum 34,194 req/s,
  p99 9.09 ms. Paired absolutes move with box load; read them as
  comparisons, not new table values.
- **Cold start (spawn to first 200 on `/api/health`, tight poll,
  interleaved spawns):** after the adaptive-worker, readiness-gate,
  and deferred-migration-bookkeeping passes, the final (sixth)
  pass put Vena's median below Axum's on both database shapes,
  60 rounds per session: quiet session restart 0.85 vs 0.96 ms
  (paired -0.12 ms, faster in 55/60 rounds) and fresh seeded
  (100-row DB copy per spawn, migration not yet recorded) 1.39
  vs 1.50 ms (paired -0.13 ms, faster in 50/60); a noisy session
  measured restart 1.36 vs 1.50 ms and fresh seeded 2.75 vs
  2.87 ms. Absolute medians move with disk-sync noise; the
  paired interleaved comparison is the claim. An empty/absent
  schema still migrates and seeds synchronously before health
  answers; only the migration record for an already-present
  schema+seed is deferred to the writer task, before any write
  is served. Idle footprint after one health check + 1 s:
  7 threads / ~4.9 MiB.

That is the whole claim: on this machine and method, Vena was the
fastest and lightest of this set, with the variance, shared-box,
single-process, and paired-only caveats above attached. The docs
site in `docs/` is Vena serving its own documentation.

## Known limits and roadmap

Known limits today:

- Apps can fetch Vena as a git-tagged package
  (`blood pkg add github:0xLulzSec/vena@v0.4.0 --path vena`, same for
  `vena-http`); the in-repo workspace remains the development setup.
- Long-lived SSE push (HTTP/1.1 and streaming HTTP/2) drops slow
  consumers rather than buffering without bound. Channels/LiveView
  fan out across processes via cluster peer sync (no Redis
  transport); LiveView diffs are per node id with form/input
  binding. Islands hydrate JS/TS components today; the
  placeholder/loader API is WASM-ready.
- SQLite and Postgres both have reader pools behind the DB actor
  protocol; Postgres supports hostname DNS, `sslmode` TLS, and
  IPv6. Writes still serialize on one writer connection per actor.
- WebSocket-over-TLS (`wss://`) is wired in `vena-tls`.
- Image optimization (`vena-image`) outputs PNG/JPEG/BMP/WebP/AVIF
  with EXIF orientation and a disk variant cache, with honest
  edges: WebP encoding is lossless-only (own VP8L encoder, quality
  ignored), AVIF encoding needs a system libaom at runtime and
  fails closed without it, and WebP/AVIF *decoding* is not included
  (stb input formats only; `info()` still reads their headers).
  Template components are Blood functions, not a
  `{{ }}` template language.
- Admin is multi-model with guard, pagination, search, and 422
  validation; it still needs your own auth in front of it.

Roadmap, roughly in order:

Done: channels/presence/LiveView, Postgres driver, `vena-tls`
HTTPS, codegen v2 (per-method exports, typed params `[id:int]`,
`vena dev` kills its child), security pack (session expiry/rotation,
CSRF, rate limiting), queue delays/retries/dead-letter, template
components, admin CRUD generator, islands, git-tagged packages.

Done in v0.3.0: HTTP/2 adapter (h2c + TLS ALPN, CA-verified),
reader pools (SQLite WAL + Postgres), Postgres DNS + sslmode
TLS + pool, cluster channel fan-out, persistent queues, image
optimization (`vena-image`), multi-model admin with guard/
pagination/search/validation, LiveView per-node diffs + form/input
binding.

Done in v0.4.0: long-lived SSE push, streaming HTTP/2 responses,
WebSocket-over-TLS, cluster HMAC auth + heartbeat/TTL presence,
pool health-check/reconnect, IPv6 Postgres.

Done since v0.4.1: WebP (lossless VP8L) and AVIF encode, EXIF
orientation, disk variant cache in `vena-image`; queue compaction
automation (below); `@vena/client` as a publishable npm package with
adapter subpath exports and fail-closed pin/checksum verification.

## Contributing

**Contributions are open and welcome** — code, tests, documentation,
examples, design discussion, and bug reports. Vena is young, which
means small contributions have outsized impact and many design
decisions are still genuinely open.

Start with [CONTRIBUTING.md](CONTRIBUTING.md) for setup, the test
workflow, Blood-specific design rules you need to know before writing
handlers or drivers, and a list of good first areas. In short:

```sh
blood test        # everything must stay green
blood check       # ownership/effects checker
```

Please keep the house rules: features land with tests, claims in this
README must be verified (test or live check), the core stays
dependency-free, and SQL is always bound-parameterized.

## Sponsors

Vena is free, open-source, and MIT-licensed. **Sponsorship is open**
for individuals and companies who want to fund development time, CI,
documentation, and the road to a first stable release.

Sponsors get: a logo/name in this README and release notes, priority
input on roadmap ordering, and the knowledge that a native, batteries-
included Blood framework exists because they backed it early.

Sponsor via [GitHub Sponsors](https://github.com/sponsors/0xLulzSec),
or open an issue titled "Sponsorship" to arrange something else. Companies evaluating Vena for production
use are especially welcome to sponsor the security-audit work and
the roadmap above.

<!-- Sponsors: your logo here. -->

## License

MIT — see [LICENSE](LICENSE). The vendored SQLite amalgamation in
`vena-sqlite/vendor/` is in the public domain (see sqlite.org). The
vendored stb headers in `vena-image/vendor/` are public domain,
dual-licensed MIT where public domain is not recognized (see
`vena-image/README.md` and the license text in each header);
`vena-image/vendor/vena_image.c` is Vena's own MIT shim. The
Vena logo in `assets/` may be used to refer to the project; please do
not use it to imply endorsement of forks or products.

---

<p align="center">
  <img src="assets/logo-mark.svg" alt="vena" width="40"><br>
  <strong>vena</strong> — full-stack framework in pure Blood<br>
  Copyright © 2026 Vena contributors. MIT licensed.<br>
  Built with <a href="https://blood-lang.org">Blood</a>, a programming
  language by <a href="https://anoma.ly">Anomaly</a>.<br>
  <sub>Vena is an independent open-source project. It is not affiliated
  with, endorsed by, or sponsored by Anomaly. Blood and the Blood drop
  are trademarks of their respective owners; the vena logo is an
  original mark inspired by the Blood ecosystem's visual language.</sub>
</p>
