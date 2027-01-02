// @vena/client — zero-dependency client for a Vena app.
// Works in browsers, Node 18+, Deno, Bun, and any framework on top of them
// (Next.js, Nuxt, SvelteKit, React, Vue, Angular, ...).
//
// Fail-closed URL handling: baseUrl must be empty (same origin) or an
// http(s) URL without embedded credentials, and every request path
// must be a single-slash absolute path with no `..` segment (raw or
// percent-encoded), no backslash, and no control characters — so a
// crafted path can never traverse out of the API root or turn into a
// protocol-relative URL to another host.

export class VenaError extends Error {
  constructor(status, body) {
    super(`Vena request failed: ${status}`);
    this.status = status;
    this.body = body; // parsed JSON when possible, e.g. { errors: { title: "..." } }
  }
}

const METHODS = new Set(["GET", "POST", "PUT", "PATCH", "DELETE", "HEAD", "OPTIONS"]);

export function validateBaseUrl(baseUrl) {
  if (typeof baseUrl !== "string") throw new TypeError("baseUrl must be a string");
  const base = baseUrl.replace(/\/+$/, "");
  if (base === "") return "";
  let url;
  try { url = new URL(base); } catch { throw new TypeError(`invalid baseUrl: ${baseUrl}`); }
  if (url.protocol !== "http:" && url.protocol !== "https:") {
    throw new TypeError(`baseUrl must be http(s), got ${url.protocol}`);
  }
  if (url.username || url.password) throw new TypeError("baseUrl must not embed credentials");
  if (url.search || url.hash) throw new TypeError("baseUrl must not carry a query or fragment");
  return base;
}

export function validatePath(path) {
  if (typeof path !== "string" || path.length === 0 || path.length > 8192) {
    throw new TypeError("path must be a non-empty string");
  }
  if (!path.startsWith("/") || path.startsWith("//")) {
    throw new TypeError(`path must start with a single "/": ${path}`);
  }
  if (/[\u0000-\u0020\u007f\\]/.test(path)) {
    throw new TypeError(`path contains forbidden characters: ${path}`);
  }
  const pathname = path.split(/[?#]/, 1)[0];
  for (const segment of pathname.split("/")) {
    let decoded = segment;
    try { decoded = decodeURIComponent(segment); } catch {
      throw new TypeError(`path segment is not valid percent-encoding: ${segment}`);
    }
    if (decoded === ".." || decoded === "." || decoded.includes("/") || decoded.includes("\\")) {
      throw new TypeError(`path traversal segment rejected: ${segment}`);
    }
  }
  return path;
}

export function createClient({ baseUrl = "", headers = {}, fetch: fetchImpl } = {}) {
  const doFetch = fetchImpl ?? globalThis.fetch;
  const base = validateBaseUrl(baseUrl);

  async function request(method, path, body, opts = {}) {
    const verb = String(method).toUpperCase();
    if (!METHODS.has(verb)) throw new TypeError(`unsupported method: ${method}`);
    validatePath(path);
    const res = await doFetch(base + path, {
      method: verb,
      credentials: opts.credentials ?? "include",
      headers: {
        ...(body !== undefined ? { "content-type": "application/json" } : {}),
        ...headers,
        ...(opts.headers ?? {}),
      },
      body: body !== undefined ? JSON.stringify(body) : undefined,
      signal: opts.signal,
    });
    const text = await res.text();
    let data = text;
    try { data = text ? JSON.parse(text) : null; } catch { /* keep text */ }
    if (!res.ok) throw new VenaError(res.status, data);
    return data;
  }

  return {
    request,
    get: (path, opts) => request("GET", path, undefined, opts),
    post: (path, body, opts) => request("POST", path, body, opts),
    put: (path, body, opts) => request("PUT", path, body, opts),
    patch: (path, body, opts) => request("PATCH", path, body, opts),
    delete: (path, opts) => request("DELETE", path, undefined, opts),

    // WebSocket channel: client.ws("/ws/echo", msg => ...) -> { send, close }
    ws(path, onMessage, { onOpen, onClose } = {}) {
      validatePath(path);
      let origin = base;
      if (origin === "") {
        const loc = globalThis.location;
        if (!loc) throw new TypeError("ws() needs a baseUrl outside the browser");
        origin = `${loc.protocol}//${loc.host}`;
      }
      const proto = origin.startsWith("https") ? "wss" : "ws";
      const host = origin.replace(/^https?:\/\//, "");
      const socket = new WebSocket(`${proto}://${host}${path}`);
      socket.addEventListener("message", (e) => onMessage(e.data));
      if (onOpen) socket.addEventListener("open", onOpen);
      if (onClose) socket.addEventListener("close", onClose);
      return {
        send: (msg) => socket.send(typeof msg === "string" ? msg : JSON.stringify(msg)),
        close: () => socket.close(),
        socket,
      };
    },

    // Server-Sent Events: client.sse("/api/events", (name, data) => ...)
    sse(path, onEvent) {
      validatePath(path);
      const source = new EventSource(base + path, { withCredentials: true });
      source.onmessage = (e) => onEvent("message", e.data);
      return { close: () => source.close(), source, on: (name) =>
        source.addEventListener(name, (e) => onEvent(name, e.data)) };
    },
  };
}
