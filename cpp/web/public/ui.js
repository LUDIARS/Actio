// The only JavaScript of the Actio screens. The C++ server sends finished HTML; this file swaps parts of a page
// without a reload and keeps what the browser alone knows. Every link and form also works without it.
//
//   data-swap="a b"      link or form: fetch the answer and replace the elements with these ids
//   data-append="a"      link: add the answer's children of #a to the end of ours
//   data-confirm="…"     form: ask first
//   data-auto            select: submit its form when changed
//   data-fill="…"        button: put its value into the field with this id
//   data-src="…"         details: load its [data-body] when opened
//   data-remember        details: keep closed ones in the actio_closed cookie
//   data-open="…"        button: open the <dialog> with this id; <form method="dialog"> closes it
//   data-show            dialog: open as soon as it arrives
//   data-copy="…"        button: copy the text or the value of this id, or its own value without an id
//   data-filter="…"      input: show only the children of this id that contain the typed words
//   data-typing          field: submit its form while typing
//   data-once            element: shown once, so no automatic reload takes it away and leaving the page removes it
//   data-toggle="id cls" button: switch a class
//   data-live="event"    element: refresh when the server announces the event
//   data-declared        element: a declared screen (declared.js). It reads again by itself: news and a return to the
//                        page arrive there as the event "stale", and the page is never reloaded under it
//   data-draft           form: ask before losing what was typed; "typed" when the server filled it with unsaved text.
//                        data-edited marks it once a field changed
//   data-resend="key"    form: what its data-keep button sends is kept until an answer comes. With no answer, or an
//                        answer that is data-held, the form is locked and sends exactly the same content again
"use strict";
const $ = (id) => document.getElementById(id);
const ids = (text) => (text || "").split(" ").filter(Boolean);
const remember = (name, value) => { document.cookie = `${name}=${encodeURIComponent(value)};path=/;max-age=31536000;samesite=lax`; };
const drafts = new Set();
const turns = new Map();
let quietUntil = 0;

function replace(page, id) {
  const old = $(id), fresh = page.getElementById(id);
  if (!old || !fresh) return;
  for (const row of old.querySelectorAll("details[id][open]")) page.getElementById(row.id)?.setAttribute("open", "");
  const focused = old.contains(document.activeElement) && document.activeElement.id;
  old.replaceWith(document.adoptNode(fresh));
  if (focused) $(focused)?.focus();
  show();
}
// Once per arrival: a dialog that was closed stays closed when another part changes.
const show = () => { for (const dialog of document.querySelectorAll("dialog[data-show]")) { delete dialog.dataset.show; dialog.showModal(); } };

// Ask for a page and take over only the named parts. A newer request for the same parts wins over a late answer.
async function load(url, options, { swap = [], append = "", keepUrl = false, busy = null }) {
  const key = [...swap, append].join(), turn = (turns.get(key) || 0) + 1;
  turns.set(key, turn);
  const once = busy?.dataset.resend;
  if (once) sending.add(once);
  const buttons = busy ? [...busy.querySelectorAll("button:enabled")] : [];
  buttons.forEach((button) => { button.disabled = true; });
  try {
    const answer = await fetch(url, { ...options, headers: { "X-Actio-Parts": [...swap, append].join(" ").trim() } });
    const page = new DOMParser().parseFromString(await answer.text(), "text/html");
    const settled = resendForm(page, once);
    if (settled && !("held" in settled.dataset)) sessionStorage.removeItem(once);
    if (turns.get(key) !== turn || (once && !busy.isConnected)) return;
    if (!page.querySelector("[data-screen]")) throw new Error(answer.status);
    if (append) {
      for (const row of [...(page.getElementById(append)?.children || [])]) if (!row.id || !$(row.id)) $(append).append(row);
      $(append).dataset.extended = "1";
    }
    swap.forEach((id) => replace(page, id));
    if (!keepUrl && answer.ok) history.replaceState(null, "", page.querySelector("[data-screen]").dataset.screen);
    $("ui-error").hidden = true;
  } catch (error) {
    $("ui-error").textContent = `Error: 通信できませんでした (${error.message})`;
    $("ui-error").hidden = false;
    if (once && sessionStorage.getItem(once)) lock(busy);
  } finally {
    sending.delete(once);
    buttons.forEach((button) => { button.disabled = false; });
    askAgain();
  }
}

// ---- Forms whose last sending may or may not have arrived ----
const resendForm = (page, key) => key && page.querySelector(`form[data-resend="${CSS.escape(key)}"]`);
const sending = new Set();
function lock(form) {
  form.dataset.held = "";
  for (const set of form.querySelectorAll("fieldset")) set.disabled = true;
}
function sentBefore(form, pressed) {
  const fields = new URLSearchParams(sessionStorage.getItem(form.dataset.resend) || new FormData(form));
  fields.set("held", "1");
  fields.set("do", pressed);
  return fields;
}
// Back on such a form: lock it and let the server say whether the sending arrived.
function askAgain() {
  for (const form of document.querySelectorAll("form[data-resend]:not([data-held])")) {
    const key = form.dataset.resend;
    if (sending.has(key) || !sessionStorage.getItem(key)) continue;
    lock(form);
    load(form.action, { method: "POST", body: sentBefore(form, "") }, { swap: ids(form.dataset.swap), busy: form });
  }
}
askAgain();

