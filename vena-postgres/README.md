# vena-postgres

Pure Blood Postgres driver for [Vena](../README.md): wire protocol over
std sockets, no FFI, no libpq.

- Auth: trust, cleartext, MD5 (pure Blood MD5), SCRAM-SHA-256
  (std.crypto SHA-256/HMAC, server signature verified).
- Extended query protocol with bound parameters (`$1..$n`, typed OIDs);
  simple query for DDL/migrations.
- Same `vena.DbRequest` actor protocol as vena-sqlite, so handlers keep
  calling `ctx.sqlite_insert(...)` etc. unchanged.
- Migrations reuse `vena.Migration`; `integer primary key` becomes
  `bigserial primary key`.

```blood
provide { std.sys.Host, std.os.Libc, std.tasks.PoolTasks } {
    let config = vena_postgres.Config {
        host: "127.0.0.1", port: 5432,
        user: "vena", password: "...", database: "vena_app",
    }
    let conn = match move vena_postgres.connect(config) {
        .Some(c) => move c,
        .None => return,
    }
    let _ = vena_postgres.migrate(mut conn, [migration])
    // fork vena_postgres.run_actor(requests, move conn), wire the sink
    // into the app with app.with_db_actor(sink) — same as SQLite.
}
```

Direct use without the actor: `query`, `exec_sql`, `insert`, `find`,
`all`, `where_eq`, `update`, `delete`, `count`, `close`. Errors land in
`conn.error` as `SEVERITY SQLSTATE: message`; `QueryResult.ok` is false.

Limits: one connection per actor (operations serialize), IPv4/localhost
hosts only (no DNS), no TLS to Postgres yet, no prepared-statement
cache, no COPY/LISTEN/NOTIFY, text-format results mapped by type OID
(bool/int/float/numeric, everything else text).
