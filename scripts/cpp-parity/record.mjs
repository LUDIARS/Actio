// 照合で差が無かった suite を、Node 版なしで流せる記録 (cpp/golden/<suite>.json) にする。読むのは actio_golden。
// 記録に書くのは、要求、Node 版の応答、代役が返した応答、終わったあとの行。どれも照合と同じ伏せ方をした値。
import { createHash } from "node:crypto";
import { mkdirSync, writeFileSync } from "node:fs";
import { basename, dirname, join } from "node:path";
import { pathToFileURL } from "node:url";

const RealDate = Date;
const day = 86_400_000;
const shift = 1000 * day;
const uuid = /\b[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}\b/g;
// 大きな応答は、鍵の順をそろえた JSON の SHA-256 だけを残す。違いの場所は出ないが、違うことは分かる。
const large = 60_000;
const inOrder = value => Array.isArray(value) ? value.map(inOrder)
  : value && typeof value === "object" ? Object.fromEntries(Object.keys(value).sort().map(key => [key, inOrder(value[key])])) : value;
const compact = (value, moving) => {
  const plain = JSON.stringify(value);
  if (plain.length <= large || [...moving.keys()].some(token => plain.includes(token))) return value;
  const text = JSON.stringify(inOrder(value));
  return { digest: createHash("sha256").update(text).digest("hex"), bytes: Buffer.byteLength(text) };
};
// 今の時刻から作れる書き方。長い方から探す。
const moment = /\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z|\d{4}-\d\d-\d\d(?![\dT])|\b\d{13}\b|\b\d{10}\b/g;

// suite を読み込むあいだだけ、時計を進める。ほかの suite が動いていないときに呼ぶ。
async function load(file, shift) {
  globalThis.Date = class extends RealDate {
    constructor(...args) { args.length ? super(...args) : super(RealDate.now() + shift); }
    static now() { return RealDate.now() + shift; }
  };
  try { return (await import(`${pathToFileURL(file).href}?shift=${shift}`)).default; } finally { globalThis.Date = RealDate; }
}

export const loadAgain = async file => ({ again: await load(file, 0), shifted: await load(file, shift) });

function readMoment(text) {
  if (text.includes("T")) return { at: RealDate.parse(text), form: "iso" };
  if (text.includes("-")) return { at: RealDate.parse(`${text}T00:00:00Z`), form: "day" };
  return text.length === 13 ? { at: Number(text), form: "ms" } : { at: Number(text) * 1000, form: "s" };
}
const place = (at, form, start) => {
  // 日付は、記録した日から何日離れているかで覚える。
  const from = form === "day" ? RealDate.parse(`${new RealDate(start).toISOString().slice(0, 10)}T00:00:00Z`) : start;
  const offset = Math.round(at - from);
  return `<<now${offset < 0 ? "-" : "+"}${Math.abs(offset)} ${form}>>`;
};

// 送るたびに作る署名は、作り方だけを残す。
const unsigned = step => step.signed ? { ...step, headers: Object.fromEntries(Object.entries(step.headers).filter(([name]) => !step.signed.fill.includes(name))) } : step;

// 時計を進めて読み込むと変わる所が、時刻から作られた値。元の値 → 記録に書く印。
// 時計を進めなくても変わる値 (鍵、ハッシュの塩) は、あとの日に使っても同じなので、そのまま書く。
function movingValues(plain, again, shifted, start) {
  const found = new Map();
  const walk = (a, c, b, where) => {
    if (typeof a === "string" && a !== b && a.replace(moment, "") !== String(c).replace(moment, "")) return;
    if (typeof a === "string" && a !== b) {
      const [left, right] = [a, String(b)].map(text => text.match(moment) ?? []);
      let known = left.length === right.length;
      left.forEach((token, index) => {
        if (token === right[index]) return;
        const [one, two] = [readMoment(token), readMoment(right[index])];
        if (one.form !== two.form || Math.abs(two.at - one.at - shift) > 2 * day) known = false;
        else found.set(token, place(one.at, one.form, start));
      });
      if (!known || a.replace(moment, "") !== String(b).replace(moment, "")) throw new Error(`時刻から作られた値を記録にできません: ${where}`);
    } else if (typeof a === "number" && a !== b) throw new Error(`時刻から作られた数を記録にできません: ${where}`);
    else if (a && typeof a === "object") for (const key of Object.keys(a)) walk(a[key], c?.[key], b?.[key], `${where}/${key}`);
  };
  walk(plain, again, shifted, "");
  return found;
}

