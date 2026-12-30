// @vena/client — zero-dependency client for a Vena app.
// Works in browsers, Node 18+, Deno, Bun, and any framework on top of them
// (Next.js, Nuxt, SvelteKit, React, Vue, Angular, ...).

export class VenaError extends Error {
  constructor(status, body) {
    super(`Vena request failed: ${status}`);
    this.status = status;
    this.body = body; // parsed JSON when possible, e.g. { errors: { title: "..." } }
  }
}

export function createClient({ baseUrl = "", headers = {}, fetch: fetchImpl } = {}) {
  const doFetch = fetchImpl ?? globalThis.fetch;
  const base = baseUrl.replace(/\/$/, "");

  async function request(method, path, body, opts = {}) {
    const res = await doFetch(base + path, {
      method,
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
      const proto = base.startsWith("https") ? "wss" : "ws";
      const host = base.replace(/^https?:\/\//, "") || globalThis.location?.host;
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
      const source = new EventSource(base + path, { withCredentials: true });
      source.onmessage = (e) => onEvent("message", e.data);
      return { close: () => source.close(), source, on: (name) =>
        source.addEventListener(name, (e) => onEvent(name, e.data)) };
    },
  };
}
