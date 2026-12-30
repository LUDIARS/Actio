// Drives ui.js in a real browser. Each case gets a frame of its own with the network and the clock in its hands, so a
// reload of the frame, a lost answer and a minute in the background are all things a case can bring about.
"use strict";
const cases = [];
const test = (name, run) => cases.push([name, run]);
const same = (actual, expected, what) => {
  const [a, b] = [actual, expected].map((value) => JSON.stringify(value));
  if (a !== b) throw new Error(`${what}: ${a} instead of ${b}`);
};
const pause = (milliseconds) => new Promise((done) => setTimeout(done, milliseconds));
async function until(condition, what) {
  for (let attempt = 0; attempt < 300; ++attempt) { if (condition()) return; await pause(10); }
  throw new Error(`never happened: ${what}`);
}

const errorBar = '<p id="ui-error" hidden></p><p id="ui-resume" hidden></p>';
const answer = (content, address = "/list") => `<!DOCTYPE html><main data-screen="${address}">${content}</main>`;

// A page of `content` at `address` with ui.js running in it. `reply(url, options)` answers its requests: text, a
// Response, or a promise of one; an error is a lost connection.
async function open(content, reply = () => { throw new Error("no request was expected"); }, { address = "/list?page=1", before = () => {} } = {}) {
  const frame = document.createElement("iframe");
  document.body.append(frame);
  const loaded = () => new Promise((done) => frame.addEventListener("load", done, { once: true }));
  let ready = loaded();
  frame.src = address;
  await ready;
  const window = frame.contentWindow, page = window.document;
  const self = { window, page, asked: [], sockets: [], reloaded: false, $: (id) => page.getElementById(id), close: () => frame.remove() };
  frame.addEventListener("load", () => { self.reloaded = true; });
  window.fetch = async (url, options = {}) => {
    self.asked.push({ url: String(url).replace(location.origin, ""), method: options.method ?? "GET", body: options.body ? String(options.body) : null, parts: options.headers?.["X-Actio-Parts"] });
    const given = await reply(self.asked.at(-1), self.asked.length);
    return given instanceof Response ? given : new Response(given);
  };
  window.WebSocket = class {
    constructor(url) { this.url = url; this.sent = []; this.readyState = 1; self.sockets.push(this); }
    send(text) { this.sent.push(text); }
    tell(message) { this.onmessage({ data: JSON.stringify(message) }); }
    static OPEN = 1;
  };
  window.confirm = (text) => { self.confirmed = text; return self.agree ?? true; };
  window.sessionStorage.clear();
  page.body.innerHTML = errorBar + content;
  before(self);
  const script = page.createElement("script");
  script.src = "/ui.js";
  ready = new Promise((done, failed) => { script.onload = done; script.onerror = failed; });
  page.body.append(script);
  await ready;
  self.online = (connected) => Object.defineProperty(window.navigator, "onLine", { value: connected, configurable: true });
  self.hide = (away) => { Object.defineProperty(page, "hidden", { value: away, configurable: true }); page.dispatchEvent(new Event("visibilitychange")); };
  self.type = (id, text) => { self.$(id).value = text; self.$(id).dispatchEvent(new Event("input", { bubbles: true })); };
  return self;
}

test("a link replaces the named parts and the address", async () => {
  const at = await open('<a id="next" href="/list?page=2" data-swap="rows count">次</a><ul id="rows"><li>1</li></ul><b id="count">1</b><i id="other">前</i>',
    () => answer('<ul id="rows"><li>2</li></ul><b id="count">2</b><i id="other">後</i>', "/list?page=2"));
  at.$("next").click();
  await until(() => at.$("count").textContent === "2", "the new part");
  same(at.asked, [{ url: "/list?page=2", method: "GET", body: null, parts: "rows count" }], "request");
  same([at.$("rows").textContent, at.$("other").textContent, at.window.location.search], ["2", "前", "?page=2"], "page");
});

test("a link with a key held is the browser's", async () => {
  const at = await open('<a id="next" href="#here" data-swap="rows">次</a><ul id="rows"></ul>');
  at.$("next").dispatchEvent(new MouseEvent("click", { bubbles: true, cancelable: true, ctrlKey: true }));
  await pause(30);
  same(at.asked, [], "requests");
});

