#!/usr/bin/env node
// Generate a typed TS client from a Vena app's OpenAPI document.
// Usage: node gen-client.mjs http://127.0.0.1:3000/api/openapi.json > vena-client.ts
//    or: node gen-client.mjs openapi.json > vena-client.ts
//
// Fail-closed against code injection from a hostile spec: paths must
// be plain absolute paths (no backticks, `${`, quotes, backslashes,
// controls, or `..` segments), parameter names must be identifiers,
// summaries are comment-escaped, duplicate operation names and
// oversized specs are rejected instead of emitting broken code.
import { readFile } from "node:fs/promises";

const MAX_SPEC_BYTES = 5 * 1024 * 1024;
const MAX_PATHS = 10000;

function fail(message) {
  console.error(`gen-client: ${message}`);
  process.exit(1);
}

const src = process.argv[2];
if (!src) fail("usage: gen-client.mjs <openapi-url-or-file>");

let text;
if (/^https?:\/\//.test(src)) {
  const url = new URL(src);
  if (url.username || url.password) fail("spec URL must not embed credentials");
  const res = await fetch(url);
  if (!res.ok) fail(`fetching spec failed: HTTP ${res.status}`);
  text = await res.text();
} else if (/^[a-z][a-z0-9+.-]*:/i.test(src)) {
  fail(`unsupported spec source scheme: ${src}`);
} else {
  text = await readFile(src, "utf8");
}
if (new TextEncoder().encode(text).length > MAX_SPEC_BYTES) fail("spec exceeds 5 MiB cap");

let spec;
try { spec = JSON.parse(text); } catch { fail("spec is not valid JSON"); }
if (!spec || typeof spec !== "object" || typeof spec.paths !== "object" || spec.paths === null) {
  fail("spec has no paths object");
}
const pathEntries = Object.entries(spec.paths);
if (pathEntries.length > MAX_PATHS) fail(`spec exceeds ${MAX_PATHS} paths cap`);

const camel = (s) => s.replace(/[^a-zA-Z0-9]+(.)/g, (_, c) => c.toUpperCase());
const commentSafe = (s) => String(s ?? "").replace(/\*\//g, "* /").replace(/[\r\n]+/g, " ").slice(0, 200);
const title = commentSafe(spec.info?.title ?? "Vena");
const version = commentSafe(spec.info?.version ?? "");

const lines = [
  `// Generated from ${title} OpenAPI ${version} — do not edit.`,
  `import { createClient, type VenaClient } from "@vena/client";`,
  ``,
  `export function createApi(baseUrl = "") {`,
  `  const client: VenaClient = createClient({ baseUrl });`,
  `  return {`,
  `    client,`,
];
const seen = new Set(["client"]);
for (const [path, ops] of pathEntries) {
  if (typeof path !== "string" || !path.startsWith("/") || path.startsWith("//")
      || /[\u0000-\u0020\u007f\\`"'$]/.test(path)
      || path.split("/").some((segment) => segment === ".." || segment === ".")) {
    fail(`unsafe spec path rejected: ${JSON.stringify(path)}`);
  }
  const params = [...path.matchAll(/\{([^}]*)\}/g)].map((m) => m[1]);
  for (const param of params) {
    if (!/^[A-Za-z_$][A-Za-z0-9_$]*$/.test(param)) fail(`unsafe path parameter name: ${JSON.stringify(param)}`);
  }
  const tsPath = "`" + path.replace(/\{(\w+)\}/g, "${$1}") + "`";
  if (!ops || typeof ops !== "object") fail(`path ${path} has no operations object`);
  for (const method of Object.keys(ops)) {
    if (!["get", "post", "put", "patch", "delete"].includes(method)) continue;
    const name = camel(`${method} ${path === "/" ? "root" : path.replace(/\{(\w+)\}/g, "by $1")}`);
    if (!/^[A-Za-z_$][A-Za-z0-9_$]*$/.test(name)) fail(`cannot derive a safe operation name for ${method} ${path}`);
    if (seen.has(name)) fail(`duplicate operation name: ${name}`);
    seen.add(name);
    const args = params.map((p) => `${p}: string | number`);
    const hasBody = ["post", "put", "patch"].includes(method);
    if (hasBody) args.push("body: Record<string, unknown>");
    const call = hasBody
      ? `client.${method}(${tsPath}, body)`
      : `client.${method}(${tsPath})`;
    lines.push(`    /** ${commentSafe(ops[method]?.summary)} */`);
    lines.push(`    ${name}: (${args.join(", ")}) => ${call},`);
  }
}
lines.push(`  };`, `}`, ``);
process.stdout.write(lines.join("\n"));
