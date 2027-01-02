// Next.js adapter: use Vena as the backend for a Next.js app.
// Server Components / Route Handlers call Vena directly; the browser
// talks to Next, Next proxies to Vena (no CORS, cookies forwarded).
//
// app/api/[...vena]/route.js:
//   import { venaProxy } from "@vena/client/adapters/next";
//   export const { GET, POST, PUT, PATCH, DELETE } = venaProxy(process.env.VENA_URL);
//
// The proxy is fail-closed against path traversal: every catch-all
// segment is decoded once and rejected when it is `.`/`..`, empty, or
// contains a slash, backslash, or control character, then re-encoded
// before joining — a crafted segment can never escape the Vena API
// root or smuggle an absolute URL. Bodies are capped at 1 MiB, the
// same request cap the Vena server enforces.
import { createClient, validateBaseUrl } from "../js/index.js";

const MAX_BODY_BYTES = 1048576;

export function venaServer(baseUrl = process.env.VENA_URL ?? "http://127.0.0.1:3000") {
  return createClient({ baseUrl, fetch: (url, init) => fetch(url, { ...init, cache: "no-store" }) });
}

export function proxyPath(segments) {
  if (!Array.isArray(segments) || segments.length === 0 || segments.length > 64) {
    throw new TypeError("proxy path needs 1..64 segments");
  }
  const encoded = segments.map((segment) => {
    if (typeof segment !== "string" || segment.length === 0 || segment.length > 512) {
      throw new TypeError("invalid proxy path segment");
    }
    let decoded;
    try { decoded = decodeURIComponent(segment); } catch {
      throw new TypeError(`proxy path segment is not valid percent-encoding: ${segment}`);
    }
    if (decoded === "." || decoded === ".." || /[\u0000-\u001f\u007f/\\]/.test(decoded)) {
      throw new TypeError(`proxy path traversal segment rejected: ${segment}`);
    }
    return encodeURIComponent(decoded);
  });
  return "/" + encoded.join("/");
}

export function venaProxy(baseUrl = process.env.VENA_URL ?? "http://127.0.0.1:3000") {
  const base = validateBaseUrl(baseUrl);
  if (base === "") throw new TypeError("venaProxy needs an absolute Vena baseUrl");
  async function handler(req, { params }) {
    let path;
    try {
      path = proxyPath((await params).vena) + new URL(req.url).search;
    } catch {
      return new Response(JSON.stringify({ error: "invalid path" }), {
        status: 400,
        headers: { "content-type": "application/json" },
      });
    }
    let body;
    if (!["GET", "HEAD"].includes(req.method)) {
      const declared = Number(req.headers.get("content-length") ?? 0);
      if (Number.isFinite(declared) && declared > MAX_BODY_BYTES) {
        return new Response(JSON.stringify({ error: "body too large" }), {
          status: 413,
          headers: { "content-type": "application/json" },
        });
      }
      body = await req.text();
      if (new TextEncoder().encode(body).length > MAX_BODY_BYTES) {
        return new Response(JSON.stringify({ error: "body too large" }), {
          status: 413,
          headers: { "content-type": "application/json" },
        });
      }
    }
    const res = await fetch(base + path, {
      method: req.method,
      headers: { "content-type": req.headers.get("content-type") ?? "application/json",
                 cookie: req.headers.get("cookie") ?? "" },
      body,
    });
    const headers = { "content-type": res.headers.get("content-type") ?? "application/json" };
    const setCookies = typeof res.headers.getSetCookie === "function"
      ? res.headers.getSetCookie()
      : [res.headers.get("set-cookie")].filter(Boolean);
    if (setCookies.length > 0) headers["set-cookie"] = setCookies;
    return new Response(await res.text(), { status: res.status, headers });
  }
  return { GET: handler, POST: handler, PUT: handler, PATCH: handler, DELETE: handler };
}
