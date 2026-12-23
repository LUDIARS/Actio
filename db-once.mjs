// Actio の DB に 1 回だけつないで、決まったことだけをして終わる。C++ 版への切り替えの確認と準備に使う。
//   node db-once.mjs check                  読むだけ。表の過不足、大きすぎるタスク、件数を書き出す (甲2・甲3)
//   node db-once.mjs dump                   読むだけ。DB の写しを 1 つのファイルに取る (乙2・丙1)
//   node db-once.mjs prepare <DB の名前>     足りない表を足し、いまの版を記録する (丙2)。ほかの DB につないでいたら何もしない
//   --ask を付けると、PostgreSQL のユーザー名とパスワードをその場で聞く。接続先と DB の名前は、動いている本番から調べる。
// 付けないときの接続先は、環境変数 DATABASE_URL から受け取る。値は、画面・結果・コマンドラインのどれにも出さない。
// どのモードも、本番の Actio (ポート 17880) がいまつないでいる DB と同じだと確かめてから進む。確かめられなければ止まる。
// ACTIO_DB_TARGET=test のときは逆に、本番の DB につないでいたら止まる (乙2の検査用の DB)。
//   ACTIO_DB_OUT  結果を書くフォルダ (必須)      ACTIO_DB_SQL  cpp/sql の場所 (必須)
//   ACTIO_DB_BIN  actio_admin のあるフォルダ (prepare だけ)      PG_BIN  psql のあるフォルダ。無ければ PostgreSQL の新しい版を探す
import { spawnSync } from "node:child_process";
import { appendFileSync, existsSync, mkdirSync, readdirSync, statSync, writeFileSync } from "node:fs";
import { lookup } from "node:dns/promises";
import { join } from "node:path";
import { createInterface } from "node:readline";

const ALLOWED = new Set(["app_settings", "comments", "custom_field_values", "issue_links", "my_plans", "notification_preferences",
  "notifications", "personal_events", "plans", "webhook_delivery_logs", "webhook_endpoints"]);
const LIBPQ = new Set(["sslmode", "sslrootcert", "sslcert", "sslkey", "sslnegotiation", "channel_binding", "application_name", "connect_timeout",
  "options", "client_encoding", "keepalives", "keepalives_idle", "keepalives_interval", "keepalives_count", "target_session_attrs", "gssencmode", "require_auth"]);
const words = process.argv.slice(2), asks = words.includes("--ask"), [mode, wanted, ...rest] = words.filter(word => word !== "--ask");
const target = process.env.ACTIO_DB_TARGET || "production", port = process.env.ACTIO_DB_PRODUCTION_PORT || "17880";
const out = process.env.ACTIO_DB_OUT, sqlDir = process.env.ACTIO_DB_SQL, exe = process.platform === "win32" ? ".exe" : "";
let secrets = [], report = "";

const clean = text => secrets.reduce((all, value) => all.replaceAll(value, "[伏せた]"), String(text));
const say = text => { const line = clean(text).trimEnd(); console.log(line); if (report) appendFileSync(report, line + "\n"); };
class Stop extends Error {}

function tools() {
  if (process.env.PG_BIN) return process.env.PG_BIN;
  const base = join(process.env.ProgramFiles ?? "C:\\Program Files", "PostgreSQL");
  const found = existsSync(base) ? readdirSync(base).filter(v => existsSync(join(base, v, "bin", "psql.exe"))).sort((a, b) => Number(b) - Number(a)) : [];
  if (!found.length) throw new Stop("psql が見つかりません。PG_BIN にフォルダを指定してください");
  return join(base, found[0], "bin");
}

const LOOPBACK = new Set(["127.0.0.1", "localhost", "::1", "::ffff:127.0.0.1"]);
const hide = values => { secrets = [...new Set([...secrets, ...values])].filter(value => value.length > 2).sort((a, b) => b.length - a.length); };