test("append adds the rows that are not there yet and keeps the address", async () => {
  const at = await open('<a id="more" href="/list?after=2" data-swap="more-box" data-append="rows" data-keep-url>続き</a><ul id="rows"><li id="r1"></li><li id="r2"></li></ul><p id="more-box">あり</p>',
    () => answer('<ul id="rows"><li id="r2"></li><li id="r3"></li></ul><p id="more-box">終わり</p>', "/list?after=2"));
  at.$("more").click();
  await until(() => at.$("more-box").textContent === "終わり", "the end");
  same([[...at.$("rows").children].map((row) => row.id), at.window.location.search], [["r1", "r2", "r3"], "?page=1"], "rows");
});

test("a form sends its fields, is off while waiting, and says where to return", async () => {
  let release;
  const at = await open(`<form id="edit" method="post" action="/tasks/save" data-swap="edit"><input name="title" value="a&b"><input type="hidden" name="return" value="">
    <button id="save" name="do" value="save">保存</button></form>`, () => new Promise((done) => { release = done; }));
  at.$("save").click();
  await until(() => release, "the request");
  same(at.$("save").disabled, true, "button while waiting");
  same(at.asked, [{ url: "/tasks/save", method: "POST", body: "title=a%26b&return=%2Flist%3Fpage%3D1&do=save", parts: "edit" }], "request");
  release(answer('<form id="edit">済み</form>'));
  await until(() => at.$("edit").textContent === "済み", "the answer");
});

test("a refused form shows the answer and keeps the address", async () => {
  const at = await open('<form method="post" action="/save" data-swap="said"><button id="save">保存</button></form><p id="said"></p>',
    () => new Response(answer('<p id="said">断られました</p>', "/elsewhere"), { status: 400 }));
  at.$("save").click();
  await until(() => at.$("said").textContent === "断られました", "the reason");
  same([at.window.location.pathname, at.$("ui-error").hidden, at.$("save").disabled], ["/list", true, false], "page");
});

test("an answer that is no screen, or none at all, is an error in words", async () => {
  const at = await open('<form method="post" action="/save" data-swap="said"><button id="save">保存</button></form><p id="said">前</p>',
    (request, count) => { if (count === 1) return new Response("bad gateway", { status: 502 }); throw new TypeError("network"); });
  at.$("save").click();
  await until(() => !at.$("ui-error").hidden, "the error");
  same([at.$("ui-error").textContent.includes("502"), at.$("said").textContent, at.$("save").disabled], [true, "前", false], "after 502");
  at.$("save").click();
  await until(() => at.$("ui-error").textContent.includes("network"), "the second error");
});

test("the newest of two requests for a part wins", async () => {
  const waiting = [];
  const at = await open('<a id="a" href="/a" data-swap="box">a</a><a id="b" href="/b" data-swap="box">b</a><p id="box"></p>', () => new Promise((done) => waiting.push(done)));
  at.$("a").click();
  at.$("b").click();
  await until(() => waiting.length === 2, "both requests");
  waiting[1](answer('<p id="box">b</p>', "/b"));
  await until(() => at.$("box").textContent === "b", "the newer answer");
  waiting[0](answer('<p id="box">a</p>', "/a"));
  await pause(50);
  same([at.$("box").textContent, at.window.location.pathname], ["b", "/b"], "after the late answer");
});

test("data-confirm stops a form", async () => {
  const at = await open('<form method="post" action="/delete" data-confirm="消しますか" data-swap="said"><button id="go">削除</button></form><p id="said"></p>', () => answer('<p id="said">消した</p>'));
  at.agree = false;
  at.$("go").click();
  await pause(30);
  same([at.confirmed, at.asked.length], ["消しますか", 0], "refused");
  at.agree = true;
  at.$("go").click();
  await until(() => at.$("said").textContent === "消した", "the answer");
});

test("opened rows and the focus survive a replacement", async () => {
  const rows = '<details id="r1"><summary>1</summary></details><input id="search" value="x">';
  const at = await open(`<a id="again" href="/list" data-swap="rows">更新</a><div id="rows">${rows}</div>`, () => answer(`<div id="rows" class="new">${rows}</div>`));
  at.$("r1").open = true;
  at.window.focus();
  at.$("search").focus();
  at.$("again").click();
  await until(() => at.$("rows").className === "new", "the new part");
  same([at.$("r1").open, at.page.activeElement.id], [true, "search"], "after");
});

