// Draws the declared screens of cpp/web/public/ui in a real browser, with a door that lives in the test. The files are
// the ones that are served, so a declaration that cannot be drawn fails here.
"use strict";
const cases = [];
const test = (name, run) => cases.push([name, run]);
const same = (actual, expected, what) => {
  const [a, b] = [actual, expected].map((value) => JSON.stringify(value));
  if (a !== b) throw new Error(`${what}: ${a} instead of ${b}`);
};
const pause = (milliseconds) => new Promise((done) => setTimeout(done, milliseconds));
async function until(condition, what) {
  for (let attempt = 0; attempt < 400; ++attempt) { if (condition()) return; await pause(10); }
  throw new Error(`never happened: ${what}`);
}
const loaded = (page, src) => new Promise((done, failed) => page.body.append(Object.assign(page.createElement("script"), { src, onload: done, onerror: failed })));

const row = (id, title, more = {}) => ({ id, title, description: "", requirements: "", status: "open", priority: "medium", kind: "task", deadline: null, due: "none",
  categories: [], estimatedMinutes: null, executorType: "human", aiExecutor: "", publicSummary: "", waitsFor: [], aiOwner: null, pullRequests: [], canEdit: true, canDelete: true,
  createdAt: "2027-01-01T00:00:00Z", updatedAt: "2027-01-01T00:00:00Z", ...more });

// The door of the server as far as the page can see it. `lose` cuts the answer of an operation after it was done.
function door(tasks) {
  const self = { tasks, acts: [], syncs: [], answers: new Map(), session: 0, lose: 0, denied: [] };
  const reads = {
    "tasks.list": ({ status = "all", q = "" }) => ({ tasks: self.tasks.filter((one) => (status === "all" || one.status === status) && one.title.includes(q)), more: false }),
    "tasks.show": ({ id }) => { const task = self.tasks.find((one) => one.id === id); return task && { task }; },
    "tasks.categories": () => ({ categories: ["開発"] }),
  };
  const writes = {
    "tasks.create": (input) => { self.tasks.push(row("t" + (self.tasks.length + 1), input.title, input)); return { task: self.tasks.at(-1) }; },
    "tasks.edit": ({ id, ...input }) => ({ task: Object.assign(self.tasks.find((one) => one.id === id), input) }),
    "tasks.delete": ({ id }) => { self.tasks = self.tasks.filter((one) => one.id !== id); return {}; },
  };
  const verbs = {
    connect: () => ({ contract: "actio-front/1", session: "s" + ++self.session, reads: Object.keys(reads), writes: ["tasks.create", "tasks.edit"], humans: ["tasks.delete"], nextInMs: 30000 }),
    sync: ({ session, reads: asked }) => {
      if (session !== "s" + self.session) return { error: "not_connected" };
      self.syncs.push(asked);
      return { nextInMs: 30000, results: asked.map(({ key, op, input = {} }) => { const data = reads[op](input); return data ? { key, state: "changed", mark: "m", data: structuredClone(data) } : { key, state: "failed", error: "not_found" }; }) };
    },
    act: ({ session, requestId, op, input }) => {
      self.acts.push({ op, input, requestId });
      if (session !== "s" + self.session) return { error: "not_connected" };
      if (!self.answers.has(requestId)) self.answers.set(requestId, { result: writes[op](input), ...structuredClone(writes[op] === writes["tasks.delete"] ? {} : { task: self.tasks.at(-1) }) });
      if (self.lose) { --self.lose; throw new TypeError("network"); }
      return { requestId, ...self.answers.get(requestId) };
    },
    close: () => ({}),
  };
  self.answer = (verb, body) => new Response(JSON.stringify(verbs[verb](body)), { headers: { "content-type": "application/json" } });
  return self;
}

