# @vena/client

Zero-dependency JS/TS client and framework adapters for
[Vena](https://github.com/0xLulzSec/vena), the full-stack framework
in pure Blood. The package version is pinned to the framework
version it ships with.

```js
import { createClient } from "@vena/client";

const vena = createClient({ baseUrl: "http://127.0.0.1:3000" });
const notes = await vena.get("/api/notes");
await vena.post("/api/notes", { title: "hello vena" });
```

Adapters are subpath exports, each with its framework as an
optional, bounded peer dependency:

| Import | Shape |
|---|---|
| `@vena/client/adapters/next` | `venaServer()` + `venaProxy()` catch-all Route Handler |
| `@vena/client/adapters/react` | `useVena(client, path)` hook |
| `@vena/client/adapters/vue` | `useVena(client, path)` composable |
| `@vena/client/adapters/svelte` | `venaStore(client, path)` store |
| `@vena/client/adapters/angular` | `VenaService` injectable (TypeScript source) |
| `@vena/client/live` | LiveView client |
| `@vena/client/island` | Island hydration loader |

URL handling is fail-closed: `baseUrl` must be empty (same origin)
or http(s) without embedded credentials, request paths reject `..`
segments (raw or percent-encoded), backslashes, and
protocol-relative URLs, and the Next.js proxy re-encodes every
catch-all segment after rejecting traversal shapes.

## Release integrity

`package-manifest.json` pins the SHA-256 of every shipped file.
`node scripts/npm-adapter.mjs verify` (from the repository root)
fails closed on any checksum mismatch, missing or extra file,
unbounded peer range, version drift from the framework package,
lifecycle script, or path traversal in the file list.
`node scripts/npm-adapter.mjs pack <out.tgz>` verifies first, then
writes a deterministic tarball (sorted entries, zeroed
mtime/uid/gid) and prints its SHA-256.