test("data-auto and data-typing submit, typing only once it rests", async () => {
  const at = await open(`<form action="/list" data-swap="box"><select id="kind" name="kind" data-auto><option>a<option>b</select><input id="word" name="q" data-typing></form><p id="box"></p>`,
    () => answer('<p id="box"></p>'));
  at.$("kind").value = "b";
  at.$("kind").dispatchEvent(new Event("change", { bubbles: true }));
  await until(() => at.asked.length === 1, "the choice");
  for (const text of ["あ", "あい", "あいう"]) at.type("word", text);
  await until(() => at.asked.length === 2, "the search");
  await pause(200);
  same(at.asked.map((one) => decodeURIComponent(one.url)), ["/list?kind=b&q=", "/list?kind=b&q=あいう"], "requests");
});

test("buttons fill, open, switch and copy", async () => {
  const at = await open(`<button id="fill" value="値" data-fill="field">入れる</button><input id="field"><button id="open" data-open="box">開く</button><dialog id="box"><form method="dialog"><button id="shut">閉じる</button></form></dialog>
    <div id="side"></div><button id="menu" data-toggle="side wide" aria-expanded="false">幅</button><button id="copy" value="写す" data-copy>写す</button><button id="copy2" data-copy="field">写す</button>`);
  const copied = [];
  Object.defineProperty(at.window.navigator, "clipboard", { value: { writeText: async (text) => { copied.push(text); } } });
  at.$("fill").click();
  at.$("open").click();
  same([at.$("field").value, at.$("box").open], ["値", true], "filled and opened");
  at.$("shut").click();
  await until(() => !at.$("box").open, "the closed dialog");
  at.$("menu").click();
  same([at.$("side").className, at.$("menu").getAttribute("aria-expanded")], ["wide", "true"], "switched");
  at.$("copy").click();
  at.$("copy2").click();
  await until(() => at.$("copy2").textContent === "コピーしました", "the word");
  same(copied, ["写す", "値"], "copied");
});

test("the theme is kept in a cookie", async () => {
  const at = await open('<div><button id="dark" data-theme="dark" aria-pressed="false">暗</button><button id="system" data-theme="system" aria-pressed="true">自動</button></div>');
  at.$("dark").click();
  same([at.page.documentElement.dataset.theme, at.$("dark").getAttribute("aria-pressed"), at.$("system").getAttribute("aria-pressed"), at.page.cookie.includes("actio_theme=dark")], ["dark", "true", "false", true], "dark");
  at.$("system").click();
  same([at.page.documentElement.dataset.theme ?? null, at.page.cookie.includes("actio_theme=system")], [null, true], "system");
});

test("a dialog that arrives with data-show opens once", async () => {
  let count = 0;
  const at = await open('<a id="ask" href="/new" data-swap="box" data-keep-url>新規</a><a id="other" href="/x" data-swap="rest" data-keep-url>他</a><dialog id="box"></dialog><p id="rest"></p>',
    ({ parts }) => answer(parts === "box" ? '<dialog id="box" data-show>作る</dialog>' : `<p id="rest">${++count}</p>`));
  at.$("ask").click();
  await until(() => at.$("box").open, "the dialog");
  at.$("box").close();
  at.$("other").click();
  await until(() => at.$("rest").textContent === "1", "the other part");
  same(at.$("box").open, false, "the closed dialog");
});

test("details load what they show, and closed ones are remembered", async () => {
  const at = await open('<details id="log" data-src="/log"><summary>履歴</summary><div data-body></div></details><details id="part" data-remember open><summary>段</summary></details>', () => "<p>1 件</p>");
  at.$("log").open = true;
  await until(() => at.$("log").textContent.includes("1 件"), "the content");
  at.$("part").open = false;
  await until(() => at.page.cookie.includes("actio_closed=part"), "the cookie");
});

test("data-filter hides the rows without the words", async () => {
  const at = await open('<input id="words" data-filter="rows"><ul id="rows"><li>Alpha beta</li><li>alpha</li></ul>');
  at.type("words", "ALPHA be");
  same([...at.$("rows").children].map((row) => row.hidden), [false, true], "rows");
});

test("news from the server refreshes the parts that listen, except the one in use", async () => {
  const at = await open('<div id="rows" data-live="tasks.changed"><input id="field"></div><p id="count" data-live="tasks.changed groups.changed">1</p><ul id="more" data-live="tasks.changed"><li data-extended></li></ul>',
    () => answer('<div id="rows"></div><p id="count" data-live="tasks.changed">2</p>'));
  const [socket] = at.sockets;
  same(socket.url, `ws://${location.host}/ws`, "address");
  socket.tell({ type: "ping", ts: 5 });
  same(socket.sent, ['{"type":"pong","ts":5}'], "pong");
  socket.tell({ type: "notification", event: "other" });
  at.window.focus();
  at.$("field").focus();
  socket.tell({ type: "notification", event: "tasks.changed" });
  await until(() => at.$("count").textContent === "2", "the news");
  same(at.asked.map((one) => one.parts), ["count"], "parts");
});