// The page of /ui/tasks with `at` behind it. `change` may rewrite the declarations first.
async function open(at, { scene = "", change = (all) => all } = {}) {
  const frame = document.createElement("iframe");
  frame.width = 1000;
  document.body.append(frame);
  let ready = new Promise((done) => frame.addEventListener("load", done, { once: true }));
  frame.src = "/page" + scene;
  await ready;
  const window = frame.contentWindow, page = window.document, real = window.fetch.bind(window), errors = [];
  let reloaded = false;
  frame.addEventListener("load", () => { reloaded = true; });
  window.addEventListener("error", (event) => errors.push(event.message));
  window.fetch = async (url, options = {}) => {
    if (url.startsWith("/ui/v1/")) return at.answer(url.slice(7), JSON.parse(options.body));
    const answer = await real(url, options);
    return new Response(JSON.stringify(change(await answer.json())), { status: answer.status });
  };
  const sockets = [];
  window.WebSocket = class { constructor() { this.readyState = 1; sockets.push(this); } send() {} static OPEN = 1; };
  page.body.innerHTML = '<p id="ui-error" hidden></p><p id="ui-resume" hidden></p><div id="declared" data-app="tasks" data-declared data-live="tasks.changed"></div>';
  for (const src of ["/declaration.js", "/declarative-ui.js", "/declared.js", "/ui.js"]) await loaded(page, src);
  const root = page.getElementById("declared");
  const self = { window, page, root, errors, sockets, reloaded: () => reloaded, text: () => root.innerText,
    all: (selector) => [...root.querySelectorAll(selector)],
    press: (label, within = root) => { const found = [...within.querySelectorAll("button, a, summary")].find((one) => one.textContent === label); if (!found) throw new Error(`no ${label} in: ${root.innerText}`); found.click(); },
    card: (title) => self.all(".ui-item").find((one) => one.querySelector("h3").textContent === title),
    type: (selector, text) => { const field = root.querySelector(selector); field.focus(); field.value = text; field.dispatchEvent(new window.Event("input", { bubbles: true })); },
    news: () => sockets[0].onmessage({ data: JSON.stringify({ type: "notification", event: "tasks.changed" }) }) };
  return self;
}

const declarations = async () => (await fetch("/ui/declarations.json")).json();

test("the declarations are right, and every scene has the parts it recommends", async () => {
  await loaded(document, "/declaration.js");
  const all = await declarations(), operations = all.find((one) => one.kind === "operations");
  same(checkDeclarations(all.filter((one) => one !== operations), operations), { wrong: [], missing: [] }, "check");
  same(all.filter((one) => one.kind === "scene").map((one) => [one.name, one.needs.length > 0]), [["new-task", true], ["task", true], ["tasks", true]], "scenes that name their parts");
});

test("the list shows what the server said, and a filter asks the server again", async () => {
  const at = door([row("a", "一つ目", { due: "late", deadline: "2026-12-31T00:00:00Z" }), row("b", "二つ目 <b>", { status: "done" })]);
  const ui = await open(at);
  await until(() => ui.card("一つ目") && ui.card("二つ目 <b>"), "both tasks");
  same([ui.card("一つ目").innerText.includes("過ぎています"), ui.all("b").length], [true, 0], "late, and no markup from a title");
  ui.press("未着手", ui.root.querySelector(".ui-filter[aria-label=状態]"));
  await until(() => ui.card("一つ目") && !ui.card("二つ目 <b>"), "the filtered list");
  same(at.syncs.at(-1).find(({ op }) => op === "tasks.list").input, { kind: "task", scope: "owned", status: "open", size: "50" }, "what was asked");
  same(ui.errors, [], "errors");
});

test("news is read at once, without a reload and without losing what is typed", async () => {
  const at = door([row("a", "一つ目")]), ui = await open(at, { scene: "#task?id=a" });
  await until(() => ui.text().includes("編集する"), "the task");
  same(/期限\s+なし/.test(ui.text()), true, "no deadline is なし");
  ui.press("編集する");
  await until(() => ui.root.querySelector("textarea[name=description]"), "the form");
  ui.type("textarea[name=description]", "書きかけ");
  at.tasks[0].priority = "critical";
  ui.news();
  await until(() => ui.text().includes("最優先"), "the news");
  same([ui.root.querySelector("textarea[name=description]").value, ui.page.activeElement.name, ui.reloaded()], ["書きかけ", "description", false], "the form");
});

