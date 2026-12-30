# vena-http2

HTTP/2 server adapter for Vena, on Blood's official `pkg/http`
`H2Socket` (buffered whole-message mode). Worker pool like
`vena_http`: each worker builds its own App via `vena.AppFactory`;
streams on a connection are answered in arrival order, multiplexing
and HPACK are handled by `pkg/http`.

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

## Limits

- No HTTP/1.1 Upgrade to h2c, no server push, no WebSocket over h2.
- Buffered mode: whole request/response in memory (pkg/http defaults
  1 MiB body, 256 streams/connection); no streaming responses/SSE.
- Static assets + HEAD supported; `ctx.now` stamped per request.
- Blood TLS/crypto is pre-alpha and unaudited upstream.
