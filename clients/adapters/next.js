// Next.js adapter: use Vena as the backend for a Next.js app.
// Server Components / Route Handlers call Vena directly; the browser
// talks to Next, Next proxies to Vena (no CORS, cookies forwarded).
//
// app/api/[...vena]/route.js:
//   import { venaProxy } from "@vena/client/adapters/next";
//   export const { GET, POST, PUT, PATCH, DELETE } = venaProxy(process.env.VENA_URL);
import { createClient } from "../js/index.js";

export function venaServer(baseUrl = process.env.VENA_URL ?? "http://127.0.0.1:3000") {
  return createClient({ baseUrl, fetch: (url, init) => fetch(url, { ...init, cache: "no-store" }) });
}

export function venaProxy(baseUrl = process.env.VENA_URL ?? "http://127.0.0.1:3000") {
  async function handler(req, { params }) {
    const path = "/" + (await params).vena.join("/") + new URL(req.url).search;
    const res = await fetch(baseUrl + path, {
      method: req.method,
      headers: { "content-type": req.headers.get("content-type") ?? "application/json",
                 cookie: req.headers.get("cookie") ?? "" },
      body: ["GET", "HEAD"].includes(req.method) ? undefined : await req.text(),
    });
    return new Response(await res.text(), {
      status: res.status,
      headers: { "content-type": res.headers.get("content-type") ?? "application/json",
                 ...(res.headers.get("set-cookie") ? { "set-cookie": res.headers.get("set-cookie") } : {}) },
    });
  }
  return { GET: handler, POST: handler, PUT: handler, PATCH: handler, DELETE: handler };
}
