# Vena documentation site

The docs are a Vena app (`namespace docs`) — dogfooding SSR pages, a
dynamic topic route, server-side search, static assets, security
headers, and `App.prerender` SSG.

## Run

From the repository root:

```sh
blood build docs.main -o /tmp/vena-docs
PORT=3000 PUBLIC_DIR=docs/public /tmp/vena-docs
# http://127.0.0.1:3000/
```

From this directory, `PUBLIC_DIR` defaults to `public`.

Environment:

| Variable | Default | Meaning |
|---|---|---|
| `PORT` | `3000` | HTTP listen port |
| `PUBLIC_DIR` | `public` | Static assets directory (`style.css`, `search.js`, logo SVGs) |
| `PRERENDER` | unset | Set to `1` to write static HTML and exit |
| `DIST_DIR` | `dist` | Prerender output directory |

Routes: `/` landing, `/docs/{slug}` topics, `/search?q=` HTML search,
`/api/search?q=` JSON search, `/api/health`, `/public/*` assets.

## Prerender (SSG)

```sh
blood build docs.main -o /tmp/vena-docs
PRERENDER=1 PUBLIC_DIR=docs/public DIST_DIR=docs/dist /tmp/vena-docs
```

Writes `index.html`, `search/index.html`, `docs/{slug}/index.html`,
and copies `public/` assets into `dist/public/`. Serve `docs/dist`
from any static host. Note: prerendered search is the all-topics
page; live query search needs the binary (or the JSON API).

## Deploy

Copy the binary plus `public/` to a host and run it behind your
reverse proxy, or deploy the prerendered `dist/` statically. For
HTTPS in the binary, the same app shape works with `vena-tls` /
`vena-http2`; see the transports page in the docs.