test("a minute away while offline keeps the page until a later online return", async () => {
  const at = await open("<p>一覧</p>");
  let now = at.window.Date.now();
  at.window.Date.now = () => now;
  at.online(false);
  at.hide(true);
  now += 61_000;
  at.hide(false);
  await pause(50);
  same([at.reloaded, at.$("ui-resume").hidden], [false, true], "offline");
  at.online(true);
  at.hide(true);
  now += 61_000;
  at.hide(false);
  await until(() => at.reloaded, "online reload");
});

test("a minute away reloads the page", async () => {
  const at = await open("<p>一覧</p>");
  at.online(true);
  const now = at.window.Date.now();
  at.hide(true);
  at.hide(false);
  await pause(50);
  same(at.reloaded, false, "after a moment");
  at.hide(true);
  at.window.Date.now = () => now + 61_000;
  at.hide(false);
  await until(() => at.reloaded, "the reload");
});

test("something typed is asked about instead of reloaded away", async () => {
  for (const [content, touch] of [['<form data-draft><input id="field"></form>', (at) => at.type("field", "書きかけ")], ['<form data-draft="typed"></form>', () => {}], ["<p data-once>一度だけ</p>", () => {}]]) {
    const at = await open(content);
    const now = at.window.Date.now();
    at.online(true);
    touch(at);
    at.hide(true);
    at.window.Date.now = () => now + 61_000;
    at.hide(false);
    await pause(50);
    same([at.reloaded, at.$("ui-resume").hidden], [false, false], content);
    at.close();
  }
});

// ---- data-resend ----
const decision = (state = "", number = "n1") => `<form id="decide" method="post" action="/decide" data-swap="decide" data-resend="key" ${state}><fieldset><input name="once" value="${number}"><input id="why" name="reason" value="理由"><button id="send" name="do" value="decide" data-keep>確定</button></fieldset><button id="again" name="do" value="decide">再送</button></form>`;

test("a decision without an answer is locked and sent again unchanged", async () => {
  const at = await open(decision(), (request, count) => { if (count === 1) throw new TypeError("lost"); return answer(decision("", "n2")); });
  at.$("send").click();
  await until(() => "held" in at.$("decide").dataset, "the lock");
  same([at.$("decide").querySelector("fieldset").disabled, at.window.sessionStorage.getItem("key") !== null], [true, true], "locked");
  at.$("why").value = "別の理由";
  at.$("again").click();
  await until(() => at.page.querySelector("[name=once]").value === "n2", "the answer");
  const [first, second] = at.asked.map((one) => Object.fromEntries(new URLSearchParams(one.body)));
  same([first, second], [{ once: "n1", reason: "理由", do: "decide" }, { once: "n1", reason: "理由", do: "decide", held: "1" }], "sent");
  same([at.window.sessionStorage.getItem("key"), "held" in at.$("decide").dataset], [null, false], "free again");
});

test("an answer that is held keeps the decision", async () => {
  const at = await open(decision(), () => new Response(answer(decision("data-held")), { status: 502 }));
  at.$("send").click();
  await until(() => "held" in at.$("decide").dataset, "the held form");
  await pause(50);
  same([at.asked.length, at.window.sessionStorage.getItem("key") !== null], [1, true], "kept");
});

test("back on the page, the server is asked about a decision without an answer", async () => {
  const at = await open(decision("", "n2"), () => answer(decision("", "n3")), { before: ({ window }) => window.sessionStorage.setItem("key", "once=n1&reason=x&do=decide") });
  await until(() => at.page.querySelector("[name=once]").value === "n3", "the answer");
  same([at.asked.map((one) => one.body), at.window.sessionStorage.getItem("key")], [["once=n1&reason=x&do=&held=1"], null], "asked");
});

(async () => {
  const failures = [];
  for (const [name, run] of cases) {
    try { await run(); } catch (error) { failures.push(`${name}: ${error.message}`); }
    for (const frame of document.querySelectorAll("iframe")) frame.remove();
  }
  await fetch("/result", { method: "POST", body: JSON.stringify({ cases: cases.length, failures }) });
})();