test("a write without an answer is sent again under the same number, and done once", async () => {
  const at = door([]), ui = await open(at, { scene: "#new-task" });
  await until(() => ui.root.querySelector("input[name=title]"), "the form");
  ui.type("input[name=title]", "一度だけ");
  await until(() => ui.root.querySelector("button[type=submit]:not([disabled])"), "the button");
  at.lose = 1;
  ui.root.querySelector("button[type=submit]").click();
  await until(() => ui.root.querySelector(".ui-note[data-tone=bad]:not([hidden])"), "the lost answer in words");
  same(ui.root.querySelector("input[name=title]").value, "一度だけ", "what was typed");
  ui.root.querySelector("button[type=submit]").click();
  await until(() => ui.window.location.hash.startsWith("#task?id="), "the new task");
  same([at.tasks.length, new Set(at.acts.map((one) => one.requestId)).size, at.acts.length], [1, 1, 2], "tasks, numbers, requests");
});

test("once the connection is gone too, nobody knows, and nothing is sent again by itself", async () => {
  const at = door([]), ui = await open(at, { scene: "#new-task" });
  await until(() => ui.root.querySelector("input[name=title]"), "the form");
  ui.type("input[name=title]", "一度だけ");
  await until(() => ui.root.querySelector("button[type=submit]:not([disabled])"), "the button");
  at.lose = 1;
  ui.root.querySelector("button[type=submit]").click();
  await until(() => ui.root.querySelector(".ui-note[data-tone=bad]:not([hidden])"), "the lost answer");
  const before = ui.root.querySelector(".ui-note[data-tone=bad]:not([hidden])").textContent;
  at.session = 7;
  at.answers.clear();
  ui.root.querySelector("button[type=submit]").click();
  await until(() => at.acts.length === 2 && ui.root.querySelector(".ui-note[data-tone=bad]:not([hidden])")?.textContent !== before, "the other words");
  await pause(300);
  same([at.tasks.length, at.acts.length], [1, 2], "tasks and requests");
});

test("deleting asks first, and goes back to the list", async () => {
  const at = door([row("a", "消す物"), row("b", "残る物")]), ui = await open(at, { scene: "#task?id=a" });
  await until(() => ui.text().includes("このタスクを削除"), "the button");
  ui.press("このタスクを削除");
  await until(() => ui.root.querySelector(".ui-ask"), "the question");
  same([ui.root.querySelector(".ui-ask p").textContent.includes("消す物"), at.acts.length], [true, 0], "asked before anything was sent");
  ui.press("このタスクを削除", ui.root.querySelector(".ui-ask"));
  await until(() => ui.card("残る物") && !ui.card("消す物"), "the list");
  same(at.acts.map(({ op, input }) => [op, input]), [["tasks.delete", { id: "a" }]], "sent");
});

test("a task of another person has no buttons to change it", async () => {
  const ui = await open(door([row("a", "人の物", { canEdit: false, canDelete: false })]), { scene: "#task?id=a" });
  await until(() => ui.text().includes("人の物"), "the task");
  same([ui.text().includes("編集する"), ui.text().includes("このタスクを削除")], [false, false], "buttons");
});

test("a part can be taken out: the scene says which one it recommends, and still draws", async () => {
  const change = (all) => { all.find((one) => one.kind === "scene" && one.name === "tasks").body.shift(); return all; };
  const ui = await open(door([row("a", "一つ目")]), { change });
  await until(() => ui.card("一つ目"), "the list");
  same([ui.text().includes("task-filters"), ui.all(".ui-filter").length], [true, 0], "the word about the missing part");
});

test("a declaration with an operation that is not in the list is not drawn", async () => {
  const change = (all) => { all.find((one) => one.kind === "part" && one.name === "task-list").reads = { page: { op: "tasks.everything" } }; return all; };
  const at = door([row("a", "一つ目")]), ui = await open(at, { change });
  await until(() => ui.text().includes("宣言に直す所があります"), "the reason");
  same([ui.text().includes("tasks.everything"), at.syncs.length], [true, 0], "named, and nothing asked");
});

(async () => {
  const failures = [];
  for (const [name, run] of cases) {
    try { await run(); } catch (error) { failures.push(`${name}: ${error.message}`); }
    for (const frame of document.querySelectorAll("iframe")) frame.remove();
  }
  await fetch("/result", { method: "POST", body: JSON.stringify({ cases: cases.length, failures }) });
})();