/** 接続先を、libpq が読む環境変数に分ける。コマンドラインに書くと、ほかのプロセスから見えるため。 */
function connection() {
  const raw = process.env.DATABASE_URL ?? "";
  hide([raw]);
  let url; try { url = new URL(raw); } catch { throw new Stop("DATABASE_URL が無いか、読めません"); }
  if (!/^postgres(ql)?:$/.test(url.protocol)) throw new Stop("DATABASE_URL が PostgreSQL のものではありません");
  const part = text => decodeURIComponent(text), password = part(url.password), user = part(url.username), host = part(url.hostname).replace(/^\[|\]$/g, "");
  const local = LOOPBACK.has(host);
  hide([password, url.password, ...(local ? [] : [host])]);
  const env = { ...process.env, PGHOST: host, PGPORT: url.port || "5432", PGUSER: user, PGPASSWORD: password, PGDATABASE: part(url.pathname.slice(1)) };
  for (const key of ["sslmode", "channel_binding", "sslrootcert"]) if (url.searchParams.get(key)) env["PG" + key.replace("_", "").toUpperCase()] = url.searchParams.get(key);
  const strange = [...url.searchParams.keys()].filter(key => !LIBPQ.has(key));
  return { env, local, strange };
}

const system = name => process.env.SystemRoot ? join(process.env.SystemRoot, "System32", name + ".exe") : name;
/** この PC の TCP の一覧。待ち受けは remote のポートが 0。 */
function sockets() {
  const split = text => { const at = text.lastIndexOf(":"); return { host: text.slice(0, at).replace(/^\[|\]$|%.*$/g, ""), port: text.slice(at + 1) }; };
  return run(system("netstat"), ["-ano"], process.env).split("\n").map(line => line.trim().split(/\s+/)).filter(row => row[0] === "TCP" && row.length === 5)
    .map(row => ({ local: split(row[1]), remote: split(row[2]), pid: row[4] }));
}
const processName = pid => /^"([^"]+)"/.exec(run(system("tasklist"), ["/FI", `PID eq ${pid}`, "/FO", "CSV", "/NH"], process.env))?.[1] ?? "";

/** 本番の Actio が開いている接続。先に 1 回読ませて、DB への接続を開かせる。値は何も読まない。 */
async function production() {
  try { await (await fetch(`http://127.0.0.1:${port}/api/ready`, { signal: AbortSignal.timeout(5000) })).arrayBuffer(); } catch { /* 下で、待ち受けが無いことが分かる */ }
  const all = sockets(), pid = all.find(row => row.remote.port === "0" && row.local.port === port)?.pid;
  return { running: Boolean(pid), all, open: all.filter(row => pid && row.pid === pid && row.remote.port !== "0" && row.local.port !== port) };
}

/** 画面に出さずに 1 行読む。 */
function secretLine(question) {
  process.stdout.write(question);
  return new Promise((resolve, reject) => {
    let line = ""; process.stdin.setRawMode(true); process.stdin.setEncoding("utf8"); process.stdin.resume();
    const finish = settle => { process.stdin.off("data", read); process.stdin.setRawMode(false); process.stdin.pause(); process.stdout.write("\n"); settle(); };
    const read = text => { for (const c of text) {
      if (c === "\u0003") return finish(() => reject(new Stop("取り消しました")));
      if (c === "\r" || c === "\n") return finish(() => resolve(line));
      line = c === "\u007f" || c === "\b" ? line.slice(0, -1) : line + c;
    } };
    process.stdin.on("data", read);
  });
}

/** 接続先は動いている本番から調べ、ログインだけを K.M. に聞く。パスワードを送る相手は、この PC の postgres に限る。 */
async function asked() {
  if (!process.stdin.isTTY) throw new Stop("--ask は、K.M. が開いた端末で流してください");
  const { running, all, open } = await production();
  if (!running) throw new Stop(`本番の Actio (ポート ${port}) が動いていないので、接続先を調べられません`);
  const servers = [...new Set(open.filter(row => LOOPBACK.has(row.remote.host)).map(row => row.remote.port))]
    .filter(remote => all.some(row => row.remote.port === "0" && row.local.port === remote && row.pid && /^postgres/i.test(processName(row.pid))));
  if (servers.length !== 1) throw new Stop(`本番がつないでいるこの PC の PostgreSQL が ${servers.length} 個です。1 個でないので進めません`);
  const reader = createInterface({ input: process.stdin, output: process.stdout });
  const user = await new Promise(resolve => reader.question("PostgreSQL のユーザー名 (そのまま Enter なら postgres): ", resolve)); reader.close();
  const password = await secretLine("パスワード (画面には出ません): "); hide([password, encodeURIComponent(password)]);
  return { env: { ...process.env, PGHOST: "127.0.0.1", PGPORT: servers[0], PGUSER: user.trim() || "postgres", PGPASSWORD: password, PGDATABASE: "" }, local: true, strange: [] };
}

