#!/usr/bin/env node
// Release tooling for the @vena/client npm package (clients/).
//
//   node scripts/npm-adapter.mjs manifest        regenerate clients/package-manifest.json
//   node scripts/npm-adapter.mjs verify          fail-closed integrity check (default)
//   node scripts/npm-adapter.mjs pack <out.tgz>  verify, then write a deterministic tarball
//   node scripts/npm-adapter.mjs verify-tarball <file.tgz>
//
// Pin/checksum fail-closed rules:
// - package version is an exact semver pinned to vena/package.blood;
// - zero runtime dependencies and zero lifecycle scripts, so install
//   can never execute package code;
// - peer dependencies are optional and bounded (">=A <B" only — no
//   "*", "latest", "^", "~", or open-ended ranges);
// - every shipped file is allowlisted in package.json "files" and
//   pinned by SHA-256 in clients/package-manifest.json; missing,
//   extra, symlinked, oversized, or checksum-mismatched files fail;
// - every path (allowlist, exports, manifest, tarball entries) is
//   rejected when absolute, backslashed, or containing a `..`
//   segment, and tarball symlink/hardlink entries are rejected;
// - shipped JS may only import relative paths inside the package or
//   the declared peer dependencies.
import { createHash } from "node:crypto";
import { lstatSync, readFileSync, readdirSync, writeFileSync } from "node:fs";
import { dirname, join, resolve, sep } from "node:path";
import { fileURLToPath } from "node:url";
import { gzipSync, gunzipSync } from "node:zlib";

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const PKG_DIR = join(ROOT, "clients");
const MANIFEST_PATH = join(PKG_DIR, "package-manifest.json");
const MAX_FILE_BYTES = 256 * 1024;
const MAX_TOTAL_BYTES = 1024 * 1024;
// Present in clients/ but deliberately not shipped.
const NOT_SHIPPED = new Set(["demo/index.html", "gen-client.mjs", "package.json"]);

function fail(message) {
  console.error(`npm-adapter: FAIL ${message}`);
  process.exit(1);
}

function sha256(bytes) {
  return createHash("sha256").update(bytes).digest("hex");
}

function checkRelPath(path, what) {
  if (typeof path !== "string" || path.length === 0 || path.length > 512) {
    fail(`${what} is not a valid relative path: ${JSON.stringify(path)}`);
  }
  if (path.startsWith("/") || path.includes("\\") || /[\u0000-\u001f\u007f]/.test(path)) {
    fail(`${what} path traversal rejected: ${JSON.stringify(path)}`);
  }
  for (const segment of path.split("/")) {
    if (segment === ".." || segment === "." || segment === "") {
      fail(`${what} path traversal rejected: ${JSON.stringify(path)}`);
    }
  }
  return path;
}

function readJson(path, what) {
  let text;
  try { text = readFileSync(path, "utf8"); } catch { fail(`cannot read ${what}: ${path}`); }
  try { return JSON.parse(text); } catch { fail(`${what} is not valid JSON: ${path}`); }
}

function frameworkVersion() {
  const text = readFileSync(join(ROOT, "vena", "package.blood"), "utf8");
  const match = text.match(/version:\s*"([0-9]+\.[0-9]+\.[0-9]+)"/);
  if (!match) fail("cannot find exact version in vena/package.blood");
  return match[1];
}

