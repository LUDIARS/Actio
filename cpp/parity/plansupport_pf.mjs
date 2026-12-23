// Pf (Praeforma) からの取り込み。仕様、仕様修正タスク、実装確認。Pf は代役で、プロジェクト ID ごとに決まった応答を返す。
const at = "2026-12-01T00:00:00Z";
const root = "/api/teams/team/planning/praeforma/projects";

const spec = (id, more = {}) => ({ zeta: "捨てる", id, projectId: "P", code: `S-${id}`, title: `仕様 ${id}`, description: null, status: "approved",
  version: 3, priority: "must", ...more });
const specs = {
  plain: { spec: spec("plain", { postconditions: ["後"], preconditions: ["前1", "前2"], description: "説明\u2028\u007f\b" }),
    targets: [{ b: 1, a: [1.50, 1e21, 1e-7, -0], 10: "x", 2: "y" }, "t", null], extra: 1,
    acceptance: [{ later: { deep: [true] }, text: "満たす", enabled: true, kind: "must" }, { text: "無効", enabled: false }] },
  known: { spec: spec("known", { version: 1.5, priority: "should" }), targets: [], acceptance: [] },
  sprint: { spec: spec("sprint"), targets: [], acceptance: [{ text: "x", enabled: true }] },
  done: { spec: spec("done"), targets: [], acceptance: [] },
  obsolete: { spec: spec("obsolete", { status: "obsolete" }), targets: [], acceptance: [] },
  moved: { spec: spec("moved", { projectId: "Q" }), targets: [], acceptance: [] },
  broken: { spec: { ...spec("broken"), version: "3" }, targets: [], acceptance: [] },
};

const revision = (id, more = {}) => ({ id, projectId: "P", title: `直す ${id}`, status: "open", layoutId: null, sceneName: "場面  名", extra: { b: 1, a: 2 },
  app: { platform: "win", name: " 作品\n名 ", other: 1, build: "1.2" }, annotationCount: 1, assignee: null, externalRef: null, revision: 4,
  createdAt: at, updatedAt: at, resolvedAt: null, ...more });
const box = [0.1, 0.25, 0.5, 1];
const annotations = [
  { id: "a1", shotId: "s1", kind: "pen", note: "赤\n い  所\u3000", points: [1, 2] },
  { id: "a2", shotId: "s1", kind: "select", target: { label: "ボタン", path: "/root/b", id: "x" } },
  { id: "a3", shotId: "s1", kind: "select", target: { id: "only-id" }, note: "n" },
  { id: "a4", shotId: "s1", kind: "select", target: { label: 3 }, note: "型違い" },
  { id: "a5", shotId: "s1", kind: "layout", target: { label: "枠" }, rect: box, toRect: [1, 2, 3, 4], note: "動かす" },
  { id: "a6", shotId: "s1", kind: "layout", target: {}, rect: box, toRect: box, host: { unit: "px", from: [10, 20, 30.5, 40], to: [-1, 0, 1e21, 2] } },
  { id: "a7", shotId: "s1", kind: "layout", target: {}, rect: [1, 2, 3], toRect: box, note: "壊れた枠" },
  { id: "a8", shotId: "s1", kind: "新 種類", note: "長".repeat(290) + "😀".repeat(20) },
];
const detail = (id, more = {}, payload = {}) => ({ task: revision(id, more), rest: 1,
  payload: { shots: [{ id: "s1", scene: { name: " 一 番 " } }, { id: "s2" }], annotations, ...payload },
  images: [{ shotId: "s1", contentType: "image/png", deletedAt: null, url: "https://pf/1" },
    { shotId: "s/2", contentType: "image/png", deletedAt: at, url: "https://pf/2" }, { shotId: "s3", contentType: "x", deletedAt: null, url: null }] });
const revisions = {
  open: detail("open"), taken: detail("taken", { status: "in_progress", assignee: "someone" }, { shots: [] }),
  "日本 語": detail("日本 語", { sceneName: null }, { shots: [{ id: "s1" }], annotations: [] }),
  conflict: detail("conflict"), resolved: detail("resolved", { status: "resolved" }), rejected: detail("rejected", { status: "rejected" }),
  moved: detail("moved", { projectId: "Q" }), other: detail("別の ID"), broken: detail("broken", { revision: 0 }),
};

const subjects = [["none", "r1"], ["working", "r1"], ["returned", "r1"], ["ready", "r1"], ["accepted", "r1"], ["changed", "r2"]]
  .map(([id, revision]) => ({ kind: "spec", id, title: `対象 ${id}`, revision, description: "内容", extra: 1 }))
  .concat({ kind: "scenario", id: "ready", title: "シナリオ", revision: "r1", description: "" });

