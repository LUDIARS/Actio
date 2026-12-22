// Node 版の経路と C++ 候補の経路を突き合わせる。
//   node scripts/cpp-parity/routes.mjs [--json] [--missing]
// Node 側は src/app.ts のマウント表とルーターの定義、C++ 側は actio_route_list の出力 (実際に登録された表) を読む。
import { execFileSync } from "node:child_process";
import { readFileSync } from "node:fs";
import { homedir } from "node:os";
import { join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const root = resolve(fileURLToPath(new URL("../../", import.meta.url)));
const read = path => readFileSync(join(root, path), "utf8");

// [ファイル, ルーターの変数名, 付け根]。app.ts とモジュール内の .route() を展開したもの。
const planning = "/api/teams";
const mounts = [
  ["src/app.ts", "app", ""], ["modules/setup/routes.ts", "setupRoutes", "/api/setup"],
  ["src/auth/routes.ts", "compositeAuthRoutes", "/api/auth"], ["src/auth/routes.ts", "auth", "/api/auth"],
  ["modules/public-issues/routes.ts", "routes", "/api/public"],
  ["modules/task/chat/command-routes.ts", "chatCommandRoutes", "/api/chat/commands"],
  ["src/plugins/admin-routes.ts", "admin", "/api/admin"], ["src/plugins/links-routes.ts", "issueLinkRoutes", "/api/links"],
  ["src/plugins/comments-routes.ts", "commentRoutes", "/api/comments"],
  ["src/plugins/custom-fields-routes.ts", "customFieldRoutes", "/api/custom-fields"],
  ["src/plugins/dynamic-loader.ts", "sub", "/api/admin/modules/install-package"],
  ["modules/profile/routes.ts", "profile", "/api/profile"], ["modules/group/routes.ts", "groupRoutes", "/api/groups"],
  ["modules/task/routes.ts", "taskRoutes", "/api/tasks"], ["modules/task/team-routes.ts", "teamTaskRoutes", "/api/tasks"],
  ["modules/task/notifications/admin-routes.ts", "notificationAdminRoutes", "/api/tasks"],
  ["modules/task/team-member-routes.ts", "teamMemberRoutes", planning],
  ["modules/task/team/ai-member-routes.ts", "routes", planning],
  ["modules/task/planning/sprint-transfer-routes.ts", "sprintTransferRoutes", planning],
  ["modules/task/planning/routes.ts", "planningRoutes", planning],
  ["modules/task/implementation/routes.ts", "implementationRoutes", planning],
  ["modules/task/planning/spec-routes.ts", "praeformaRoutes", planning],
  ["modules/task/planning/revision-routes.ts", "revisionTaskRoutes", planning],
  ["modules/task/terpsichore/routes.ts", "terpsichoreRoutes", planning],
  ["modules/task/terpsichore/execution-routes.ts", "executionRoutes", planning],
  ["modules/task/scrum-master/phase-routes.ts", "scrumMasterPhaseRoutes", planning],
  ["modules/task/scrum-master/role-routes.ts", "scrumMasterRoleRoutes", planning],
  ["modules/task/sprint-gates/routes.ts", "sprintGateRoutes", planning],
  ["modules/task/autonomous-sprint/routes.ts", "autonomousSprintRoutes", planning],
  ["modules/task/chat/routes.ts", "chatRoutes", planning],
  ["modules/task/critical-path/routes.ts", "criticalPathRoutes", planning],
  ["modules/task/team/project-routes.ts", "teamProjectRoutes", planning],
  ["modules/task/team/project-routes.ts", "ccProjectRoutes", "/api/projects"],
  ["modules/notification/routes.ts", "notification", "/api/webhooks"], ["modules/notification/routes.ts", "notification", "/api/m5"],
  ["modules/notification/channels/webhook/routes.ts", "webhookRoutes", "/api/webhooks/webhooks"],
  ["modules/notification/channels/webhook/routes.ts", "webhookRoutes", "/api/m5/webhooks"],
  ["modules/user-prefs/routes.ts", "userPrefsRoutes", "/api/user-prefs"],
  ["modules/external-api/routes.ts", "externalApi", "/api/external"],
  ["modules/external-api/key-management.ts", "keyManagement", "/api/external/clients"],
  ["modules/external-api/routes.ts", "calendarApi", "/api/external/calendar"],
  ["modules/external-api/routes.ts", "remindersApi", "/api/external/reminders"],
  ["modules/external-api/routes.ts", "schedulesApi", "/api/external/schedules"],
  ["modules/external-api/routes.ts", "tasksApi", "/api/external/tasks"],
  ["modules/pm/routes.ts", "pmRoutes", "/api/pm"], ["modules-ext/example/server.ts", "app", "/api/example"],
  ["modules/settings/routes.ts", "settingsRoutes", "/api/settings"], ["modules/secrets/routes.ts", "secretsRoutes", "/api/secrets"],
  ["src/admin/db-viewer.ts", "dbViewer", "/api/admin/db"], ["src/ws/handler.ts", "app", ""],
];
const loops = { "modules/task/autonomous-sprint/routes.ts": { action: /for \(const action of \[([^\]]+)\]/ } };

export function nodeRoutes() {
  const found = [];
  for (const [file, name, prefix] of mounts) {
    const source = read(file);
    const constants = Object.fromEntries([...source.matchAll(/^(?:export )?const (\w+) = (["`][^\n]*["`]|\w+ \+ "[^"\n]*");/gm)].map(match => [match[1], match[2]]));
    if (name === "app" && file === "src/app.ts") constants.CORPUS_MANIFEST_PATH = '"/.well-known/corpus-service.json"';
    const evaluate = expression => expression.split(/\s*\+\s*/).flatMap((part, index, all) => index ? [] : [all]).map(parts =>
      parts.map(part => /^["`]/.test(part) ? part.slice(1, -1).replace(/\$\{(\w+)\}/g, (_, key) => evaluate(constants[key]))
        : constants[part] ? evaluate(constants[part]) : `<${part}>`).join(""))[0];
    const call = new RegExp(`^\\s*${name}\\.(get|post|put|patch|delete|all|on)\\(\\s*(\\[[^\\]]+\\],\\s*)?((?:"[^"]*"|\`[^\`]*\`|\\w+)(?:\\s*\\+\\s*(?:"[^"]*"|\\w+))*)\\s*,`, "gm");
    for (const match of source.matchAll(call)) {
      const line = source.slice(0, match.index).split("\n").length + (match[0].startsWith("\n") ? 1 : 0);
      let paths = [evaluate(match[3])];
      for (const [variable, pattern] of Object.entries(loops[file] ?? {})) {
        const values = pattern.exec(source)?.[1].match(/"[^"]+"/g)?.map(value => value.slice(1, -1)) ?? [];
        paths = paths.flatMap(path => path.includes(`<${variable}>`) ? values.map(value => path.replace(`<${variable}>`, value)) : [path]);
      }
      const methods = match[2] ? match[2].match(/"([A-Z]+)"/g).map(value => value.slice(1, -1)) : [match[1].toUpperCase()];
      for (const method of methods) for (const path of paths)
        found.push({ method, path: `${prefix}${path === "/" && prefix ? "" : path}`, source: `${file}:${line}` });
    }
  }
  return found;
}
// {rest:*} は無い経路の受け口なので、変数 1 つの経路とは別に数える。
const key = ({ method, path }) => `${method} ${path.replace(/\{\w+:\*\}/g, "{*}").replace(/:\w+|\{\w+(:[^}]*)?\}/g, "{}")}`;

export function cppRoutes(binary) {
  return execFileSync(binary, { encoding: "utf8" }).trim().split("\n").map(line => {
    const [method, path] = line.split(" ");
    return { method, path };
  });
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const work = process.env.ACTIO_CPP_WORK ?? join(homedir(), ".cache/actio-cpp");
  const id = execFileSync("sh", ["-c", `printf '%s' "$1" | cksum | cut -d' ' -f1`, "sh", root], { encoding: "utf8" }).trim();
  const binary = process.env.ACTIO_ROUTE_LIST ?? join(work, `build-${id}`, "actio_route_list");
  const node = nodeRoutes();
  const cpp = cppRoutes(binary);
  const have = new Set(cpp.map(key)), known = new Set(node.map(key));
  const rows = node.map(route => ({ ...route, cpp: have.has(key(route)) }));
  if (process.argv.includes("--json")) console.log(JSON.stringify(rows, null, 1));
  else for (const row of rows) if (!process.argv.includes("--missing") || !row.cpp) console.log(`${row.cpp ? "済" : "未"} ${row.method} ${row.path}  ${row.source}`);
  console.error(`Node ${rows.length} 経路, C++ 済 ${rows.filter(row => row.cpp).length}, 未 ${rows.filter(row => !row.cpp).length}`);
  for (const route of cpp) if (route.path.startsWith("/")) if (!known.has(key(route))) console.error(`C++ だけにある: ${route.method} ${route.path}`);
}
