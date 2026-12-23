// 同じ要求を Node 版と C++ 候補に送り、応答・書き込んだ行・外部への要求を突き合わせる。
//   node scripts/cpp-parity/run.mjs            cpp/parity/*.mjs をすべて実行
//   node scripts/cpp-parity/run.mjs groups     名前を指定して実行
//   node scripts/cpp-parity/run.mjs groups -v  Node 版の応答も表示
//   ACTIO_PARITY_TZ=Asia/Tokyo node scripts/cpp-parity/run.mjs  両方の TZ を変えて流す (既定は UTC)
//   node scripts/cpp-parity/run.mjs --handover  各 suite の途中で backend を同じ DB のまま入れ替える。Node → C++ (切り替え) と
//                                               C++ → Node (切り戻し) の両方を、Node を途中で起動し直した結果と比べる
//   node scripts/cpp-parity/run.mjs --record     差が無かった suite を cpp/golden に記録する。Node 版を消したあとは actio_golden がこれと比べる
//   node scripts/cpp-parity/run.mjs --write-schema  本番の DB を調べる SQL (cpp/sql) を作り直してから、すべて実行
// 先に scripts/cpp-cloud.sh と scripts/cpp-parity/node-ref.mjs を実行しておく。
// DB は使い捨ての PostgreSQL を 127.0.0.1 に立て、suite ごとに同じ初期状態を 2 つ作る。本番の DB には接続しない。
// suite の書き方は cpp/parity/README.md。
import { execFileSync, spawn } from "node:child_process";
import { createHash } from "node:crypto";
import { existsSync, mkdirSync, mkdtempSync, openSync, readdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { createServer } from "node:http";
import { createServer as createTcp } from "node:net";
import { homedir, tmpdir, userInfo } from "node:os";
import { join, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { checkSql, keepFile, schemaSql, undeclaredSql, usedTables } from "./schema-sql.mjs";
import { loadAgain, record, saveBase } from "./record.mjs";

const root = resolve(fileURLToPath(new URL("../../", import.meta.url)));
const work = process.env.ACTIO_CPP_WORK ?? join(homedir(), ".cache/actio-cpp");
const nodeRef = join(work, "node-ref");
// 判定の中身が読み取れる suite は、非公開の submodule の側に置く。
const suites = [join(root, "cpp/parity"), join(process.env.ACTIO_TERPSICHORE_DIR ?? join(root, "lib/terpsichore"), "cpp/parity")];
const binary = process.env.ACTIO_CPP_BINARY ?? findBinary();
const wanted = process.argv.slice(2).filter(name => !name.startsWith("-"));
const verbose = process.argv.includes("-v");
const rewrite = process.argv.includes("--write-schema");
const handover = process.argv.includes("--handover");
const recording = process.argv.includes("--record");
const variants = handover ? [["node", "node"], ["node", "cpp"], ["cpp", "node"]] : [["node"], ["cpp"]];
const scratch = mkdtempSync(join(tmpdir(), "actio-parity-"));
const cleanups = [];
const lockHash = createHash("sha256").update(readFileSync(join(root, "package-lock.json"))).digest("hex");
if (!existsSync(join(nodeRef, ".lock")) || readFileSync(join(nodeRef, ".lock"), "utf8") !== lockHash)
  throw new Error("Node 版の写しが無いか、依存の版が package-lock.json と合いません。node scripts/cpp-parity/node-ref.mjs を実行してください");

function findBinary() {
  const builds = readdirSync(work).filter(name => name.startsWith("build-")).map(name => join(work, name, "actio_backend"));
  const id = execFileSync("sh", ["-c", `printf '%s' "$1" | cksum | cut -d' ' -f1`, "sh", root], { encoding: "utf8" }).trim();
  const own = builds.find(path => path.includes(`build-${id}/`) && existsSync(path));
  if (!own) throw new Error("C++ 候補がありません。scripts/cpp-cloud.sh build を先に実行してください");
  return own;
}
// 2 つの suite が並んで起動するので、いちど渡した番号は渡さない。重なると、片方の要求がもう片方の backend に届く。
const issued = new Set();
const freePort = () => new Promise((done, fail) => {
  const server = createTcp();
  server.once("error", fail);
  server.listen(0, "127.0.0.1", () => {
    const { port } = server.address();
    const taken = issued.has(port);
    issued.add(port);
    server.close(() => done(taken ? freePort() : port));
  });
});

// ── PostgreSQL ─────────────────────────────────────────────
const bin = process.env.POSTGRES_BIN ?? `/usr/lib/postgresql/${readdirSync("/usr/lib/postgresql").sort().at(-1)}/bin`;
const pgPort = await freePort();
const asPostgres = (command, args) => userInfo().uid === 0
  ? execFileSync("setpriv", ["--reuid=postgres", "--regid=postgres", "--clear-groups", command, ...args], { stdio: ["ignore", "pipe", "pipe"], cwd: "/" })
  : execFileSync(command, args, { stdio: ["ignore", "pipe", "pipe"], cwd: "/" });
const url = name => `postgres://postgres@127.0.0.1:${pgPort}/${name}`;
const sql = (name, text) => execFileSync(join(bin, "psql"), ["-X", "-q", "-v", "ON_ERROR_STOP=1", "-At", url(name)],
  { input: `SET client_min_messages = warning;\n${text}`, encoding: "utf8", maxBuffer: 64 * 1024 * 1024 });

function startPostgres() {
  const data = join(scratch, "pg");
  mkdirSync(data);
  if (userInfo().uid === 0) { execFileSync("chown", ["postgres", data]); execFileSync("chmod", ["755", scratch]); }
  asPostgres(join(bin, "initdb"), ["-D", data, "-U", "postgres", "-A", "trust", "-E", "UTF8", "--locale=C.UTF-8", "--no-sync"]);
  cleanups.push(() => { try { asPostgres(join(bin, "pg_ctl"), ["-D", data, "-m", "immediate", "stop"]); } catch { /* 起動前に失敗した */ } });
  asPostgres(join(bin, "pg_ctl"), ["-D", data, "-w", "-l", join(data, "log"), "-o",
    `-p ${pgPort} -k ${data} -c listen_addresses=127.0.0.1 -c fsync=off -c synchronous_commit=off`, "start"]);
}

// ── backend の起動 ──────────────────────────────────────────
async function start(kind, database, env) {
  const port = await freePort();
  const log = openSync(join(scratch, `${kind}-${database}.log`), "a");
  const values = { PATH: process.env.PATH, HOME: scratch, TZ: process.env.ACTIO_PARITY_TZ ?? "UTC", ACTIO_PORT: String(port), ACTIO_LOCAL_MODE: "1",
    DATABASE_URL: url(database), DB_DIALECT: "postgres", SECRETS_PROVIDER: "env", NODE_ENV: "development",
    FRONTEND_URL: "http://127.0.0.1:17881", ...env };
  const child = kind === "node"
    ? spawn(process.execPath, ["--import", "tsx", "src/bootstrap.ts"], { cwd: nodeRef, env: values, stdio: ["ignore", log, log] })
    : spawn(binary, [], { cwd: scratch, env: values, stdio: ["ignore", log, log] });
  const stop = () => new Promise(done => {
    if (child.exitCode !== null || child.signalCode) return done();
    child.once("exit", done); child.kill("SIGTERM"); setTimeout(() => child.kill("SIGKILL"), 1500).unref();
  });
  cleanups.push(() => child.kill("SIGKILL"));
  const origin = `http://127.0.0.1:${port}`;
  for (let attempt = 0; attempt < 300; ++attempt) {
    if (child.exitCode !== null) break;
    try {
      if ((await fetch(`${origin}/api/health/live`)).ok) {
        // 番号の重なりで起動に失敗した backend の代わりに、ほかのプロセスが答えたのではないことを確かめる。
        await new Promise(done => setTimeout(done, 50));
        if (child.exitCode === null) return { origin, stop };
      }
    } catch { /* まだ起動していない */ }
    await new Promise(done => setTimeout(done, 100));
  }
  throw new Error(`${kind} が起動しません:\n${readFileSync(join(scratch, `${kind}-${database}.log`), "utf8").slice(-3000)}`);
}

// 外部サービスの代役。受けた要求を記録し、suite の関数が返す {status, headers, json|text} を返す。
async function startMock(handler) {
  const calls = [], exchanges = [];
  const server = createServer((request, response) => {
    const chunks = [];
    request.on("data", chunk => chunks.push(chunk));
    request.on("end", async () => {
      const call = { method: request.method, path: request.url, headers: request.headers, body: Buffer.concat(chunks).toString() };
      const { host, connection, "accept-encoding": _e, "user-agent": _u, "content-length": _l, "accept-language": _a,
        "sec-fetch-mode": _s, ...headers } = request.headers;
      calls.push({ method: call.method, path: call.path, headers, body: parse(call.body) });
      const exchange = { call, reply: null, own: `http://127.0.0.1:${server.address().port}`, ms: Date.now() };
      exchanges.push(exchange);
      const reply = await handler(call) ?? { status: 404, json: { error: "not mocked" } };
      // 代役が持つ値はあとで変わるので、返した時の文を覚える。
      const text = reply.text ?? JSON.stringify(reply.json ?? {});
      const type = reply.text === undefined ? "application/json" : "text/plain";
      Object.assign(exchange, { reply: { status: reply.status ?? 200, type, headers: reply.headers, text }, ms: Date.now() - exchange.ms });
      response.writeHead(reply.status ?? 200, { "content-type": type, ...reply.headers });
      response.end(text);
    });
  });
  await new Promise(done => server.listen(0, "127.0.0.1", done));
  cleanups.push(() => server.close());
  return { url: `http://127.0.0.1:${server.address().port}`, calls, exchanges, close: () => { server.closeAllConnections(); server.close(); } };
}

// WebSocket のコマンドを 1 つずつ送り、その応答 (module_response か error) を待つ。通知は届いた順に別に溜める。
async function openSocket(origin, path) {
  const socket = new WebSocket(origin.replace("http", "ws") + path);
  const pushed = [], waiting = [];
  let closed = null;
  const settle = message => { const next = waiting.shift(); if (next) next(message); };
  socket.onmessage = event => {
    const message = parse(event.data);
    if (message.type === "notification") pushed.push(message);
    else if (message.type !== "ping") settle(message);
  };
  socket.onclose = event => { closed = { type: "closed", code: event.code, reason: event.reason }; while (waiting.length) settle(closed); };
  socket.onerror = () => {};
  const receive = () => closed ? Promise.resolve(closed) : new Promise((done, fail) => {
    const timer = setTimeout(() => fail(new Error(`${path} の応答がありません`)), 15_000);
    waiting.push(message => { clearTimeout(timer); done(message); });
  });
  const connected = await receive();
  return { pushed, connected, close: () => socket.close(),
    send: message => { const answer = receive(); if (!closed) socket.send(JSON.stringify(message)); return answer; } };
}

// ── 比較 ────────────────────────────────────────────────────
const parse = text => { try { return JSON.parse(text); } catch { return text; } };
const runStarted = Date.now();
// 生成された UUID は出た順の番号に、実行中の時刻 (文字列・秒・ミリ秒) は印に置き換える。それ以外の違いはすべて差として出す。
function normalizer(replacements) {
  const seen = new Map();
  // 最初に 1 度だけ作る DB の行の時刻も、実行中の時刻に数える。
  const started = runStarted - 60_000;
  const text = value => {
    for (const [from, to] of replacements) value = value.replaceAll(from, to);
    return value
      .replace(/\b[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}\b/g, id => {
        if (!seen.has(id)) seen.set(id, `<uuid ${seen.size + 1}>`);
        return seen.get(id);
      })
      .replace(/\d{4}-\d\d-\d\d[T ]\d\d:\d\d:\d\d(\.\d+)?(Z|\+00(:00)?)?/g, at => {
        const time = Date.parse(at.replace(" ", "T").replace(/(Z|\+00(:00)?)?$/, "Z"));
        return time >= started && time <= Date.now() + 60_000 ? "<now>" : at;
      })
      .replace(/\b\d{13}\b/g, at => recent(Number(at)) ? "<now>" : at);
  };
  const recent = value => (value >= started && value <= Date.now() + 60_000)
    || (value >= started / 1000 && value <= Date.now() / 1000 + 60);
  const walk = value => typeof value === "string" ? text(value)
    : typeof value === "number" && recent(value) ? "<now>"
    : Array.isArray(value) ? value.map(walk)
    : value && typeof value === "object" ? Object.fromEntries(Object.entries(value).map(([key, entry]) => [text(key), walk(entry)]))
    : value;
  return walk;
}
function differences(expected, actual, path = "") {
  if (Object.is(expected, actual)) return [];
  if (expected && actual && typeof expected === "object" && typeof actual === "object" && Array.isArray(expected) === Array.isArray(actual)) {
    return [...new Set([...Object.keys(expected), ...Object.keys(actual)])]
      .flatMap(key => differences(expected[key], actual[key], `${path}/${key}`));
  }
  const show = value => value === undefined ? "(なし)" : JSON.stringify(value)?.slice(0, 300);
  return [`${path || "/"}\n      node: ${show(expected)}\n      c++:  ${show(actual)}`];
}

// 時刻や UUID から作る値 (指紋、カーソル) を、有無だけの比較に落とす。"tasks.*.fingerprint" のように書く。
function mask(value, path) {
  const [head, ...rest] = path.split(".");
  if (!value || typeof value !== "object") return;
  for (const key of head === "*" ? Object.keys(value) : [head]) {
    if (!(key in value)) continue;
    if (rest.length) mask(value[key], rest.join("."));
    else if (value[key] !== null) value[key] = `<${typeof value[key]}>`;
  }
}

// `kinds` が 2 つなら、要求の半分で 1 つ目を止め、同じ DB で 2 つ目を起動して続ける。
async function drive(kinds, suite, database) {
  const mocks = {};
  for (const [name, handler] of Object.entries(suite.mocks ?? {})) mocks[name] = await startMock(handler);
  // 入れ替えの照合では、C++ 版も Node 版と同じく、起動時の定期処理を動かす。
  const env = { ...handover && { ACTIO_BACKGROUND_JOBS: "1" }, ...suite.env, ...Object.fromEntries(Object.entries(mocks).map(([name, mock]) => [name, mock.url])) };
  let server = await start(kinds[0], database, env);
  const replacements = [[server.origin, "<actio>"], ...Object.entries(mocks).map(([name, mock]) => [mock.url, `<${name}>`])];
  const normalize = normalizer(replacements);
  const saved = {};
  const fill = value => typeof value === "string" ? value.replace(/\{\{(\w+)\}\}/g, (_, key) => saved[key]) : value;
  const fillAll = value => JSON.parse(fill(JSON.stringify(value ?? null)));
  const results = [];
  let socket = null;
  const pushed = [];
  // 決まった時間を待ち、そのあと外部への要求が 1 秒途切れるまで待つ。途中で止めると、進み具合の差が結果の差に見える。
  const settle = async least => {
    await new Promise(done => setTimeout(done, least));
    const total = () => Object.values(mocks).reduce((sum, mock) => sum + mock.calls.length, 0);
    for (let round = 0, last = -1; round < 30 && last !== total(); ++round) {
      last = total();
      await new Promise(done => setTimeout(done, 1000));
    }
  };
  const replace = async () => {
    await settle(suite.settleMs ?? 0);
    leave();
    await server.stop();
    server = await start(kinds[1], database, env);
    replacements.push([server.origin, "<actio>"]);
    await settle(suite.settleMs ?? 1000);
  };
  const leave = () => { pushed.push(...socket?.pushed ?? []); socket?.close(); socket = null; };
  for (const [index, step] of suite.steps.entries()) {
    if (kinds.length > 1 && index === Math.ceil(suite.steps.length / 2)) await replace();
    if (step.ws) {
      // {ws: "connect", path?} は接続の応答、{ws: "module.action", payload} はコマンドの応答を比べる。
      const connecting = step.ws === "connect";
      if (connecting || !socket) { leave(); socket = await openSocket(server.origin, fill(connecting && step.path || "/ws")); }
      const [module, ...action] = step.ws.split(".");
      const body = connecting ? socket.connected
        : await socket.send({ type: "module_request", module, action: action.join("."), payload: fillAll(step.payload) });
      for (const [key, path] of Object.entries(step.save ?? {})) saved[key] = path.split(".").reduce((value, part) => value?.[part], body);
      for (const path of step.volatile ?? []) mask(body, path);
      results.push((step.differs ? normalizer(replacements) : normalize)({ status: "ws", body }));
      continue;
    }
    const headers = Object.fromEntries(Object.entries(step.headers ?? {}).map(([key, value]) => [key, fill(value)]));
    const raw = step.body === undefined ? undefined : fill(typeof step.body === "string" ? step.body : JSON.stringify(step.body));
    if (raw !== undefined && !Object.keys(headers).some(key => key.toLowerCase() === "content-type")) headers["content-type"] = "application/json";
    const response = await fetch(server.origin + fill(step.path), { method: step.method ?? "GET", headers, body: raw, redirect: "manual" });
    const body = parse(await response.text());
    for (const [key, path] of Object.entries(step.save ?? {})) saved[key] = path.split(".").reduce((value, part) => value?.[part], body);
    const shown = Object.fromEntries((step.compareHeaders ?? ["content-type"]).map(name =>
      [name, response.headers.get(name)?.toLowerCase().replace(/;\s*charset=utf-8$/, "") ?? null]));
    for (const path of step.volatile ?? []) mask(body, path);
    // 決めた違いの応答は別に番号を振る。片方にだけ出た UUID で、以後の番号がずれないようにする。
    results.push((step.differs ? normalizer(replacements) : normalize)({ status: response.status, headers: shown, body: step.ignoreBody ? "(比較しない)" : body }));
  }
  if (kinds.length > 1 && !suite.steps.length) await replace();
  if (suite.settleMs) await settle(suite.settleMs);
  leave();
  const pushes = normalize(pushed);
  await server.stop();
  const tables = {};
  for (const table of suite.tables ?? []) {
    const { query, volatile = [] } = typeof table === "string" ? { query: table } : table;
    const statement = /\s/.test(query) ? query : `SELECT * FROM ${query}`;
    // 時刻は UTC で読む。どのタイムゾーンで動かしても、実行中の時刻を見分けられる。
    const rows = sql(database, `SET TimeZone = 'UTC'; SELECT to_jsonb(q) FROM (${statement}) q;`).split("\n").filter(Boolean).map(row => JSON.parse(row));
    for (const row of rows) for (const path of volatile) mask(row, path);
    // 並びは UUID と時刻を伏せた内容で決め、番号はそのあとで振る。
    const order = row => JSON.stringify(normalizer(replacements)(row)).replace(/<uuid \d+>/g, "<uuid>");
    if (!/order by/i.test(query)) rows.sort((a, b) => order(a) < order(b) ? -1 : 1);
    tables[query] = rows.map(normalize);
  }
  // suite.calls(要求, 代役の名前) が null を返した要求は比べない。ほかの担当の定期処理が同じ宛先へ送る分を除く。
  const compared = (name, mock) => suite.calls ? mock.calls.map(call => suite.calls(call, name)).filter(Boolean) : mock.calls;
  const calls = Object.fromEntries(Object.entries(mocks).map(([name, mock]) => [name, normalize(compared(name, mock))]));
  for (const mock of Object.values(mocks)) mock.close();
  return { results, tables, calls, pushes, exchanges: Object.fromEntries(Object.entries(mocks).map(([name, mock]) => [name, mock.exchanges])) };
}

async function compare({ name, copies, id, file, reloaded }) {
  const begun = Date.now();
  const suite = copies[0];
  const lines = [];
  let bad = 0, known = 0;
  const report = (label, diff, reason) => {
    if (!diff.length) return;
    if (reason) { ++known; lines.push(`  ~ ${label}: 決めた違い (${reason})`); return; }
    ++bad; lines.push(`  ✗ ${label}\n    ${diff.join("\n    ")}`);
  };
  // 比べる組。先頭が基準の Node 版で、残りをそれと突き合わせる。
  const [node, ...others] = await Promise.all(variants.map((kinds, position) => drive(kinds, copies[position], `${id}_${kinds.join("_")}`)));
  const label = step => step.name ?? (step.ws ? `WS ${step.ws}` : `${step.method ?? "GET"} ${step.path}`);
  // 両方が同じ誤りを返しただけの suite に気付けるよう、-v で Node 版の応答を並べる。
  if (verbose) suite.steps.forEach((step, index) =>
    lines.push(`  ${node.results[index].status} ${label(step)}: ${JSON.stringify(node.results[index].body)?.slice(0, 160)}`));
  others.forEach((other, position) => {
    const prefix = handover ? `[${variants[position + 1].join(" → ")}] ` : "";
    suite.steps.forEach((step, index) => {
      const pair = [node.results[index], other.results[index]];
      // 両方が 500 番台なら応答が同じでも照合になっていない。Node がそう答えると確かめた経路だけ fails に理由を書く。
      const broken = !step.fails && pair.every(({ status }) => status >= 500) ? [`両方が ${pair[0].status}・${pair[1].status} を返しました: ${JSON.stringify(pair[0].body)?.slice(0, 200)}`] : [];
      report(prefix + label(step), [...broken, ...differences(...pair)], step.differs);
    });
    for (const query of Object.keys(node.tables)) report(`${prefix}行 ${query}`, differences(node.tables[query], other.tables[query]));
    report(`${prefix}WebSocket の通知`, differences(node.pushes, other.pushes));
    for (const mock of Object.keys(node.calls)) report(`${prefix}外部への要求 ${mock}`, differences(node.calls[mock], other.calls[mock]));
  });
  if (recording && !bad) {
    try { record({ file, suite, ...reloaded, start: begun, node, cpp: others[0], exchanges: node.exchanges, commit: nodeCommit }); }
    catch (error) { ++bad; lines.push(`  ✗ ${error.message}`); }
  }
  console.log([...lines, `${bad ? "✗" : "✓"} ${name}: ${suite.steps.length} 要求, 差 ${bad}, 決めた違い ${known}`].join("\n"));
  return bad;
}

// 記録に残す、もとにした Node 版のコミット。
const nodeCommit = execFileSync("git", ["-C", root, "log", "-1", "--format=%h", "--", "src", "modules", "package-lock.json"], { encoding: "utf8" }).trim();
let failed = 0;
try {
  startPostgres();
  // Node 版の起動時の migration が作るスキーマを、両方の初期状態に使う。
  sql("postgres", "CREATE DATABASE base;");
  await (await start("node", "base", {})).stop();
  // Node の起動時 migration が作らない表 (webhook・通知・設定・予定など) は、宣言されたスキーマから足す。
  // drizzle-kit push は確認の入力を求めて止まっても終了コードが 0 なので使わず、足りない表の文だけを流して確かめる。
  const tables = () => new Set(sql("base", "SELECT table_name FROM information_schema.tables WHERE table_schema = 'public';").split("\n"));
  const statements = execFileSync(join(nodeRef, "node_modules/.bin/drizzle-kit"), ["export"], { cwd: nodeRef, encoding: "utf8",
    env: { PATH: process.env.PATH, HOME: scratch, DB_DIALECT: "postgres", DATABASE_URL: url("base") } })
    .replaceAll("--> statement-breakpoint", "").split(/;\s*\n/).map(text => text.trim()).filter(Boolean);
  const target = text => /^(?:CREATE TABLE|ALTER TABLE|CREATE (?:UNIQUE )?INDEX .*? ON) "(\w+)"/.exec(text)?.[1];
  const declared = statements.filter(text => text.startsWith("CREATE TABLE")).map(target);
  if (!declared.length || statements.some(text => !target(text))) throw new Error("宣言されたスキーマを読めません (drizzle-kit export)");
  const present = tables();
  const extensions = readFileSync(join(root, "cpp/sql/issue_extensions.sql"), "utf8");
  const extended = [...extensions.matchAll(/CREATE TABLE IF NOT EXISTS (\w+)/g)].map(([, name]) => name);
  const used = usedTables(root, new Set([...present, ...declared, ...extended]));
  // 本番の DB に流す SQL を、そのまま照合用の DB に使って確かめる。2 回流せることと、検査が不足を見つけることも見る。
  const undeclaredFile = join(root, "cpp/sql/node_undeclared.sql"), checkFile = join(root, "cpp/sql/check_schema.sql");
  const undeclared = used.filter(name => !present.has(name) && !extended.includes(name));
  keepFile(undeclaredFile, undeclaredSql(statements, undeclared), rewrite);
  sql("postgres", "CREATE DATABASE started TEMPLATE base;");
  for (let pass = 0; pass < 2; ++pass) sql("base", readFileSync(undeclaredFile, "utf8") + extensions);
  const now = tables();
  sql("base", statements.filter(text => !now.has(target(text))).map(text => `${text};`).join("\n"));
  const missing = [...declared, ...extended].filter(name => !tables().has(name));
  if (missing.length) throw new Error(`照合用の DB に表が足りません: ${missing.join(", ")}`);
  keepFile(checkFile, checkSql(text => sql("base", text).split("\n").filter(Boolean), used), rewrite);
  const problems = name => sql(name, readFileSync(checkFile, "utf8")).split("\n").filter(Boolean);
  const lacking = [...undeclared, ...extended.filter(name => !present.has(name))].sort().map(name => `表が無い|${name}|`);
  if (problems("base").length) throw new Error(`check_schema.sql がそろった DB で不足を返しました: ${problems("base").join(", ")}`);
  if (problems("started").join() !== lacking.join()) throw new Error(`check_schema.sql の結果が違います: ${problems("started").join(", ")}`);
  const large = () => sql("started", readFileSync(join(root, "cpp/sql/check_rows.sql"), "utf8")).split("\n").filter(Boolean).map(row => row.split("|")[0]);
  const none = large();
  sql("started", `INSERT INTO tasks(id, owner_id, title, description) VALUES ('small', 'o', 't', repeat('a', 900000)), ('large', 'o', 't', repeat('あ', 350000));`);
  if (none.length || large().join() !== "large") throw new Error(`check_rows.sql の結果が違います: ${none} / ${large()}`);
  sql("postgres", "SELECT pg_terminate_backend(pid) FROM pg_stat_activity WHERE datname = 'base';");
  // 担当が seed と SQL を書くときに読む、いまの表定義。
  const dump = execFileSync(join(bin, "pg_dump"), ["--schema-only", "--no-owner", "--no-privileges", url("base")], { encoding: "utf8" });
  writeFileSync(join(work, "schema.sql"), dump);
  keepFile(join(root, "cpp/sql/schema.sql"), schemaSql(dump), rewrite);
  // Node 版が起動時に入れる行。記録を流す DB に、schema.sql のあとで入れる。
  if (recording) saveBase(join(root, "cpp/golden"), execFileSync(join(bin, "pg_dump"), ["--data-only", "--column-inserts", "--no-owner", url("base")], { encoding: "utf8" }));
  const files = new Map(suites.filter(existsSync).flatMap(dir => readdirSync(dir).filter(file => file.endsWith(".mjs"))
    .map(file => [file.slice(0, -4), join(dir, file)])));
  const names = [...files.keys()].sort();
  for (const name of wanted) if (!names.includes(name)) throw new Error(`suite がありません: ${name}`);
  const queue = [];
  for (const name of wanted.length ? wanted : names) {
    // 代役が持つ状態を組どうしで共有しないよう、組ごとに読み込む。
    const copies = await Promise.all(variants.map(async (_, copy) => (await import(`${pathToFileURL(files.get(name)).href}?copy=${copy}`)).default));
    const suite = copies[0];
    const id = name.replace(/\W/g, "_");
    for (const database of variants.map(kinds => `${id}_${kinds.join("_")}`)) {
      sql("postgres", `CREATE DATABASE ${database} TEMPLATE base;`);
      if (suite.seed) sql(database, suite.seed);
    }
    const file = files.get(name);
    queue.push({ name, copies, id, file, reloaded: recording && await loadAgain(file) });
  }
  // suite ごとに DB も backend も別なので、2 つずつ並べて進める。
  await Promise.all([0, 1].map(async () => {
    for (let next = queue.shift(); next; next = queue.shift()) { const bad = await compare(next); failed += bad; }
  }));
  // C++ 版が比較のあいだに記録した契約に、違反があってはならない。
  const observed = join(scratch, "logs/contracts.jsonl");
  const broken = !existsSync(observed) ? [] : readFileSync(observed, "utf8").split("\n").filter(Boolean)
    .map(line => JSON.parse(line)).filter(entry => entry.msg !== "contract observed");
  for (const entry of new Set(broken.map(entry => `${entry.ctx.contract} ${entry.msg} (${entry.ctx.where})`))) console.log(`✗ 契約: ${entry}`);
  if (broken.length) ++failed;
} finally {
  for (const cleanup of cleanups.reverse()) { try { cleanup(); } catch { /* 片付けの失敗は結果を変えない */ } }
  if (process.env.ACTIO_PARITY_KEEP) console.log(`記録: ${scratch}`);
  else rmSync(scratch, { recursive: true, force: true });
}
process.exit(failed ? 1 : 0);