function loadPackage() {
  const pkg = readJson(join(PKG_DIR, "package.json"), "clients/package.json");
  if (pkg.name !== "@vena/client") fail(`package name must be @vena/client, got ${pkg.name}`);
  if (!/^[0-9]+\.[0-9]+\.[0-9]+$/.test(pkg.version ?? "")) {
    fail(`package version must be an exact pinned semver, got ${pkg.version}`);
  }
  const expected = frameworkVersion();
  if (pkg.version !== expected) {
    fail(`package version ${pkg.version} drifted from framework version ${expected}`);
  }
  for (const field of ["dependencies", "devDependencies", "bundledDependencies", "optionalDependencies"]) {
    if (pkg[field] && Object.keys(pkg[field]).length > 0) {
      fail(`${field} must be empty (zero-dependency package)`);
    }
  }
  if (pkg.scripts && Object.keys(pkg.scripts).length > 0) {
    fail("scripts must be empty: no lifecycle code may run at install time");
  }
  const peers = pkg.peerDependencies ?? {};
  for (const [name, range] of Object.entries(peers)) {
    if (!/^>=[0-9]+\.[0-9]+\.[0-9]+ <[0-9]+\.[0-9]+\.[0-9]+$/.test(range)) {
      fail(`peer ${name} range must be bounded ">=A <B", got ${JSON.stringify(range)}`);
    }
    if (pkg.peerDependenciesMeta?.[name]?.optional !== true) {
      fail(`peer ${name} must be marked optional`);
    }
  }
  if (!Array.isArray(pkg.files) || pkg.files.length === 0) fail("package.json files allowlist is missing");
  const files = pkg.files.map((f) => checkRelPath(f, "files allowlist"));
  if (new Set(files).size !== files.length) fail("files allowlist has duplicates");
  // Exports targets must stay inside the package and be shipped.
  const shipped = new Set([...files, "package.json"]);
  const walkExports = (value) => {
    if (typeof value === "string") {
      const rel = checkRelPath(value.replace(/^\.\//, ""), "exports target");
      if (!shipped.has(rel)) fail(`exports target is not in the files allowlist: ${value}`);
    } else if (value && typeof value === "object") {
      for (const inner of Object.values(value)) walkExports(inner);
    }
  };
  walkExports(pkg.exports ?? {});
  return { pkg, files, peers };
}

function shippedFileBytes(files) {
  const contents = new Map();
  let total = 0;
  for (const rel of files) {
    const abs = join(PKG_DIR, rel);
    let stat;
    try { stat = lstatSync(abs); } catch { fail(`allowlisted file is missing: ${rel}`); }
    if (stat.isSymbolicLink() || !stat.isFile()) fail(`allowlisted path is not a regular file: ${rel}`);
    if (stat.size > MAX_FILE_BYTES) fail(`allowlisted file exceeds ${MAX_FILE_BYTES} bytes: ${rel}`);
    total += stat.size;
    if (total > MAX_TOTAL_BYTES) fail(`package exceeds ${MAX_TOTAL_BYTES} total bytes`);
    contents.set(rel, readFileSync(abs));
  }
  return contents;
}

function walkPackage(dir, prefix, out) {
  for (const entry of readdirSync(dir, { withFileTypes: true })) {
    const rel = prefix ? `${prefix}/${entry.name}` : entry.name;
    if (entry.isSymbolicLink()) fail(`symlink inside package directory rejected: ${rel}`);
    if (entry.isDirectory()) {
      if (rel === "test") continue;
      walkPackage(join(dir, entry.name), rel, out);
    } else if (entry.isFile()) {
      out.push(rel);
    }
  }
  return out;
}

function checkImports(contents, peers) {
  const peerNames = new Set(Object.keys(peers));
  for (const [rel, bytes] of contents) {
    if (!/\.(js|mjs|ts)$/.test(rel)) continue;
    const source = bytes.toString("utf8");
    const specifiers = [
      ...source.matchAll(/(?:from\s+|import\s*\(\s*|import\s+)["']([^"']+)["']/g),
    ].map((m) => m[1]);
    for (const spec of specifiers) {
      if (spec.startsWith("./") || spec.startsWith("../")) {
        const target = resolve(PKG_DIR, dirname(rel), spec);
        if (!target.startsWith(PKG_DIR + sep)) {
          fail(`${rel} imports outside the package: ${spec}`);
        }
      } else if (![...peerNames].some((peer) => spec === peer || spec.startsWith(peer + "/"))
          && spec !== "@vena/client" && !spec.startsWith("@vena/client/")) {
        fail(`${rel} imports undeclared dependency: ${spec}`);
      }
    }
  }
}

function buildManifest(files, contents, version) {
  const entries = {};
  for (const rel of [...files].sort()) {
    if (rel === "package-manifest.json") continue;
    entries[rel] = sha256(contents.get(rel));
  }
  return { name: "@vena/client", version, algorithm: "sha256", files: entries };
}

function verify() {
  const { pkg, files, peers } = loadPackage();
  const contents = shippedFileBytes(files);
  // No stray files: everything in clients/ is shipped, explicitly
  // not shipped, or the check fails (a stray file could be a secret).
  const onDisk = walkPackage(PKG_DIR, "", []);
  for (const rel of onDisk) {
    if (!files.includes(rel) && !NOT_SHIPPED.has(rel)) {
      fail(`unexpected file in clients/ (not allowlisted, not excluded): ${rel}`);
    }
  }
  checkImports(contents, peers);
  const manifest = readJson(MANIFEST_PATH, "clients/package-manifest.json");
  if (manifest.name !== "@vena/client" || manifest.version !== pkg.version
      || manifest.algorithm !== "sha256" || typeof manifest.files !== "object") {
    fail("package-manifest.json header does not match the package");
  }
  const expected = buildManifest(files, contents, pkg.version);
  const manifestPaths = Object.keys(manifest.files).sort();
  const expectedPaths = Object.keys(expected.files).sort();
  if (JSON.stringify(manifestPaths) !== JSON.stringify(expectedPaths)) {
    fail(`manifest file set drifted: manifest=${manifestPaths} expected=${expectedPaths}`);
  }
  for (const rel of expectedPaths) {
    checkRelPath(rel, "manifest entry");
    if (!/^[0-9a-f]{64}$/.test(manifest.files[rel] ?? "")) {
      fail(`manifest checksum is not a sha256 hex digest: ${rel}`);
    }
    if (manifest.files[rel] !== expected.files[rel]) {
      fail(`checksum mismatch for ${rel}: manifest=${manifest.files[rel]} actual=${expected.files[rel]}`);
    }
  }
  console.log(`npm-adapter: verify ok (@vena/client@${pkg.version}, ${files.length} files, checksums pinned)`);
  return { pkg, files, contents };
}

function tarHeader(name, size) {
  const header = Buffer.alloc(512, 0);
  header.write(name, 0, 100, "utf8");
  header.write("0000644\0", 100, 8, "ascii");
  header.write("0000000\0", 108, 8, "ascii"); // uid
  header.write("0000000\0", 116, 8, "ascii"); // gid
  header.write(size.toString(8).padStart(11, "0") + "\0", 124, 12, "ascii");
  header.write("00000000000\0", 136, 12, "ascii"); // mtime 0
  header.write("        ", 148, 8, "ascii"); // checksum placeholder
  header.write("0", 156, 1, "ascii"); // regular file
  header.write("ustar\0", 257, 6, "ascii");
  header.write("00", 263, 2, "ascii");
  let sum = 0;
  for (const byte of header) sum += byte;
  header.write(sum.toString(8).padStart(6, "0") + "\0 ", 148, 8, "ascii");
  return header;
}

function pack(outPath) {
  const { pkg, files, contents } = verify();
  const entries = [...files, "package.json"].sort();
  const chunks = [];
  for (const rel of entries) {
    const bytes = rel === "package.json"
      ? readFileSync(join(PKG_DIR, "package.json"))
      : contents.get(rel);
    chunks.push(tarHeader(`package/${rel}`, bytes.length));
    chunks.push(bytes);
    const pad = (512 - (bytes.length % 512)) % 512;
    if (pad > 0) chunks.push(Buffer.alloc(pad, 0));
  }
  chunks.push(Buffer.alloc(1024, 0));
  const tarball = gzipSync(Buffer.concat(chunks), { level: 9, mtime: 0 });
  writeFileSync(outPath, tarball);
  console.log(`npm-adapter: packed @vena/client@${pkg.version} -> ${outPath}`);
  console.log(`sha256 ${sha256(tarball)}  ${outPath}`);
}

function verifyTarball(path) {
  const { pkg, files } = loadPackage();
  const manifest = readJson(MANIFEST_PATH, "clients/package-manifest.json");
  let tar;
  try { tar = gunzipSync(readFileSync(path)); } catch { fail(`cannot gunzip tarball: ${path}`); }
  const seen = new Map();
  let offset = 0;
  while (offset + 512 <= tar.length) {
    const header = tar.subarray(offset, offset + 512);
    if (header.every((b) => b === 0)) break;
    const name = header.subarray(0, 100).toString("utf8").replace(/\0.*$/, "");
    const size = parseInt(header.subarray(124, 136).toString("ascii").replace(/\0.*$/, "").trim() || "0", 8);
    const type = String.fromCharCode(header[156]);
    if (type !== "0" && type !== "\0") {
      fail(`tarball entry is not a regular file (type ${JSON.stringify(type)}): ${name}`);
    }
    if (!name.startsWith("package/")) fail(`tarball entry outside package/: ${name}`);
    const rel = checkRelPath(name.slice("package/".length), "tarball entry");
    if (seen.has(rel)) fail(`duplicate tarball entry: ${rel}`);
    if (!Number.isSafeInteger(size) || size < 0 || size > MAX_FILE_BYTES) {
      fail(`tarball entry size out of bounds: ${rel}`);
    }
    const bytes = tar.subarray(offset + 512, offset + 512 + size);
    if (bytes.length !== size) fail(`tarball entry truncated: ${rel}`);
    seen.set(rel, bytes);
    offset += 512 + Math.ceil(size / 512) * 512;
  }
  const expected = new Set([...files, "package.json"]);
  for (const rel of seen.keys()) {
    if (!expected.has(rel)) fail(`tarball contains unallowlisted file: ${rel}`);
  }
  for (const rel of expected) {
    if (!seen.has(rel)) fail(`tarball is missing allowlisted file: ${rel}`);
    if (rel !== "package.json" && rel !== "package-manifest.json") {
      if (sha256(seen.get(rel)) !== manifest.files[rel]) {
        fail(`tarball checksum mismatch against manifest: ${rel}`);
      }
    }
  }
  console.log(`npm-adapter: tarball ok (@vena/client@${pkg.version}, ${seen.size} entries, no traversal, checksums pinned)`);
}

const [command = "verify", arg] = process.argv.slice(2);
if (command === "manifest") {
  const { pkg, files } = loadPackage();
  const contents = shippedFileBytes(files);
  const manifest = buildManifest(files, contents, pkg.version);
  writeFileSync(MANIFEST_PATH, JSON.stringify(manifest, null, 2) + "\n");
  console.log(`npm-adapter: wrote ${MANIFEST_PATH} (${Object.keys(manifest.files).length} checksums)`);
} else if (command === "verify") {
  verify();
} else if (command === "pack") {
  if (!arg) fail("usage: npm-adapter.mjs pack <out.tgz>");
  pack(arg);
} else if (command === "verify-tarball") {
  if (!arg) fail("usage: npm-adapter.mjs verify-tarball <file.tgz>");
  verifyTarball(arg);
} else {
  fail(`unknown command: ${command}`);
}