function run(program, args, env, options = "") {
  const done = spawnSync(program, args, { env: options ? { ...env, PGOPTIONS: options } : env, encoding: "utf8", windowsHide: true, maxBuffer: 1 << 28 });
  if (done.error) throw new Stop(`${program} を起動できません: ${done.error.code}`);
  if (done.status !== 0) throw new Stop(`終了コード ${done.status}: ${(done.stderr || done.stdout).trim()}`);
  return done.stdout.trim();
}

/** 本番の接続の手元のポートを、DB の側から見えるポートと突き合わせる。同じ DB につないでいれば、必ず一致する。 */
async function sameAsProduction(env, local, query) {
  let blind = false;
  for (let turn = 0; turn < 5; ++turn) {
    const { running, open } = await production();
    if (!running) throw new Stop(`本番の Actio (ポート ${port}) が動いていないので、同じ DB か確かめられません。何もしていません`);
    const hosts = local ? LOOPBACK : new Set((await lookup(env.PGHOST, { all: true }).catch(() => [])).map(entry => entry.address));
    const mine = open.filter(row => row.remote.port === env.PGPORT && hosts.has(row.remote.host)).map(row => row.local.port);
    blind = mine.length > 0; if (!blind) continue;
    const rows = query(`SELECT datname, usename FROM pg_stat_activity WHERE client_port IN (${mine.map(Number).join(",")})`).split("\n").filter(Boolean).map(line => line.split("  "));
    const names = new Set(rows.map(row => row[0]));
    if (names.size === 1) return { database: rows[0][0], owner: rows[0][1] };
  }
  if (blind) throw new Stop("同じ DB か確かめられません。サーバーは同じですが、本番の接続が DB の側から見えません。何もしていません");
  return null;
}

