# vena-tls

HTTPS (TLS 1.3) for Vena, on Blood's official `tls` + `tls.io`
packages with the `tls.awslc` (AWS-LC) backend. One native binary,
no reverse proxy needed for TLS termination.

> **Warning:** Blood TLS is early pre-alpha and **unaudited**
> upstream. Do not use in production yet.

## Use

Deps (your app package):

```blood
Dep { name: "vena_tls", source: .Path { path: "../vena-tls" },
      caps: [.Clock, .Env, .Fs, .Net, .Process, .Random, .Scheduler, .Stdio],
      allow_ffi: true }
```

Provide the backend at your root, next to your AppFactory layer:

```blood
provide { std.sys.Host, std.os.Libc, std.tasks.PoolTasks,
          tls.awslc.Sys, tls.awslc.Live, MyApp } {
    vena_tls.serve_tls(vena_tls.TlsConfig {
        port: 3443,
        workers: 8,
        cert_path: "cert.pem",   // leaf + chain, PEM
        key_path: "key.pem",     // unencrypted PKCS#8/SEC1/PKCS#1
        server_names: ["example.com"],
        static_dir: "public",
    })?
}
```

`cert_pem`/`key_pem` accept PEM contents directly instead of paths.
ALPN is `http/1.1`; keep-alive, HEAD, and static assets behave like
`vena_http`. WebSocket upgrade over TLS is not wired yet.

## Certificates

The leaf must not be a CA (`CaAsLeaf` is rejected): serve a real
leaf + chain, e.g. from Let's Encrypt, or for local dev:

```sh
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 \
  -keyout ca-key.pem -out ca.pem -days 2 -nodes -subj "/CN=Dev CA" \
  -addext "basicConstraints=critical,CA:TRUE" \
  -addext "keyUsage=critical,keyCertSign,cRLSign"
openssl req -newkey ec -pkeyopt ec_paramgen_curve:P-256 \
  -keyout key.pem -out leaf.csr -nodes -subj "/CN=localhost"
printf "subjectAltName=DNS:localhost,IP:127.0.0.1\nbasicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth\n" > leaf.ext
openssl x509 -req -in leaf.csr -CA ca.pem -CAkey ca-key.pem \
  -CAcreateserial -out leaf.pem -days 2 -extfile leaf.ext
cat leaf.pem ca.pem > cert.pem
```

Demo: `blood run vena_tls.demo.main` (env `PORT`, `CERT_PATH`,
`KEY_PATH`), then `curl --cacert ca.pem https://localhost:3443/api/health`.
