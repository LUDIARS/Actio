// Node 版 Actio を、応答照合の基準として隔離した場所で動かせるようにする。
//   node scripts/cpp-parity/node-ref.mjs   -> $ACTIO_CPP_WORK/node-ref に写しを作り、依存を入れてビルドする
//
// @ludiars/* は認証の要る GitHub Packages にあるので、リポジトリ内のソースで置き換える。
// 置き換えられないもの (schedula の各モジュール、cernere-service-adapter) は、照合する経路では使わない。
// 元のリポジトリの package.json と lock は変えない。
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, symlinkSync, writeFileSync } from "node:fs";
import { homedir } from "node:os";
import { join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const root = resolve(fileURLToPath(new URL("../../", import.meta.url)));
const work = process.env.ACTIO_CPP_WORK ?? join(homedir(), ".cache/actio-cpp");
const target = join(work, "node-ref");
const json = path => JSON.parse(readFileSync(path, "utf8"));
const save = (path, value) => writeFileSync(path, `${JSON.stringify(value, null, 2)}\n`);
const run = (command, args) => execFileSync(command, args, { cwd: target, stdio: ["ignore", "ignore", "inherit"] });

if (!existsSync(join(root, "lib/terpsichore/package.json")) || !existsSync(join(root, "lib/vestigium/package.json")))
  throw new Error("lib/terpsichore と lib/vestigium が空です。git submodule update --init を先に実行してください");

mkdirSync(target, { recursive: true });
rmSync(join(target, ".lock"), { force: true });
for (const entry of ["src", "modules", "modules-ext", "packages", "services", "lib", "contracts", "tests", "scripts",
  "package.json", "package-lock.json", "tsconfig.json", "vitest.config.ts", "drizzle.config.ts", "excubitor.catalog.yaml"]) {
  rmSync(join(target, entry), { recursive: true, force: true });
  cpSync(join(root, entry), join(target, entry), {
    recursive: true, filter: source => !/[\\/](node_modules|\.git|dist)$/.test(source),
  });
}

const manifest = json(join(target, "package.json"));
const lock = json(join(target, "package-lock.json"));
const locked = lock.packages;
for (const section of ["dependencies", "devDependencies"]) {
  for (const name of Object.keys(manifest[section])) {
    if (name.startsWith("@ludiars/")) delete manifest[section][name];
    else manifest[section][name] = locked[`node_modules/${name}`]?.version ?? manifest[section][name];
  }
}
const local = { "@ludiars/schedula-sdk": "packages/sdk", "@ludiars/terpsichore": "lib/terpsichore",
  "@ludiars/vestigium": "lib/vestigium", "@ludiars/cernere-id-service": "packages/id-service",
  "@ludiars/cernere-service-adapter": "packages/service-adapter-stub" };
// npm は file: の依存同士をたどると落ちることがあるので、外の依存だけを入れ、中のパッケージは後でリンクする。
for (const path of Object.values(local)) {
  const file = join(target, path, "package.json");
  if (!existsSync(file)) continue;
  const { dependencies = {}, devDependencies = {} } = json(file);
  for (const [name, version] of Object.entries({ ...devDependencies, ...dependencies }))
    if (!name.startsWith("@ludiars/") && !manifest.devDependencies[name]) manifest.dependencies[name] ??= version;
}
save(join(target, "package.json"), manifest);
// 応答は zod や drizzle の版でも変わるので、lock の版をそのまま入れる。外すのは @ludiars/* と、後でリンクする中のパッケージだけ。
const external = path => /^node_modules\//.test(path) && !path.startsWith("node_modules/@ludiars/");
lock.packages = Object.fromEntries(Object.entries(locked).filter(([path]) => external(path)));
lock.packages = { "": { ...locked[""], dependencies: manifest.dependencies, devDependencies: manifest.devDependencies }, ...lock.packages };
save(join(target, "package-lock.json"), lock);

const idService = join(target, "packages/id-service/package.json");
save(idService, { ...json(idService), name: "@ludiars/cernere-id-service" });
// 起動時に環境変数が無ければ使われない peer adapter。型と名前だけを満たす。
const stub = join(target, "packages/service-adapter-stub");
mkdirSync(stub, { recursive: true });
save(join(stub, "package.json"), { name: "@ludiars/cernere-service-adapter", version: "0.0.0", type: "module",
  main: "index.js", types: "index.d.ts" });
writeFileSync(join(stub, "index.js"), "export class PeerAdapter { constructor() { throw new Error('peer adapter is not available in the parity copy'); } }\n");
writeFileSync(join(stub, "index.d.ts"), "export type PeerHandler = (caller: any, payload: any, ...rest: any[]) => any;\nexport declare class PeerAdapter { constructor(...args: any[]); on: any; start: any; stop: any; }\n");

run("npm", ["install", "--no-audit", "--no-fund", "--ignore-scripts", "--legacy-peer-deps", "--loglevel=error"]);
// npm install は lock に無い版を黙って選ぶことがある。基準が動かないよう、入った版を lock と突き合わせて止める。
const moved = Object.entries(lock.packages).filter(([path]) => path && existsSync(join(target, path, "package.json")))
  .map(([path, { version }]) => [path, version, json(join(target, path, "package.json")).version])
  .filter(([, wanted, actual]) => wanted !== actual);
if (moved.length) throw new Error(`lock と違う版が入りました:\n${moved.map(([path, wanted, actual]) => `  ${path}: ${wanted} -> ${actual}`).join("\n")}`);
mkdirSync(join(target, "node_modules/@ludiars"), { recursive: true });
for (const [name, path] of Object.entries(local)) {
  const link = join(target, "node_modules", name);
  rmSync(link, { recursive: true, force: true });
  symlinkSync(join(target, path), link, "dir");
}
run("npm", ["rebuild", "better-sqlite3", "esbuild", "--loglevel=error"]);
for (const path of ["packages/sdk", "lib/vestigium"])
  run("npx", ["tsc", "-p", join(path, "tsconfig.json"), "--typeRoots", join(target, "node_modules/@types")]);
run("npx", ["tsc", "-p", "lib/terpsichore/tsconfig.build.json"]);
// run.mjs が、この写しがいまの lock で作られたかを確かめる印。
writeFileSync(join(target, ".lock"), createHash("sha256").update(readFileSync(join(root, "package-lock.json"))).digest("hex"));
console.log(target);
