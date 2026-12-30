# vena-http2

HTTP/2 server adapter for Vena, on Blood's official `pkg/http`
`H2Socket` in **streaming mode** (`H2Config.streaming()`):
requests assemble from Headers/Data events, ordinary responses go
out whole, and long-lived SSE streams stay open. Worker pool like
`vena_http`: each worker builds its own App via `vena.AppFactory`;
multiplexing and HPACK are handled by `pkg/http`.

## h2c (cleartext prior knowledge)

```blood
provide { std.sys.Host, std.os.Libc, std.tasks.PoolTasks, tls.Disabled, MyApp(...) } {
    vena_http2.serve_h2c(vena_http2.H2Config2 { port: 3000, workers: 8 })?
}
```

```sh
curl --http2-prior-knowledge http://127.0.0.1:3000/api/health
blood run vena_http2.demo.main   # demo, PORT env, default 18096
```

## HTTPS with ALPN h2

```blood
provide { std.sys.Host, std.os.Libc, std.tasks.PoolTasks,
          tls.awslc.Sys, tls.awslc.Live, MyApp(...) } {
    vena_http2.serve_h2_tls(vena_http2.H2Config2 {
        port: 3443, workers: 8,
        cert_path: "cert.pem", key_path: "key.pem",
        server_names: ["example.com"],
    })?
}
```

ALPN offers `["h2", "http/1.1"]`; h2 streams are served here,
http/1.1 peers are closed — run `vena-tls` for HTTP/1.1 HTTPS.
Cert must be a real leaf+chain (a lone self-signed cert is rejected,
same as vena-tls). Demo: `blood run vena_http2.demo_tls.main`
(env PORT/CERT_PATH/KEY_PATH).

## Streaming SSE over HTTP/2

Same topic resolution as `vena_http`: registered
`app.sse("/events/{topic}", "{topic}")` routes, the reserved
`/__vena/sse?topic=<t>`, or any GET with `?topic=<t>` +
`Accept: text/event-stream`. The adapter subscribes the stream to
the channels topic before dispatch (an optional GET handler's
`Response.sse([...])` batch becomes the initial events), sends
headers with `send_headers(..., end_stream=false)`, then pushes
each `channels.publish` envelope and periodic `: heartbeat`
comments (`sse_heartbeat_ms`, default 15 s) with `send_data`.
Streams are ticked between `poll_stream` calls, so other streams
on the same connection keep flowing while an SSE stream is open.
Slow consumers whose queued output passes 1 MiB get their stream
reset; client resets unsubscribe cleanly.

```sh
curl --http2-prior-knowledge -N http://127.0.0.1:3000/events/notes
curl --http2-prior-knowledge -X POST "http://127.0.0.1:3000/api/publish?topic=notes&msg=hi"
```

## Limits

- No HTTP/1.1 Upgrade to h2c, no server push, no WebSocket over h2.
- Request bodies assemble in memory (1 MiB cap per stream here;
  pkg/http defaults 256 streams/connection). Ordinary responses
  are whole-message; only SSE responses stream.
- A connection with open SSE streams is polled every 10 ms by its
  worker; idle connections without SSE block until `deadline_ms`.
  One worker serves one connection at a time (streams on it are
  multiplexed), so size `workers` above your concurrent-connection
  count, not just request rate.
- Static assets + HEAD supported; `ctx.now` stamped per request.
- Blood TLS/crypto is pre-alpha and unaudited upstream.