export function record({ file, suite, again, shifted, start, node, cpp, exchanges, commit }) {
  const { NODE_OPTIONS: _, ...env } = suite.env ?? {};
  const input = ({ steps, seed, env }) => JSON.parse(JSON.stringify({ steps: steps.map(unsigned), seed, env: { ...env, NODE_OPTIONS: "" } }));
  const moving = movingValues(input(suite), input(again), input(shifted), start);
  const mocks = Object.fromEntries(Object.entries(exchanges).map(([name, list]) => [name, list.map(({ call, reply, ms, own }) => {
    const asked = [...new Set(`${call.path} ${call.body}`.match(uuid) ?? [])];
    let text = reply?.text;
    if (text) {
      asked.forEach((id, index) => { text = text.replaceAll(id, `<<uuid ${index}>>`); });
      text = text.replaceAll(own, `<<${name}>>`).replace(moment, token => {
        const { at, form } = readMoment(token);
        return form !== "day" && Math.abs(at - RealDate.now()) < 10 * 60_000 ? place(at, form, RealDate.now()) : token;
      });
    }
    return { method: call.method, path: call.path, body: call.body, ...reply && ms > 100 && { delayMs: ms },
      reply: reply && { ...reply, text },
      ...suite.calls && { compared: Boolean(suite.calls({ method: call.method, path: call.path, headers: call.headers, body: safe(call.body) }, name)) } };
  })]));
  const steps = suite.steps.map((step, index) => ({ ...unsigned(step), expect: compact((step.differs ? cpp : node).results[index], moving) }));
  const tables = Object.entries(node.tables).map(([query, rows], index) => {
    const table = suite.tables[index];
    return { ...typeof table === "string" ? { query } : table, rows: compact(rows, moving) };
  });
  const lines = list => list.length ? `[\n${list.map(entry => JSON.stringify(entry)).join(",\n")}\n]` : "[]";
  const named = lists => `{${Object.entries(lists).map(([name, list]) => `${JSON.stringify(name)}: ${lines(list)}`).join(",\n")}}`;
  // 1 要求を 1 行に書く。差分で、どの要求が変わったかが読める。
  let text = `{"suite": ${JSON.stringify(basename(file, ".mjs"))},
"node": "${commit}",
"settleMs": ${suite.settleMs ?? 0},
"env": ${JSON.stringify(env)},
"seed": ${JSON.stringify(suite.seed ?? "")},
"steps": ${lines(steps)},
"tables": ${lines(tables)},
"pushes": ${lines(node.pushes)},
"calls": ${named(node.calls)},
"mocks": ${named(mocks)}}`;
  for (const [token, mark] of moving) text = text.replaceAll(token, mark);
  const left = text.slice(0, text.lastIndexOf('"mocks": {')).match(moment)?.filter(token => { const { at, form } = readMoment(token); return form !== "day" && Math.abs(at - start) < day; });
  if (left?.length) console.log(`  ! ${basename(file)}: 今の時刻のまま残った値 ${[...new Set(left)].slice(0, 5).join(", ")}`);
  const folder = join(dirname(dirname(file)), "golden");
  mkdirSync(folder, { recursive: true });
  writeFileSync(join(folder, basename(file).replace(/\.mjs$/, ".json")), `${text}\n`);
}
const safe = text => { try { return JSON.parse(text); } catch { return text; } };

export function saveBase(folder, dump) {
  const start = RealDate.now();
  const rows = dump.split("\n").filter(line => line && !line.startsWith("--") && !/^(SET|SELECT pg_catalog|\\)/.test(line)).join("\n")
    .replace(/\d{4}-\d\d-\d\d[T ]\d\d:\d\d:\d\d(\.\d+)?(Z|\+00)?/g, text => {
      const at = RealDate.parse(`${text.replace(" ", "T").replace(/(Z|\+00)$/, "")}Z`);
      return Math.abs(at - start) < 10 * 60_000 ? "<<now+0 iso>>" : text;
    });
  mkdirSync(folder, { recursive: true });
  writeFileSync(join(folder, "base.sql"), `-- 起動した直後の Node 版の DB にある行。scripts/cpp-parity/run.mjs --record が書く。\n${rows}\n`);
}
