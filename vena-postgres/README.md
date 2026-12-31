# vena-postgres

Pure Blood Postgres driver for [Vena](../README.md): wire protocol over
std sockets, no libpq. (TLS uses Blood's `tls.awslc` backend via FFI.)

- Auth: trust, cleartext, MD5 (pure Blood MD5), SCRAM-SHA-256
  (std.crypto SHA-256/HMAC, server signature verified).
- Extended query protocol with bound parameters (`$1..$n`, typed OIDs);
  simple query for DDL/migrations.
- Same `vena.DbRequest` actor protocol as vena-sqlite, so handlers keep
  calling `ctx.sqlite_insert(...)` etc. unchanged.
- Migrations reuse `vena.Migration`; `integer primary key` becomes
  `bigserial primary key`.
- Host may be a DNS hostname or IPv4 literal (`std.sys.Dns` resolver).
- TLS: `sslmode: "disable" | "prefer"` (default; SSLRequest, plain if
  the server declines) `| "require"` (fail if declined).
  `sslrootcert` is a PEM CA file; empty uses the system roots.
  `sslservername` overrides SNI/name checking (default: host).
  `conn.tls` reports whether the connection is encrypted.
- Reader pool: `run_pool(reads, writes, config, readers)` opens one
  writer + N reader connections; handlers send read ops straight to
  the readers' shared channel (`app.with_db_readers(reads.sink())`),
  writes to the writer — no router hop.

Setup: grant `allow_ffi: true` on the `vena_postgres` dep edge, add a
direct `tls.awslc` dep (same caps), and provide the TLS layers at the
root:

```blood
provide { std.sys.Host, std.os.Libc, std.tasks.PoolTasks,
          tls.awslc.Sys, tls.awslc.Live } {
    let config = vena_postgres.Config {
        host: "db.example.com", port: 5432,
        user: "vena", password: "...", database: "vena_app",
        sslmode: "require", sslrootcert: "ca.pem",
    }
    let conn = match move vena_postgres.connect(config) {
        .Some(c) => move c,
        .None => return,
    }
    let _ = vena_postgres.migrate(mut conn, [migration])
    // fork vena_postgres.run_actor(requests, move conn), or
    // fork vena_postgres.run_pool(reads, writes, config, 2) for a
    // pool; wire app.with_db_actor(writes.sink()) and
    // app.with_db_readers(reads.sink()).
}
```

Direct use without the actor: `query`, `exec_sql`, `insert`, `find`,
`all`, `where_eq`, `update`, `delete`, `count`, `close`. Errors land in
`conn.error` as `SEVERITY SQLSTATE: message`; `QueryResult.ok` is false.

Limits: IPv4 only after DNS resolution (IPv6-only hosts unsupported),
Blood TLS is pre-alpha/unaudited upstream, `prefer` does not retry
plain if the TLS handshake itself fails, no client certificates, no
prepared-statement cache, no COPY/LISTEN/NOTIFY, text-format results
mapped by type OID (bool/int/float/numeric, everything else text).