// 対象 accepted の指紋。タスクは localeCompare の順 (w2, W3) で、SQL の順 (W3, w2) とは違う。
const accepted = "d57b47ecf16ba5655b5984807259cee6bbd0f32b4ddd548e858a21b957fa379d";

const png = "PNG の代わり";
function praeforma({ method, path }) {
  const url = new URL(path, "http://pf");
  const [, , , project, area, id, , shot] = url.pathname.split("/").map(decodeURIComponent);
  if (project === "down") return { status: 503, json: {} };
  if (project === "html") return { text: "<html>" };
  if (project === "redirect") return { status: 302, headers: { location: "/api/projects" }, json: {} };
  if (!project) {
    const offset = Number(url.searchParams.get("offset"));
    return { json: { items: Array.from({ length: offset ? 1 : 50 }, (_, index) => ({ name: `N${offset + index}`, id: `p${offset + index}`, more: 1 })) } };
  }
  if (area === "specs" && !id) return { json: { items: project === "P" ? [spec("plain"), spec("known")] : [{ id: "x" }] } };
  if (area === "specs") return specs[id] ? { json: specs[id] } : { status: 404, json: {} };
  if (area === "review-overlay") return { json: { projectId: project === "wrong" ? "P" : project, teamId: project === "foreign" ? "other" : "team", subjects } };
  if (shot) return shot === "s1" ? { text: png, headers: { "content-type": "Image/PNG; charset=binary" } }
    : shot === "big" ? { text: "x".repeat(1024 * 1024 + 1), headers: { "content-type": "image/webp" } } : { text: "svg", headers: { "content-type": "image/svg+xml" } };
  if (method === "PATCH") return id === "conflict" ? { status: 409, json: {} } : { json: { task: { ...revisions[id].task, status: "in_progress", revision: 5 } } };
  if (id) return revisions[id] ? { json: revisions[id] } : { status: 404, json: {} };
  if (project === "mixed") return { json: { items: [revision("open")], hasMore: false, counts: { open: 1, in_progress: 0, resolved: 0, rejected: 0 } } };
  return { json: { counts: { rejected: 0, open: 2, in_progress: 1, resolved: 0, all: 3 }, hasMore: true, extra: 1,
    items: [revision("open"), revision("registered", { status: url.searchParams.get("status") })] } };
}

const backlog = { assigneeId: "actio-local", deadline: "2026-12-24T10:00:00.1239+09:00", estimatedMinutes: 90 };
const importSpec = (name, id, body, more) => ({ name: `仕様の登録: ${name}`, method: "POST", path: `${root}/P/specs/${id}/backlog`, body, ...more });
const takeRevision = (name, id, body, more) => ({ name: `修正の登録: ${name}`, method: "POST", path: `${root}/P/revision-tasks/${encodeURIComponent(id)}/backlog`, body, ...more });
const act = (name, subject, body, more) => ({ name: `実装確認: ${name}`, method: "POST", path: `${root}/P/implementation/${subject}`, body, ...more });
const reviewed = { ...backlog, reviewNote: " 見た " };
const noted = { ...backlog, note: " 直す " };

// 代役が 503、契約外、別の所属を返す。Node も経路ごとの文で 502 を返すことを確かめた。
const fails = "Pf の異常を 502 にする経路";

// The secret is a fixed test vector (bcryptjs, cost 4), not a credential.
const secret = "9f3c".repeat(16);
const hash = "$2a$04$ABCDEFGHIJKLMNOPQRSTUupwqZNG6h9sGc/Q62Hm1aHwhEsPNU4nC";
const client = (id, scopes, active = true) => `('${id}', 'actio-local', '${id}', 'c-${id}', '${hash}', '${JSON.stringify(scopes)}', ${active}, '${at}', '${at}')`;
const service = (name, id, decider, more) => ({ name: `API キーの実装確認: ${name}`, path: `${root}/P/implementation/service`,
  headers: { "x-api-client-id": `c-${id}`, "x-api-client-secret": secret, ...(decider && { "x-decided-by": decider }) }, ...more });