document.addEventListener("submit", (event) => {
  const form = event.target, post = form.method === "post";
  if (form.dataset.confirm && !confirm(form.dataset.confirm)) return event.preventDefault();
  if (form.elements.return) form.elements.return.value = location.pathname + location.search;
  if (!form.dataset.swap) return;
  event.preventDefault();
  const held = "held" in form.dataset, fields = held ? sentBefore(form, event.submitter?.value ?? "") : new URLSearchParams(new FormData(form, event.submitter));
  if (!held && form.dataset.resend && event.submitter && "keep" in event.submitter.dataset) sessionStorage.setItem(form.dataset.resend, fields);
  if (post) quietUntil = Date.now() + 2000;
  load(post ? form.action : `${form.action}?${fields}`, post ? { method: "POST", body: fields } : {}, { swap: ids(form.dataset.swap), busy: form });
});

document.addEventListener("click", (event) => {
  const link = event.target.closest("a[data-swap]"), button = event.target.closest("button");
  if (link && !event.ctrlKey && !event.metaKey && !event.shiftKey) {
    event.preventDefault();
    load(link.href, {}, { swap: ids(link.dataset.swap), append: link.dataset.append, keepUrl: "keepUrl" in link.dataset });
  } else if (button?.dataset.fill) {
    $(button.dataset.fill).value = button.value;
  } else if (button?.dataset.open) {
    $(button.dataset.open).showModal();
  } else if (button && "copy" in button.dataset) {
    const source = $(button.dataset.copy) ?? button;
    navigator.clipboard.writeText(source.value ?? source.textContent).then(() => { button.textContent = "コピーしました"; }, () => getSelection().selectAllChildren(source));
  } else if (button?.dataset.theme) {
    if (button.dataset.theme === "system") delete document.documentElement.dataset.theme;
    else document.documentElement.dataset.theme = button.dataset.theme;
    remember("actio_theme", button.dataset.theme);
    for (const other of button.parentElement.children) other.setAttribute("aria-pressed", other === button);
  } else if (button?.dataset.toggle) {
    const [id, name] = button.dataset.toggle.split(" "), on = $(id).classList.toggle(name);
    for (const other of document.querySelectorAll(`[data-toggle="${button.dataset.toggle}"]`)) if (other.hasAttribute("aria-expanded")) other.setAttribute("aria-expanded", on);
  }
});

document.addEventListener("change", (event) => { if ("auto" in event.target.dataset) event.target.form.requestSubmit(); });

let typing;
document.addEventListener("input", ({ target }) => { if ("typing" in target.dataset) { clearTimeout(typing); typing = setTimeout(() => target.form.requestSubmit(), 150); } });

document.addEventListener("toggle", async (event) => {
  const row = event.target;
  if ("remember" in row.dataset) remember("actio_closed", [...document.querySelectorAll("details[data-remember]:not([open])")].map((one) => one.id).join(" "));
  if (!row.dataset.src || !row.open) return;
  const body = row.querySelector("[data-body]");
  try { body.innerHTML = await (await fetch(row.dataset.src)).text(); } catch (error) { body.textContent = `Error: ${error.message}`; }
}, true);

document.addEventListener("input", (event) => {
  if (!event.target.dataset.filter) return;
  const words = event.target.value.toLowerCase().split(/\s+/);
  for (const row of $(event.target.dataset.filter).children) row.hidden = !words.every((word) => row.textContent.toLowerCase().includes(word));
});

// ---- Coming back to the page, and news from the server ----
const unsaved = () => document.querySelector('[data-once], form[data-draft="typed"]') || [...drafts].some((form) => form.isConnected);
for (const type of ["input", "change"]) document.addEventListener(type, (event) => { if (event.target.form && "draft" in event.target.form.dataset) { drafts.add(event.target.form); event.target.form.dataset.edited = ""; } });
document.addEventListener("reset", (event) => drafts.delete(event.target));

let hiddenAt = 0;
const declared = () => document.querySelector("[data-declared]");
const stale = () => declared().dispatchEvent(new Event("stale"));
function resume(late) {
  if (!late || !navigator.onLine) return;
  if (declared()) return stale();
  if (unsaved()) $("ui-resume").hidden = false; else location.reload();
}
document.addEventListener("visibilitychange", () => {
  if (document.hidden) { hiddenAt = Date.now(); return; }
  resume(hiddenAt && (Date.now() - hiddenAt >= 60000 || (socket && socket.readyState !== WebSocket.OPEN)));
});
addEventListener("pageshow", (event) => resume(event.persisted));
addEventListener("pagehide", () => document.querySelector("[data-once]")?.remove());

let socket, wait = 1000;
function listen() {
  if (!document.querySelector("[data-live]")) return;
  socket = new WebSocket(`${location.protocol === "https:" ? "wss" : "ws"}://${location.host}/ws`);
  socket.onopen = () => { wait = 1000; };
  socket.onclose = () => { setTimeout(listen, wait); wait = Math.min(wait * 2, 30000); };
  socket.onmessage = ({ data }) => {
    const message = JSON.parse(data);
    if (message.type === "ping") return socket.send(JSON.stringify({ type: "pong", ts: message.ts }));
    if (message.type !== "notification" || Date.now() < quietUntil) return;
    if (declared()?.dataset.live.split(" ").includes(message.event)) return stale();
    const parts = [...document.querySelectorAll(`[data-live~="${CSS.escape(message.event)}"]`)]
      .filter((part) => !part.contains(document.activeElement) && !part.querySelector("[data-extended]")).map((part) => part.id);
    if (parts.length) load(location.href, {}, { swap: parts, keepUrl: true });
  };
}
listen();
show();