async function main() {
  if (!["check", "dump", "prepare"].includes(mode) || (mode === "prepare") !== Boolean(wanted) || rest.length || !["production", "test"].includes(target))
    throw new Stop("使い方: db-once.mjs check | dump | prepare <DB の名前>  [--ask]");
  if (!out || !sqlDir) throw new Stop("ACTIO_DB_OUT と ACTIO_DB_SQL が要ります");
  mkdirSync(out, { recursive: true });
  const stamp = new Date().toISOString().replace(/[-:]|\.\d+/g, ""); const bin = tools(), psql = join(bin, "psql" + exe);
  report = join(out, `${mode}-${stamp}.txt`); writeFileSync(report, "");
  const { env, local, strange } = asks ? await asked() : connection();
  delete env.DATABASE_URL; Object.assign(env, { PGCLIENTENCODING: "UTF8", PGAPPNAME: "actio-db-once", PGCONNECT_TIMEOUT: "15" });
  // 管理者でつないだときも、表は本番の Actio が使う役で作る。
  let role = ""; const as = options => options + (role ? ` -c role=${role.replace(/[\\ ]/g, "\\$&")}` : "");
  const readOnly = "-c default_transaction_read_only=on -c statement_timeout=60000";
  const ask = (text, options = readOnly) => run(psql, ["-X", "-w", "-At", "-F", "  ", "-v", "ON_ERROR_STOP=1", "-c", text], env, as(options));
  const file = (name, options) => run(psql, ["-X", "-w", "-q", "-At", "-F", "  ", "-v", "ON_ERROR_STOP=1", "-f", join(sqlDir, name)], env, as(options));
  if (asks) env.PGDATABASE = "postgres";
  if (ask("SHOW transaction_read_only") !== "on") throw new Stop("読み取り専用になりません。何もしていません");
  const live = await sameAsProduction(env, local, ask);
  if (asks && live) env.PGDATABASE = live.database;
  const same = live?.database === ask("SELECT current_database()");
  if (target === "test" && same) throw new Stop("検査用のはずが、本番の DB につないでいます。何もしていません");
  if (target === "production" && !same) throw new Stop(`別の DB です。本番は、${live ? "同じサーバーのほかの DB" : "ほかのサーバー"} を使っています。何もしていません`);
  if (asks && live.owner !== env.PGUSER) role = live.owner;
  say(target === "test" ? "本番の DB ではない" : "本番の Actio がいまつないでいる DB と同じ");
  say(`DB の名前: ${ask("SELECT current_database()")}  サーバー: ${ask("SHOW server_version")}  場所: ${local ? "この PC" : "この PC の外"}  大きさ: ${ask("SELECT pg_size_pretty(pg_database_size(current_database()))")}`);
  if (strange.length) say(`注意: C++ 版が読めない項目が DATABASE_URL にあります: ${strange.join(", ")}`);

  const gaps = () => file("check_schema.sql", readOnly).split("\n").filter(Boolean);
  const isKnown = line => { const [problem, table] = line.split("  "); return problem === "表が無い" && ALLOWED.has(table); };
  if (mode === "check") {
    const found = gaps(), other = found.filter(line => !isKnown(line));
    say(`表が無い (丙2で足すもの): ${found.length - other.length} 個`); say(`ほかの違い: ${other.length} 個`); other.forEach(say);
    const large = ask("SELECT id, octet_length(to_jsonb(t)::text) FROM tasks t WHERE octet_length(to_jsonb(t)::text) > 1000000 ORDER BY id");
    say(`1 MB を超えるタスク: ${large ? large.split("\n").length : 0} 件`); if (large) say(large);
    for (const table of ["task_chat_lease", "tasks", "sprints", "pm_projects"]) say(`${table}: ${ask(`SELECT count(*) FROM ${table}`)}`);
    say(other.length || large || strange.length ? "結果: 違いがあります。切り替えを進めず報告してください" : "結果: 期待どおり");
  } else if (mode === "dump") {
    const copy = join(out, `actio-${stamp}.dump`);
    run(join(bin, "pg_dump" + exe), ["-w", "-Fc", "--no-owner", "--no-privileges", "-f", copy], env, as("-c default_transaction_read_only=on"));
    const items = run(join(bin, "pg_restore" + exe), ["--list", copy], env).split("\n").filter(line => line.includes("TABLE DATA")).length;
    say(`写し: ${copy}  ${(statSync(copy).size / 1048576).toFixed(1)} MB  表 ${items} 個`); say("結果: 期待どおり");
  } else {
    if (ask("SELECT current_database()") !== wanted) throw new Stop(`つないだ DB が ${wanted} ではありません。何もしていません`);
    const admin = join(process.env.ACTIO_DB_BIN ?? "", "actio_admin" + exe); if (!existsSync(admin)) throw new Stop("ACTIO_DB_BIN に actio_admin がありません。何もしていません");
    const other = gaps().filter(line => !isKnown(line)); if (other.length) { other.forEach(say); throw new Stop("足せない違いがあります。何もしていません"); }
    // 行のある表を待たせ続けないよう、鍵が取れなければ 10 秒であきらめる。
    for (const name of ["node_undeclared.sql", "issue_extensions.sql"]) file(name, "-c lock_timeout=10000 -c client_min_messages=warning");
    if (gaps().length) throw new Stop("表を足しても、まだ足りません");
    const url = asks ? `postgres://${[env.PGUSER, env.PGPASSWORD].map(encodeURIComponent).join(":")}@${env.PGHOST}:${env.PGPORT}/${encodeURIComponent(env.PGDATABASE)}` : process.env.DATABASE_URL;
    say(run(admin, ["db-apply", sqlDir], { ...process.env, DATABASE_URL: url, PGCLIENTENCODING: "UTF8" }));
    if (role) { const owner = role; role = ""; ask(`ALTER TABLE actio_schema_migrations OWNER TO "${owner.replaceAll('"', '""')}"`, "-c lock_timeout=10000"); }
    say("結果: 期待どおり");
  }
}

try { await main(); } catch (error) {
  say(error instanceof Stop ? `止めました: ${error.message}` : `止めました: ${error?.name ?? "不明な失敗"}`); process.exitCode = 1;
}
// Excubitor は、起動してすぐ終わるプログラムを失敗と見る。
setTimeout(() => {}, Number(process.env.ACTIO_DB_LINGER_MS ?? 8000));