export default {
  env: { PRAEFORMA_TOKEN: "pf-token" },
  mocks: { PRAEFORMA_URL: praeforma },
  seed: `
    INSERT INTO users(id, created_at, updated_at) VALUES ('actio-local', '${at}', '${at}') ON CONFLICT DO NOTHING;
    INSERT INTO team_refs(id, slug, name, cc_settings, settings, synced_at) VALUES ('team', 'team', 'Team', '{}', '{}', '${at}'), ('other', 'other', 'Other', '{}', '{}', '${at}');
    INSERT INTO team_members(team_id, user_id, role) VALUES ('team', 'mem', 'member'), ('team', 'ai:coder', 'ai'), ('other', 'far', 'member');
    INSERT INTO api_clients(id, user_id, name, client_id, client_secret_hash, scopes, is_active, created_at, updated_at) VALUES
      ${[client("tasks", ["tasks"]), client("calendar", ["calendar"]), client("off", ["tasks"], false)].join(", ")};
    INSERT INTO sprints(id, team_id, name, starts_on, ends_on, status, created_by, cadence_days, original_ends_on, buffer_ends_on, revision)
      VALUES ('sp', 'team', 'S', '2026-12-01', '2026-12-14', 'active', 'actio-local', 14, '2026-12-14', '2026-12-16', 2);
    INSERT INTO tasks(id, owner_id, assignee_id, title, team_id, lane, status, source, source_ref, created_at, updated_at, slack_days, completion_score,
        plugin_payload, blocked_by, sprint_id, executor_type, ai_executor, requirements, estimated_minutes) VALUES
      ('known', 'actio-local', 'ai:coder', 'K "引用" \t', 'team', 'backlog', 'open', 'praeforma-review', 'team:P:known', '${at}', '2026-12-02 03:04:05.6789', 1.25, 1e-7,
        '{"z": 1.0, "a": {"10": null, "9": 1e3}}', '["x"]', NULL, 'ai', 'coder', '前の要件', 5),
      ('insprint', 'actio-local', 'mem', 'S', 'team', 'backlog', 'open', 'praeforma-review', 'team:P:sprint', '${at}', '${at}', 'NaN', NULL, NULL, '[]', 'sp', 'ai', 'other', NULL, NULL),
      ('finished', 'actio-local', 'mem', 'D', 'team', 'backlog', 'done', 'praeforma-review', 'team:P:done', '${at}', '${at}', NULL, NULL, NULL, '[]', NULL, 'human', NULL, NULL, NULL),
      ('registered', 'actio-local', 'mem', 'R', 'team', 'backlog', 'in_progress', 'praeforma-revision', 'team:P:registered', '${at}', '${at}', NULL, NULL, NULL, '[]', NULL, 'human', NULL, NULL, NULL),
      ('w1', 'actio-local', 'mem', 'W1', 'team', 'backlog', 'open', NULL, NULL, '${at}', '${at}', NULL, NULL, NULL, '[]', NULL, 'human', NULL, NULL, NULL),
      ('w2', 'actio-local', 'mem', 'W2', 'team', 'backlog', 'done', NULL, NULL, '${at}', '${at}', NULL, NULL, NULL, '[]', NULL, 'human', NULL, NULL, NULL),
      ('W3', 'actio-local', 'mem', 'W3', 'team', 'backlog', 'done', NULL, NULL, '${at}', '${at}', NULL, NULL, NULL, '[]', NULL, 'human', NULL, NULL, NULL),
      ('far', 'actio-local', 'far', 'F', 'other', 'backlog', 'open', NULL, NULL, '${at}', '${at}', NULL, NULL, NULL, '[]', NULL, 'human', NULL, NULL, NULL);
    INSERT INTO pf_implementation_task_versions VALUES ('w2', 7);
    INSERT INTO pf_implementation_links(team_id, project_id, subject_kind, subject_id, task_id, specification_revision, is_backlog, actor_id, note, linked_at) VALUES
      ('team', 'P', 'spec', 'working', 'w1', 'r1', 0, 'mem', 'n', '${at}'), ('team', 'P', 'spec', 'returned', 'w1', 'r1', 1, 'mem', 'n', '${at}'),
      ('team', 'P', 'spec', 'returned', 'w2', 'r1', 0, 'mem', 'n', '${at}'), ('team', 'P', 'spec', 'ready', 'w2', 'r1', 0, 'mem', 'n', '${at}'),
      ('team', 'P', 'spec', 'accepted', 'w2', 'r1', 0, 'mem', 'n', '${at}'), ('team', 'P', 'spec', 'accepted', 'W3', 'r0', 0, 'mem', 'n', '${at}'), ('team', 'P', 'spec', 'changed', 'far', 'r1', 0, 'mem', 'n', '${at}');
    INSERT INTO pf_implementation_reviews VALUES ('review', 'team', 'P', 'spec', 'accepted', '${accepted}', 'mem', '確認した', '${at}');`,
  steps: [
    { path: root },
    { name: "知らないチーム", path: "/api/teams/missing/planning/praeforma/projects" },
    { path: `${root}/P/specs` },
    { name: "契約に合わない一覧", fails, path: `${root}/bad/specs` },
    { name: "Pf が 503", fails, path: `${root}/down/specs` },
    { name: "Pf が JSON でない", fails, path: `${root}/html/specs` },
    { name: "Pf が転送を返す", fails, path: `${root}/redirect/specs` },
    { name: "仕様", path: `${root}/P/specs/plain`, save: { plain: "fingerprint" } },
    { name: "登録済みの仕様", path: `${root}/P/specs/known`, save: { known: "fingerprint", knownTask: "existingTask.fingerprint" } },
    { path: `${root}/P/specs/sprint`, save: { sprint: "fingerprint", sprintTask: "existingTask.fingerprint" } },
    { path: `${root}/P/specs/done`, save: { done: "fingerprint", doneTask: "existingTask.fingerprint" } },
    { path: `${root}/P/specs/obsolete`, save: { obsolete: "fingerprint" } },
    { name: "所属の違う仕様", fails, path: `${root}/P/specs/moved` },
    { name: "契約に合わない仕様", fails, path: `${root}/P/specs/broken` },
    { name: "無い仕様", fails, path: `${root}/P/specs/missing` },

    importSpec("壊れた JSON", "plain", "{"),
    importSpec("空", "plain", {}),
    importSpec("型違い", "plain", { fingerprint: "", assigneeId: 1, existingFingerprint: 3, deadline: "2026-02-29T00:00:00Z", estimatedMinutes: 1.5, reviewNote: "  ", x: 1, y: 2 }),
    importSpec("範囲外", "plain", { ...reviewed, fingerprint: "f", existingFingerprint: null, deadline: "2026-12-24T10:00", estimatedMinutes: -1, reviewNote: "長".repeat(5001) }),
    importSpec("配列", "plain", []),
    importSpec("Pf に無い", "missing", { ...reviewed, fingerprint: "f" }, { fails }),
    importSpec("仕様が変わった", "obsolete", { ...reviewed, fingerprint: "f", assigneeId: "nobody" }),
    importSpec("廃止", "obsolete", { ...reviewed, fingerprint: "{{obsolete}}", assigneeId: "nobody" }),
    importSpec("担当者がいない", "plain", { ...reviewed, fingerprint: "{{plain}}", assigneeId: "far", existingFingerprint: "x" }),
    importSpec("無い登録の指紋", "plain", { ...reviewed, fingerprint: "{{plain}}", existingFingerprint: "x" }),
    importSpec("新規", "plain", { ...reviewed, fingerprint: "{{plain}}" }),
    importSpec("もう一度", "plain", { ...reviewed, fingerprint: "{{plain}}", existingFingerprint: null }),
    importSpec("登録済みを見ていない", "known", { ...reviewed, fingerprint: "{{known}}" }),
    importSpec("登録済みが変わった", "known", { ...reviewed, fingerprint: "{{known}}", existingFingerprint: "{{sprintTask}}" }),
    importSpec("登録済みを更新", "known", { ...reviewed, fingerprint: "{{known}}", existingFingerprint: "{{knownTask}}", assigneeId: "mem", deadline: "2026-12-24T23:59Z" }),
    importSpec("スプリント中を更新", "sprint", { ...reviewed, fingerprint: "{{sprint}}", existingFingerprint: "{{sprintTask}}", assigneeId: "ai:coder" }),
    importSpec("完了済み", "done", { ...reviewed, fingerprint: "{{done}}", existingFingerprint: "{{doneTask}}" }),

    { path: `${root}/P/revision-tasks` },
    { path: `${root}/P/revision-tasks?status=in_progress&offset=%2050%20&status=open&pid=x` },
    { path: `${root}/P/revision-tasks?offset=0x10` },
    ...["status=closed&offset=-1", "offset=abc", "offset=1.5", "offset=10001", "offset=", "offset=1e2", "status="].map(query => ({ path: `${root}/P/revision-tasks?${query}` })),
    { name: "ほかのプロジェクトが混じる", fails, path: `${root}/mixed/revision-tasks` },
    { name: "Pf が 503 の修正一覧", fails, path: `${root}/down/revision-tasks` },
    ...Object.keys(revisions).concat("missing").map(id => ({ path: `${root}/P/revision-tasks/${encodeURIComponent(id)}`,
      ...["moved", "other", "broken", "missing"].includes(id) && { fails } })),
    ...["s1", "big", "svg"].map(shot => ({ path: `${root}/P/revision-tasks/open/images/${shot}`,
      compareHeaders: ["content-type", "content-length", "x-content-type-options", "cache-control"].slice(0, shot === "s1" ? 4 : 1), ...shot !== "s1" && { fails } })),
    takeRevision("空", "open", null),
    takeRevision("型違い", "open", { ...noted, note: "", assigneeId: "", extra: 1 }),
    takeRevision("無い", "missing", noted, { fails }),
    takeRevision("対応済み", "resolved", noted),
    takeRevision("却下", "rejected", noted),
    takeRevision("担当者がいない", "open", { ...noted, assigneeId: "far" }),
    takeRevision("新規", "open", noted),
    takeRevision("もう一度", "open", noted),
    takeRevision("着手済みで AI が担当", "taken", { ...noted, assigneeId: "ai:coder" }),
    takeRevision("注釈なし", "日本 語", noted),
    takeRevision("書き戻しの失敗", "conflict", noted),
    { name: "登録後の一覧", path: `${root}/P/revision-tasks` },

    { path: `${root}/P/implementation`, save: { none: "items.0.fingerprint", returned: "items.2.fingerprint", ready: "items.3.fingerprint", changed: "items.5.fingerprint" } },
    { name: "ID の違う manifest", fails, path: `${root}/wrong/implementation` },
    { name: "ほかのチームの manifest", path: `${root}/foreign/implementation` },
    { name: "Pf が 503 の実装確認", fails, path: `${root}/down/implementation` },
    { name: "API キーの無い実装確認", path: `${root}/P/implementation/service` },
    service("知らないキー", "none", "mem"),
    service("止めたキー", "off", "mem"),
    service("違うシークレット", "tasks", "mem", { headers: { "x-api-client-id": "c-tasks", "x-api-client-secret": "x" } }),
    service("足りない scope", "calendar"),
    service("決めた人が無い", "tasks"),
    service("ほかのチームの人", "tasks", "far"),
    service("AI メンバー", "tasks", "ai:coder"),
    service("メンバー", "tasks", "mem"),
    service("Pf が 503", "tasks", "mem", { fails, path: `${root}/down/implementation/service` }),
    service("ほかのチームの manifest", "tasks", "mem", { path: `${root}/foreign/implementation/service` }),
    act("壊れた JSON", "spec/none", "{"),
    act("知らない操作", "spec/none", { action: "x" }),
    act("足りない", "spec/none", { action: "backlog", more: 1 }),
    act("持ち主は確認できない", "spec/ready", { action: "confirm", fingerprint: "{{ready}}", note: "よい" }),
    act("Pf が 503", "spec/none", { action: "link", fingerprint: "x", note: "n", taskId: "w1" }, { fails, path: `${root}/down/implementation/spec/none` }),
    act("ほかのチーム", "spec/none", { action: "link", fingerprint: "x", note: "n", taskId: "w1" }, { path: `${root}/foreign/implementation/spec/none` }),
    act("無い対象", "scenario/none", { action: "link", fingerprint: "x", note: "n", taskId: "w1" }),
    act("古い指紋", "spec/none", { action: "link", fingerprint: "x", note: "n", taskId: "w1" }),
    act("ほかのチームのタスク", "spec/none", { action: "link", fingerprint: "{{none}}", note: "n", taskId: "far" }),
    act("紐付け", "spec/none", { action: "link", fingerprint: "{{none}}", note: " n ", taskId: "w1" }),
    act("版を進める", "spec/changed", { action: "link", fingerprint: "{{changed}}", note: "n", taskId: "w2" }),
    act("メンバーでない担当者", "spec/ready", { action: "backlog", fingerprint: "{{ready}}", note: "n", ...backlog, title: "t" }),
    act("差し戻し", "spec/ready", { action: "backlog", fingerprint: "{{ready}}", note: "n", ...backlog, title: " 差し戻し ", assigneeId: "ai:coder" }, { volatile: ["item.fingerprint"] }),
    { name: "操作後の実装確認", path: `${root}/P/implementation`, volatile: ["items.3.fingerprint"] },
  ],
  tables: ["tasks", "SELECT * FROM task_spec_reviews ORDER BY created_at", "sprints", "SELECT * FROM sprint_changes ORDER BY event_order", "pf_implementation_links", "pf_implementation_reviews",
    "SELECT v.revision, t.title FROM pf_implementation_task_versions v JOIN tasks t ON t.id = v.task_id ORDER BY t.title, v.revision"],
};
