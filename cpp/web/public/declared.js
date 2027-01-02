// Opens a declared screen: reads the declarations, and carries what the renderer (declarative-ui.js) asks for to the
// door of this server (contract actio-front/1). Nothing here knows what the screen shows.
"use strict";
(() => {
  const root = document.getElementById("declared");
  const often = 30000;

  // Refusals that stay refusals until a person does something. Asking again would only repeat them.
  const final = new Set(["contract_not_supported", "unauthorized", "not_from_this_site", "invalid_body", "operation_not_listed"]);
  async function say(verb, body) {
    try {
      const answer = await fetch("/ui/v1/" + verb, { method: "POST", headers: { "content-type": "application/json" }, body: JSON.stringify(body), keepalive: verb === "close" });
      const told = await answer.json();
      // A failure outside the door has no word of its own.
      return answer.ok || told.error ? told : { error: "unavailable" };
    } catch {
      return { error: "unreachable" };
    }
  }

  function link({ onData, onState }) {
    let reads = [], known = {}, session = null, hello = null, timer = 0, running = false, failures = 0, busy = null;
    // Requests that left without an answer. Once the connection is gone, nobody can tell whether they arrived.
    const open = new Set();

    async function connect() {
      const told = await say("connect", { contract: "actio-front/1" });
      if (!told.error) { session = told.session; hello = told; }
      return told;
    }
    async function once(again = true) {
      if (!session) {
        onState({ state: "connecting" });
        const told = await connect();
        if (told.error) return told;
      }
      const asked = reads, told = await say("sync", { session, reads: asked, known: Object.fromEntries(asked.filter(({ key }) => known[key]).map(({ key }) => [key, known[key]])) });
      if (told.error === "not_connected" && again) { session = null; return once(false); }
      if (told.error) return told;
      for (const one of told.results) {
        if (one.state === "same") continue;
        known[one.key] = one.mark;
        onData(one.key, one.state === "changed" ? one.data : null, one);
      }
      return told;
    }
    const plan = (ms) => { clearTimeout(timer); if (running) timer = setTimeout(sync, ms); };
    // Calls that overlap share one request.
    function sync() {
      if (!running) return Promise.resolve();
      if (document.hidden) { plan(often); return Promise.resolve(); }
      return busy ??= (async () => {
        const told = await once();
        busy = null;
        if (!told.error) { failures = 0; onState({ state: "live", at: Date.now(), hello }); return plan(told.nextInMs || often); }
        if (final.has(told.error)) { running = false; clearTimeout(timer); return onState({ state: "refused", error: told.error }); }
        onState({ state: "waiting", error: told.error });
        plan(told.retryAfterMs || Math.min(often, 1000 * 2 ** failures++));
      })();
    }
    async function act(op, input, requestId) {
      if (!session) return { error: "not_connected", requestId };
      let told = await say("act", { session, requestId, op, input });
      if (told.error === "not_connected") {
        session = null;
        if (open.delete(requestId)) told = { error: "unknown" };
        else if (!(await connect()).error) told = await say("act", { session, requestId, op, input });
      }
      if (told.error === "unreachable") open.add(requestId); else open.delete(requestId);
      if (!told.error || told.error === "unknown") void sync();
      return { ...told, requestId };
    }
    root.addEventListener("stale", () => void sync());
    return {
      want(next) { reads = next; }, sync, act,
      start() { running = true; return sync(); },
      stop() { running = false; clearTimeout(timer); if (session) void say("close", { session }); session = null; },
    };
  }

  const stop = (title, lines) => root.replaceChildren(Object.assign(document.createElement("h1"), { textContent: title }),
    ...lines.map((line) => Object.assign(document.createElement("p"), { textContent: line })));
  async function start() {
    const answer = await fetch("/ui/declarations.json"), declarations = await answer.json();
    if (!answer.ok) return stop("画面の宣言を読めません", [declarations.file ? `${declarations.file}: ${declarations.message}` : "宣言のファイルがありません。"]);
    const mine = (kind) => declarations.find((one) => one.kind === kind && (kind !== "app" || one.name === root.dataset.app));
    const view = openUi({ root, own: true, link, operations: mine("operations"),
      declarations: [mine("app"), ...declarations.filter(({ kind }) => kind === "scene" || kind === "part")] });
    addEventListener("pagehide", (event) => { if (!event.persisted) view.stop(); });
  }
  start().catch((error) => stop("画面を開けませんでした", [error.message]));
})();
