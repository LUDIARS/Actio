---
title: Actio の API の一覧
type: interface
service: actio
domain: interface
status: draft
updated: 2026-12-25
---

# Actio の API の一覧

Actio の外から呼ばれる口の全部を、一つずつ定義する。書き方は AIFormat の `FORMAT_API.md`、
仕事を単位に分けて返す仕組み (チェーン) は `protocol/stateful-process-chain.md` に従う。

- 照らしたコードは main の `c08e3ff` (2026-12-24)、書いた日は 2026-12-25。対象は C++ の版 (`cpp/`) で、TypeScript の版は互換の元とする。
- API は 240 件。`単発` が 228 件、`チェーン` が 12 件。ほかに [画面の口](./screens.md) がある。
- **`チェーン` と書いた口は、今はまだ、終わるまで答えない形で動いている。** 目標の形を書いてある。HTTP と WebSocket での運び方は、
  AIFormat で決まっていないので、ここでは決めない。各定義の「切り替え」に今の形を書く。
- **受け入れケースは、どれもこの文書のために実行していない。** コードを読んで書いた、守るべき結果である。
- 今の実装が定義と違う所は、[今の実装との食い違い](#今の実装との食い違い)に番号を付けて書く。
- `cernere-project.json` は、Cernere に登録するときの宣言で、ここの定義とは別の物である。

## 共通の決まり

### 認証

要求した人は、次の順で決まる。各定義の「認証と認可」は、ここで決まった人に対する条件である。

| 種類 | 決まり方 | 何ができるか |
|---|---|---|
| この PC の持ち主 | 自分の PC だけで使う配置 (ローカルモード) で、`127.0.0.1` などから直接届き、中継の見出しも、よその origin も付いていない要求 | `admin` と同じ範囲。人のログインが要る口は使えない |
| Cloudflare Access を通った人 | ローカルモードで、中継の見出しがあり、Access の証明が正しい要求 | この PC の持ち主と同じ範囲。直接の接続だけに開く口は使えない |
| ログイン済みの利用者 | cookie `actio_token` か、`Authorization: Bearer` の証明。Actio が出したものか、Cernere が出したもの | 役割 (`admin`、`group_leader`、`general`) とチームの所属による |
| 匿名 | どれも無い | 認証が `要らない` の口だけ |
| 外部サービス | 下の[資格](#外部サービスの資格) | 資格の scope の範囲 |

- ローカルモードで、上の二つのどちらにも当たらない要求は、口に届く前に 403 `local_access_required` になる。
- AI の担当者は、チームに入っていても、人の権限を持たない。

### 外部サービスの資格

`X-API-Client-ID` と `X-API-Client-Secret` の見出しで渡す。作り方は [`external.client.create`](./external.md#externalclientcreate)。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401 | `Authentication required` (`message` 付き) | 0 | 見出しが無い |
| 401 | `Invalid credentials` | 0 | 知らない ID か、秘密が違う。作り直した後は新しい値を使う |
| 403 | `API client is disabled` | 0 | 止めた資格 |
| 403 | `Insufficient scope` (`requiredScopes`、`grantedScopes` 付き) | 0 | scope が足りない。`external.client.update` で足す |

一つの資格は、一人の利用者のものである。チームの口では、加えて `X-Decided-By` で、決めた人の Actio の利用者 ID を渡す。
その人が必要な役割を持たなければ 403 になる (`X-Decided-By (Actio user id) is required for service requests`、`decided_by user does not hold the required team role`)。

### 応答とエラー

- 成功は 200 で、作った口は 201。本文は JSON (`application/json`)。例外は各定義に書く。
- 失敗は `{ "error": 文 }`。項目を足すときは各定義に書く。**今は、機械が読む番号ではなく文である。** 文を変えると、比べている相手が壊れる。
- 表の「再試行」は、同じ要求をもう一度送ってよければ 1、直してから送るなら 0。書き込みは、1 でも、先に結果を読んで確かめる。
- 応答は `Cache-Control: no-store` で返す。例外は公開の口だけ。
- 日時は UTC の ISO 8601 で返す。違うものは各定義に書く。

どの口でも起きるエラーは次のとおりで、各定義には書かない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `invalid_json`、`Invalid JSON body` | 0 | 本文が JSON でない |
| 400 | `teamId is required` | 0 | チームを決められない |
| 401 | `Authentication required` | 0 | 匿名。ログインする |
| 403 | `Forbidden` | 0 | 役割か所属が足りない |
| 403 | `local_access_required` | 0 | ローカルモードで、許していない経路から届いた |
| 404 | (文字だけの `404 Not Found`) | 0 | 知らないアドレスか method |
| 411 | - | 0 | 長さの無い本文 (chunked)。`Content-Length` を付ける |
| 413 | `Request body is too large` | 0 | 本文が上限を超えた |
| 421 | - | 0 | ローカルモードで、`Host` が自分の名前でない |
| 500 | `Internal server error` | 0 | 思わぬ失敗。ログを見る |
| 503 | `Database unavailable` | 1 | データベースに届かないか、期限を過ぎた |
| 503 | `ほかのサービスの応答を待つ要求が多いため、…` | 1 | 外を待つ要求が上限に達した。少し待つ |

### 上限と期限

| 項目 | 値 | 超えたとき |
|---|---|---|
| 要求の本文 | 1 MiB。小さい口は各定義に書く | 413 |
| 口の期限 | 8 秒。違う口は各定義に書く | 503 か、相手のエラー |
| 同時に処理する要求 | 64 | 順番を待つ |
| ほかのサービスを待つ要求 | 全体で 48、同じ相手に 32 | 503 |
| WebSocket の命令 | 短い命令 4、長い命令 2 を並べて進める。同じ接続の同じ命令は 16 件まで待つ | `Server busy` |

`waitMs` の決め方は次のとおり。どれも宣言で、計った値ではない。

- データベースだけで終わる口は 1000。
- ほかのサービスを **1 回だけ** 読む口は 10000。相手が遅いときに、相手より先に諦めないためである。相手を待つ期限は 8 秒までにする。
- 何度も読む、書き戻す、LLM や GitHub や委託を待つ口は、`チェーン` にする。

### 版と互換

- どの API も版は 1。アドレスに版を入れない。
- 互換の変更は、応答の項目を足すことと、任意の要求の項目を足すこと。受け取る側は、知らない項目を無視する。
- 項目を消す、意味や型を変える、必須を増やす、`error` の文を変える変更は、版を上げる。使う相手が全部移るまで、前の形を残す。
- `/api/tasks`、`/api/pm`、`/api/settings`、`/api/example`、`/api/admin/db` の下の、知らないアドレスは 404 になる。

## 一覧

### [死活と案内の API](./health.md) (7)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`health.live`](./health.md#healthlive) | `GET /api/health/live` | 単発 | 1000 / - | なし | `Excubitor`、`Concordia` |
| [`health.ready`](./health.md#healthready) | `GET /api/ready`<br>`GET /api/health` | 単発 | 1000 / - | なし | `cli` |
| [`service.info`](./health.md#serviceinfo) | `GET /` | 単発 | 1000 / - | なし | `cli` |
| [`service.corpus-manifest`](./health.md#servicecorpus-manifest) | `GET /.well-known/corpus-service.json` | 単発 | 1000 / - | なし | `Corpus` |
| [`setup.status`](./health.md#setupstatus) | `GET /api/setup/status` | 単発 | 1000 / - | なし | `browser` |
| [`setup.gone`](./health.md#setupgone) | `(GET・POST・PUT・PATCH・DELETE) /api/setup/{rest}` | 単発 | 1000 / - | なし | なし (廃止) |
| [`timetable.read`](./health.md#timetableread) | `GET /api/timetable` | 単発 | 1000 / - | なし | なし (見つからない) |

### [ログインと利用者の API](./access.md) (16)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`auth.login-url`](./access.md#authlogin-url) | `GET /api/auth/login-url` | 単発 | 1000 / - | なし | `browser` |
| [`auth.exchange`](./access.md#authexchange) | `POST /api/auth/exchange` | 単発 | 10000 / - | あり | `browser` |
| [`auth.logout`](./access.md#authlogout) | `POST /api/auth/logout` | 単発 | 1000 / - | あり | `browser` |
| [`auth.ws-token`](./access.md#authws-token) | `GET /api/auth/ws-token` | 単発 | 1000 / - | なし | `browser` |
| [`auth.me`](./access.md#authme) | `GET /api/auth/me` | 単発 | 10000 / - | あり | `browser`、`Concordia` |
| [`auth.user.list`](./access.md#authuserlist) | `GET /api/auth/users/list` | 単発 | 10000 / - | なし | `browser` |
| [`auth.user.list-all`](./access.md#authuserlist-all) | `GET /api/auth/users` | 単発 | 10000 / - | なし | なし (見つからない) |
| [`auth.user.role-gone`](./access.md#authuserrole-gone) | `PUT /api/auth/users/{id}/role` | 単発 | 1000 / - | なし | `browser` |
| [`login.start`](./access.md#loginstart) | `GET /login/start` | 単発 | 1000 / - | あり | `browser` |
| [`login.callback`](./access.md#logincallback) | `GET /login/callback` | 単発 | 10000 / - | あり | `browser` |
| [`profile.read`](./access.md#profileread) | `GET /api/profile/me` | 単発 | 10000 / - | なし | `browser` |
| [`profile.update`](./access.md#profileupdate) | `PUT /api/profile/me` | 単発 | 10000 / - | あり | `browser` |
| [`profile.user.read`](./access.md#profileuserread) | `GET /api/profile/users/{id}` | 単発 | 1000 / - | なし | `browser` |
| [`profile.role.list`](./access.md#profilerolelist) | `GET /api/profile/me/roles` | 単発 | 1000 / - | なし | `browser` |
| [`profile.role.replace`](./access.md#profilerolereplace) | `PUT /api/profile/me/roles/{groupId}` | 単発 | 1000 / - | あり | `browser` |
| [`profile.group.roles`](./access.md#profilegrouproles) | `GET /api/profile/groups/{groupId}/roles` | 単発 | 1000 / - | なし | `browser` |

### [設定と管理の API](./platform.md) (22)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`settings.read`](./platform.md#settingsread) | `GET /api/settings` | 単発 | 1000 / - | なし | `browser` |
| [`settings.update`](./platform.md#settingsupdate) | `PUT /api/settings` | 単発 | 1000 / - | あり | `browser` |
| [`settings.export`](./platform.md#settingsexport) | `GET /api/settings/export` | 単発 | 10000 / - | なし | `browser` |
| [`admin.activity.list`](./platform.md#adminactivitylist) | `GET /api/admin/activity-logs` | 単発 | 1000 / - | なし | `browser` |
| [`admin.db.table.list`](./platform.md#admindbtablelist) | `GET /api/admin/db/tables` | 単発 | 1000 / - | なし | `browser` |
| [`admin.db.table.read`](./platform.md#admindbtableread) | `GET /api/admin/db/tables/{tableName}` | 単発 | 1000 / - | なし | `browser` |
| [`admin.module.list`](./platform.md#adminmodulelist) | `GET /api/admin/modules` | 単発 | 10000 / - | あり | `browser` |
| [`admin.module.manifests`](./platform.md#adminmodulemanifests) | `GET /api/admin/modules/manifests` | 単発 | 1000 / - | なし | `browser` |
| [`admin.module.enable`](./platform.md#adminmoduleenable) | `POST /api/admin/modules/{id}/enable` | 単発 | 10000 / - | あり | `browser` |
| [`admin.module.disable`](./platform.md#adminmoduledisable) | `POST /api/admin/modules/{id}/disable` | 単発 | 10000 / - | あり | `browser` |
| [`admin.module.uninstall`](./platform.md#adminmoduleuninstall) | `POST /api/admin/modules/{id}/uninstall` | 単発 | 10000 / - | あり | `browser` |
| [`secret.status`](./platform.md#secretstatus) | `GET /api/secrets/status` | 単発 | 1000 / - | なし | `browser` |
| [`secret.key.list`](./platform.md#secretkeylist) | `GET /api/secrets/keys` | 単発 | 1000 / - | なし | `browser` |
| [`secret.value.masked`](./platform.md#secretvaluemasked) | `GET /api/secrets/value/{key}` | 単発 | 1000 / - | なし | `browser` |
| [`secret.refresh`](./platform.md#secretrefresh) | `POST /api/secrets/refresh` | 単発 | 10000 / - | あり | `browser` |
| [`secret.write-gone`](./platform.md#secretwrite-gone) | `PUT /api/secrets/{key}`<br>`DELETE /api/secrets/{key}` | 単発 | 1000 / - | なし | `browser` |
| [`user-pref.list`](./platform.md#user-preflist) | `GET /api/user-prefs` | 単発 | 1000 / - | なし | `browser` |
| [`user-pref.read`](./platform.md#user-prefread) | `GET /api/user-prefs/{key}` | 単発 | 1000 / - | なし | `browser` |
| [`user-pref.save`](./platform.md#user-prefsave) | `PUT /api/user-prefs` | 単発 | 1000 / - | あり | `browser` |
| [`user-pref.delete`](./platform.md#user-prefdelete) | `DELETE /api/user-prefs/{key}` | 単発 | 1000 / - | あり | `browser` |
| [`example.hello`](./platform.md#examplehello) | `GET /api/example/hello` | 単発 | 1000 / - | なし | `cli` |
| [`example.hello-me`](./platform.md#examplehello-me) | `GET /api/example/hello/me` | 単発 | 10000 / - | なし | `cli` |

### [グループの API](./groups.md) (15)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`group.list-mine`](./groups.md#grouplist-mine) | `GET /api/groups/my` | 単発 | 1000 / - | なし | `browser` |
| [`group.invitable-user.list`](./groups.md#groupinvitable-userlist) | `GET /api/groups/users/search` | 単発 | 1000 / - | なし | `browser` |
| [`group.read`](./groups.md#groupread) | `GET /api/groups/{id}` | 単発 | 1000 / - | なし | `browser` |
| [`group.create`](./groups.md#groupcreate) | `POST /api/groups` | 単発 | 1000 / - | あり | `browser` |
| [`group.join`](./groups.md#groupjoin) | `POST /api/groups/{id}/join` | 単発 | 1000 / - | あり | `browser` |
| [`group.leave`](./groups.md#groupleave) | `POST /api/groups/{id}/leave` | 単発 | 1000 / - | あり | `browser` |
| [`group.invite`](./groups.md#groupinvite) | `POST /api/groups/{id}/invite` | 単発 | 1000 / - | あり | `browser` |
| [`group.member.role`](./groups.md#groupmemberrole) | `PUT /api/groups/{id}/members/{memberId}/role` | 単発 | 1000 / - | あり | `browser` |
| [`group.module.read`](./groups.md#groupmoduleread) | `GET /api/groups/{id}/modules` | 単発 | 1000 / - | なし | `browser` |
| [`group.module.update`](./groups.md#groupmoduleupdate) | `PUT /api/groups/{id}/modules` | 単発 | 1000 / - | なし | `browser` |
| [`group.event.list`](./groups.md#groupeventlist) | `GET /api/groups/{id}/events` | 単発 | 1000 / - | なし | `browser` |
| [`group.event.create`](./groups.md#groupeventcreate) | `POST /api/groups/{id}/events` | 単発 | 1000 / - | あり | `browser` |
| [`group.event.update`](./groups.md#groupeventupdate) | `PUT /api/groups/{id}/events/{eventId}` | 単発 | 1000 / - | あり | `browser` |
| [`group.event.delete`](./groups.md#groupeventdelete) | `DELETE /api/groups/{id}/events/{eventId}` | 単発 | 1000 / - | あり | `browser` |
| [`group.schedule.create`](./groups.md#groupschedulecreate) | `POST /api/groups/{id}/schedules` | 単発 | 1000 / - | あり | `browser` |

### [通知の API](./notifications.md) (19)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`notification.preference.read`](./notifications.md#notificationpreferenceread) | `GET /api/m5/notifications/preferences`<br>`GET /api/webhooks/notifications/preferences` | 単発 | 1000 / - | なし | `browser` |
| [`notification.preference.save`](./notifications.md#notificationpreferencesave) | `PUT /api/m5/notifications/preferences`<br>`PUT /api/webhooks/notifications/preferences` | 単発 | 1000 / - | あり | `browser` |
| [`notification.history.list`](./notifications.md#notificationhistorylist) | `GET /api/m5/notifications/history`<br>`GET /api/webhooks/notifications/history` | 単発 | 1000 / - | なし | `browser` |
| [`notification.read-mark`](./notifications.md#notificationread-mark) | `POST /api/m5/notifications/{id}/read`<br>`POST /api/webhooks/notifications/{id}/read` | 単発 | 1000 / - | あり | `browser` |
| [`notification.delete`](./notifications.md#notificationdelete) | `DELETE /api/m5/notifications/{id}`<br>`DELETE /api/webhooks/notifications/{id}` | 単発 | 1000 / - | あり | `browser` |
| [`notification.template.list`](./notifications.md#notificationtemplatelist) | `GET /api/m5/templates`<br>`GET /api/webhooks/templates` | 単発 | 1000 / - | なし | `browser` |
| [`notification.template.read`](./notifications.md#notificationtemplateread) | `GET /api/m5/templates/{id}`<br>`GET /api/webhooks/templates/{id}` | 単発 | 1000 / - | なし | `browser` |
| [`notification.template.create`](./notifications.md#notificationtemplatecreate) | `POST /api/m5/templates`<br>`POST /api/webhooks/templates` | 単発 | 1000 / - | あり | `browser` |
| [`notification.template.update`](./notifications.md#notificationtemplateupdate) | `PUT /api/m5/templates/{id}`<br>`PUT /api/webhooks/templates/{id}` | 単発 | 1000 / - | あり | `browser` |
| [`notification.template.delete`](./notifications.md#notificationtemplatedelete) | `DELETE /api/m5/templates/{id}`<br>`DELETE /api/webhooks/templates/{id}` | 単発 | 1000 / - | あり | `browser` |
| [`notification.template.preview`](./notifications.md#notificationtemplatepreview) | `POST /api/m5/templates/preview`<br>`POST /api/webhooks/templates/preview` | 単発 | 1000 / - | なし | `browser` |
| [`notification.test-send-gone`](./notifications.md#notificationtest-send-gone) | `POST /api/m5/test-send`<br>`POST /api/webhooks/test-send` | 単発 | 1000 / - | なし | なし (廃止) |
| [`webhook.create`](./notifications.md#webhookcreate) | `POST /api/m5/webhooks`<br>`POST /api/webhooks/webhooks` | 単発 | 1000 / - | あり | `browser` |
| [`webhook.list`](./notifications.md#webhooklist) | `GET /api/m5/webhooks`<br>`GET /api/webhooks/webhooks` | 単発 | 1000 / - | なし | `browser` |
| [`webhook.update`](./notifications.md#webhookupdate) | `PUT /api/m5/webhooks/{id}`<br>`PUT /api/webhooks/webhooks/{id}` | 単発 | 1000 / - | あり | `browser` |
| [`webhook.delete`](./notifications.md#webhookdelete) | `DELETE /api/m5/webhooks/{id}`<br>`DELETE /api/webhooks/webhooks/{id}` | 単発 | 1000 / - | あり | `browser` |
| [`webhook.test-gone`](./notifications.md#webhooktest-gone) | `POST /api/m5/webhooks/{id}/test`<br>`POST /api/webhooks/webhooks/{id}/test` | 単発 | 1000 / - | なし | `browser` |
| [`webhook.secret.rotate`](./notifications.md#webhooksecretrotate) | `POST /api/m5/webhooks/{id}/rotate-secret`<br>`POST /api/webhooks/webhooks/{id}/rotate-secret` | 単発 | 1000 / - | あり | `browser` |
| [`webhook.log.list`](./notifications.md#webhookloglist) | `GET /api/m5/webhooks/{id}/logs`<br>`GET /api/webhooks/webhooks/{id}/logs` | 単発 | 1000 / - | なし | `browser` |

### [外部連携の API](./external.md) (27)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`external.client.list`](./external.md#externalclientlist) | `GET /api/external/clients` | 単発 | 1000 / - | なし | `browser` |
| [`external.client.create`](./external.md#externalclientcreate) | `POST /api/external/clients` | 単発 | 1000 / - | あり | `browser` |
| [`external.client.regenerate`](./external.md#externalclientregenerate) | `POST /api/external/clients/{id}/regenerate` | 単発 | 1000 / - | あり | `browser` |
| [`external.client.update`](./external.md#externalclientupdate) | `PUT /api/external/clients/{id}` | 単発 | 1000 / - | あり | `browser` |
| [`external.client.delete`](./external.md#externalclientdelete) | `DELETE /api/external/clients/{id}` | 単発 | 1000 / - | あり | `browser` |
| [`external.docs`](./external.md#externaldocs) | `GET /api/external/docs` | 単発 | 1000 / - | なし | `browser` |
| [`external.calendar.event.list`](./external.md#externalcalendareventlist) | `GET /api/external/calendar/events` | 単発 | 1000 / - | なし | なし (見つからない) |
| [`external.calendar.event.read`](./external.md#externalcalendareventread) | `GET /api/external/calendar/events/{id}` | 単発 | 1000 / - | なし | なし (見つからない) |
| [`external.calendar.event.create`](./external.md#externalcalendareventcreate) | `POST /api/external/calendar/events` | 単発 | 1000 / - | あり | なし (見つからない) |
| [`external.calendar.event.update`](./external.md#externalcalendareventupdate) | `PUT /api/external/calendar/events/{id}` | 単発 | 1000 / - | あり | なし (見つからない) |
| [`external.calendar.event.delete`](./external.md#externalcalendareventdelete) | `DELETE /api/external/calendar/events/{id}` | 単発 | 1000 / - | あり | なし (見つからない) |
| [`external.schedule.plan.list`](./external.md#externalscheduleplanlist) | `GET /api/external/schedules/plans` | 単発 | 1000 / - | なし | なし (見つからない) |
| [`external.schedule.plan.create`](./external.md#externalscheduleplancreate) | `POST /api/external/schedules/plans` | 単発 | 1000 / - | あり | なし (見つからない) |
| [`external.schedule.plan.delete`](./external.md#externalscheduleplandelete) | `DELETE /api/external/schedules/plans/{id}` | 単発 | 1000 / - | あり | なし (見つからない) |
| [`external.schedule.myplan.list`](./external.md#externalschedulemyplanlist) | `GET /api/external/schedules/myplans` | 単発 | 1000 / - | なし | なし (見つからない) |
| [`external.schedule.myplan.create`](./external.md#externalschedulemyplancreate) | `POST /api/external/schedules/myplans` | 単発 | 1000 / - | あり | なし (見つからない) |
| [`external.schedule.myplan.delete`](./external.md#externalschedulemyplandelete) | `DELETE /api/external/schedules/myplans/{id}` | 単発 | 1000 / - | あり | なし (見つからない) |
| [`external.reminder.list`](./external.md#externalreminderlist) | `GET /api/external/reminders/reminders` | 単発 | 1000 / - | なし | なし (見つからない) |
| [`external.reminder.preference.read`](./external.md#externalreminderpreferenceread) | `GET /api/external/reminders/preferences` | 単発 | 1000 / - | なし | なし (見つからない) |
| [`external.reminder.preference.save`](./external.md#externalreminderpreferencesave) | `PUT /api/external/reminders/preferences` | 単発 | 1000 / - | あり | なし (見つからない) |
| [`external.reminder.notification.list`](./external.md#externalremindernotificationlist) | `GET /api/external/reminders/notifications` | 単発 | 1000 / - | なし | なし (見つからない) |
| [`external.reminder.notification.read-mark`](./external.md#externalremindernotificationread-mark) | `POST /api/external/reminders/notifications/{id}/read` | 単発 | 1000 / - | あり | なし (見つからない) |
| [`external.reminder.webhook.list`](./external.md#externalreminderwebhooklist) | `GET /api/external/reminders/webhooks` | 単発 | 1000 / - | なし | なし (見つからない) |
| [`external.task.list`](./external.md#externaltasklist) | `GET /api/external/tasks` | 単発 | 1000 / - | なし | なし (見つからない) |
| [`external.task.read`](./external.md#externaltaskread) | `GET /api/external/tasks/{id}` | 単発 | 1000 / - | なし | なし (見つからない) |
| [`external.task.create`](./external.md#externaltaskcreate) | `POST /api/external/tasks` | 単発 | 1000 / - | あり | なし (見つからない) |
| [`external.task.update`](./external.md#externaltaskupdate) | `PUT /api/external/tasks/{id}` | 単発 | 1000 / - | あり | なし (見つからない) |

### [タスクの API](./tasks.md) (22)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`task.list`](./tasks.md#tasklist) | `GET /api/tasks` | 単発 | 1000 / - | なし | `browser`、`Concordia`、`Memoria` |
| [`task.read`](./tasks.md#taskread) | `GET /api/tasks/{id}` | 単発 | 1000 / - | なし | `browser`、`Concordia`、`Memoria` |
| [`task.create`](./tasks.md#taskcreate) | `POST /api/tasks` | 単発 | 1000 / - | あり | `browser`、`Concordia`、`Memoria` |
| [`task.update`](./tasks.md#taskupdate) | `PUT /api/tasks/{id}`<br>`PATCH /api/tasks/{id}` | 単発 | 1000 / - | あり | `browser`、`Concordia`、`Memoria` |
| [`task.delete`](./tasks.md#taskdelete) | `DELETE /api/tasks/{id}` | 単発 | 1000 / - | あり | `browser`、`Memoria` |
| [`task.lane.change`](./tasks.md#tasklanechange) | `PATCH /api/tasks/{id}/lane` | 単発 | 1000 / - | あり | `browser` |
| [`task.category.list`](./tasks.md#taskcategorylist) | `GET /api/tasks/categories` | 単発 | 1000 / - | なし | `browser`、`Concordia`、`Memoria` |
| [`task.category.register`](./tasks.md#taskcategoryregister) | `POST /api/tasks/categories` | 単発 | 1000 / - | あり | `browser`、`Memoria` |
| [`task.category.unregister`](./tasks.md#taskcategoryunregister) | `DELETE /api/tasks/categories/{name}` | 単発 | 1000 / - | あり | `browser`、`Memoria` |
| [`task.plugin.list`](./tasks.md#taskpluginlist) | `GET /api/tasks/plugins` | 単発 | 1000 / - | なし | `browser` |
| [`task.notification.list`](./tasks.md#tasknotificationlist) | `GET /api/tasks/notifications` | 単発 | 1000 / - | なし | なし (見つからない) |
| [`link.list`](./tasks.md#linklist) | `GET /api/links/{type}/{id}` | 単発 | 1000 / - | なし | なし (見つからない) |
| [`link.create`](./tasks.md#linkcreate) | `POST /api/links` | 単発 | 1000 / - | あり | なし (見つからない) |
| [`link.delete`](./tasks.md#linkdelete) | `DELETE /api/links/{id}` | 単発 | 1000 / - | あり | なし (見つからない) |
| [`comment.list`](./tasks.md#commentlist) | `GET /api/comments/{type}/{id}` | 単発 | 1000 / - | なし | なし (見つからない) |
| [`comment.create`](./tasks.md#commentcreate) | `POST /api/comments` | 単発 | 1000 / - | あり | なし (見つからない) |
| [`comment.update`](./tasks.md#commentupdate) | `PATCH /api/comments/{id}` | 単発 | 1000 / - | あり | なし (見つからない) |
| [`comment.delete`](./tasks.md#commentdelete) | `DELETE /api/comments/{id}` | 単発 | 1000 / - | あり | なし (見つからない) |
| [`custom-field.definition.list`](./tasks.md#custom-fielddefinitionlist) | `GET /api/custom-fields/definitions` | 単発 | 1000 / - | なし | なし (見つからない) |
| [`custom-field.value.list`](./tasks.md#custom-fieldvaluelist) | `GET /api/custom-fields/{type}/{id}` | 単発 | 1000 / - | なし | なし (見つからない) |
| [`custom-field.value.put`](./tasks.md#custom-fieldvalueput) | `PUT /api/custom-fields/{moduleId}/{fieldId}/{type}/{id}` | 単発 | 1000 / - | あり | なし (見つからない) |
| [`custom-field.value.delete`](./tasks.md#custom-fieldvaluedelete) | `DELETE /api/custom-fields/{moduleId}/{fieldId}/{type}/{id}` | 単発 | 1000 / - | あり | なし (見つからない) |

### [チームとプロジェクトの API](./teams.md) (12)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`team.list`](./teams.md#teamlist) | `GET /api/teams` | 単発 | 1000 / - | なし | `browser`、`Concordia` |
| [`team.membership.list`](./teams.md#teammembershiplist) | `GET /api/teams/memberships/{userId}` | 単発 | 1000 / - | なし | `browser` |
| [`team.member.list`](./teams.md#teammemberlist) | `GET /api/teams/{teamId}/members` | 単発 | 1000 / - | なし | `browser` |
| [`team.member.put`](./teams.md#teammemberput) | `PUT /api/teams/{teamId}/members/{userId}` | 単発 | 1000 / - | あり | `browser` |
| [`team.member.remove`](./teams.md#teammemberremove) | `DELETE /api/teams/{teamId}/members/{userId}` | 単発 | 1000 / - | あり | `browser` |
| [`team.ai-member.add`](./teams.md#teamai-memberadd) | `PUT /api/teams/{teamId}/ai-members/{identifier}` | 単発 | 10000 / - | あり | `browser` |
| [`team.ai-member.remove`](./teams.md#teamai-memberremove) | `DELETE /api/teams/{teamId}/ai-members/{callName}` | 単発 | 1000 / - | あり | `browser` |
| [`team.settings.read`](./teams.md#teamsettingsread) | `GET /api/teams/{teamId}/settings` | 単発 | 1000 / - | なし | `browser` |
| [`team.settings.update`](./teams.md#teamsettingsupdate) | `PATCH /api/teams/{teamId}/settings` | 単発 | 1000 / - | あり | `browser` |
| [`team.project.list`](./teams.md#teamprojectlist) | `GET /api/teams/{teamId}/projects` | 単発 | 1000 / - | なし | `browser` |
| [`project.list`](./teams.md#projectlist) | `GET /api/projects/cc` | 単発 | 1000 / - | なし | `browser`、`Concordia` |
| [`project.sprint.summary`](./teams.md#projectsprintsummary) | `GET /api/projects/cc/{code}/sprints` | 単発 | 1000 / - | なし | `Concordia` |

### [計画の API](./planning.md) (21)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`planning.read`](./planning.md#planningread) | `GET /api/teams/{teamId}/planning` | 単発 | 1000 / - | なし | `browser` |
| [`planning.critical-path`](./planning.md#planningcritical-path) | `GET /api/teams/{teamId}/critical-path` | 単発 | 1000 / - | なし | `browser`、`Concordia` |
| [`planning.group.create`](./planning.md#planninggroupcreate) | `POST /api/teams/{teamId}/planning/groups` | 単発 | 1000 / - | あり | `browser` |
| [`planning.group.delete`](./planning.md#planninggroupdelete) | `DELETE /api/teams/{teamId}/planning/groups/{id}` | 単発 | 1000 / - | あり | `browser` |
| [`planning.order`](./planning.md#planningorder) | `PUT /api/teams/{teamId}/planning/order` | 単発 | 1000 / - | あり | `browser` |
| [`planning.sprint.create`](./planning.md#planningsprintcreate) | `POST /api/teams/{teamId}/planning/sprints` | 単発 | 1000 / - | あり | `browser` |
| [`planning.sprint.change`](./planning.md#planningsprintchange) | `PATCH /api/teams/{teamId}/planning/sprints/{id}` | 単発 | 1000 / - | あり | `browser` |
| [`planning.sprint.history`](./planning.md#planningsprinthistory) | `GET /api/teams/{teamId}/planning/sprints/{id}/history` | 単発 | 1000 / - | なし | `browser` |
| [`planning.sprint.transfer`](./planning.md#planningsprinttransfer) | `POST /api/teams/planning/sprint-transfers` | 単発 | 10000 / - | あり | なし (見つからない) |
| [`planning.scrum-master.read`](./planning.md#planningscrum-masterread) | `GET /api/teams/{teamId}/planning/scrum-master` | 単発 | 1000 / - | なし | `browser` |
| [`planning.scrum-master.assign`](./planning.md#planningscrum-masterassign) | `PUT /api/teams/{teamId}/planning/scrum-master` | 単発 | 1000 / - | あり | `browser` |
| [`planning.scrum-master.remove`](./planning.md#planningscrum-masterremove) | `DELETE /api/teams/{teamId}/planning/scrum-master` | 単発 | 1000 / - | あり | `browser` |
| [`planning.phase.read`](./planning.md#planningphaseread) | `GET /api/teams/{teamId}/planning/sprints/{id}/phase` | 単発 | 1000 / - | なし | `browser`、API クライアント (scope `scrum-master`) |
| [`planning.phase.context`](./planning.md#planningphasecontext) | `PUT /api/teams/{teamId}/planning/sprints/{id}/phase/context` | 単発 | 1000 / - | あり | `browser`、API クライアント (scope `scrum-master`) |
| [`planning.phase.decide`](./planning.md#planningphasedecide) | `POST /api/teams/{teamId}/planning/sprints/{id}/phase/decisions` | 単発 | 10000 / - | あり | `browser`、API クライアント (scope `scrum-master`) |
| [`planning.autonomous.read`](./planning.md#planningautonomousread) | `GET /api/teams/{teamId}/planning/autonomous-sprint` | 単発 | 1000 / - | なし | `browser` |
| [`planning.autonomous.enroll`](./planning.md#planningautonomousenroll) | `POST /api/teams/{teamId}/planning/autonomous-sprint` | 単発 | 1000 / - | あり | `browser` |
| [`planning.autonomous.manage`](./planning.md#planningautonomousmanage) | `POST /api/teams/{teamId}/planning/autonomous-sprint/{sprintId}/pause`<br>`POST /api/teams/{teamId}/planning/autonomous-sprint/{sprintId}/reconcile`<br>`POST /api/teams/{teamId}/planning/autonomous-sprint/{sprintId}/release` | 単発 | 1000 / - | あり | `browser` |
| [`planning.dots.read`](./planning.md#planningdotsread) | `GET /api/teams/{teamId}/planning/autonomous-sprint/dots` | 単発 | 1000 / - | なし | `dots` |
| [`planning.dots.control`](./planning.md#planningdotscontrol) | `POST /api/teams/{teamId}/planning/autonomous-sprint/dots/control` | 単発 | 1000 / - | あり | `dots` |
| [`planning.dots.claim`](./planning.md#planningdotsclaim) | `POST /api/teams/{teamId}/planning/autonomous-sprint/dots/claims` | 単発 | 10000 / - | あり | `dots` |

### [外部のタスク管理との連携 API](./pm.md) (26)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`pm.project.list`](./pm.md#pmprojectlist) | `GET /api/pm/projects` | 単発 | 1000 / - | なし | `browser`、`Concordia` |
| [`pm.project.create`](./pm.md#pmprojectcreate) | `POST /api/pm/projects` | 単発 | 1000 / - | あり | `browser` |
| [`pm.project.read`](./pm.md#pmprojectread) | `GET /api/pm/projects/{id}` | 単発 | 1000 / - | なし | `browser` |
| [`pm.project.update`](./pm.md#pmprojectupdate) | `PUT /api/pm/projects/{id}` | 単発 | 1000 / - | あり | `browser` |
| [`pm.project.delete`](./pm.md#pmprojectdelete) | `DELETE /api/pm/projects/{id}` | 単発 | 1000 / - | あり | `browser` |
| [`pm.task.list`](./pm.md#pmtasklist) | `GET /api/pm/projects/{id}/tasks` | 単発 | 1000 / - | なし | `browser` |
| [`pm.conflict.list`](./pm.md#pmconflictlist) | `GET /api/pm/projects/{id}/conflicts` | 単発 | 1000 / - | なし | `browser` |
| [`pm.conflict.resolve`](./pm.md#pmconflictresolve) | `POST /api/pm/conflicts/{id}/resolve` | 単発 | 1000 / - | あり | `browser` |
| [`pm.conflict.auto-merge`](./pm.md#pmconflictauto-merge) | `POST /api/pm/conflicts/{conflictId}/auto-merge` | チェーン (運び方は未確定) | 1000 / 90000 | あり | `browser` |
| [`pm.reminder.read`](./pm.md#pmreminderread) | `GET /api/pm/projects/{id}/reminders` | 単発 | 1000 / - | なし | `browser` |
| [`pm.reminder.update`](./pm.md#pmreminderupdate) | `PUT /api/pm/projects/{id}/reminders` | 単発 | 1000 / - | あり | `browser` |
| [`pm.reminder.preview`](./pm.md#pmreminderpreview) | `POST /api/pm/projects/{id}/reminders/test` | 単発 | 1000 / - | なし | `browser` |
| [`pm.analytics.critical-path`](./pm.md#pmanalyticscritical-path) | `GET /api/pm/projects/{id}/analytics/critical-path` | 単発 | 1000 / - | なし | `browser`、`Concordia` |
| [`pm.analytics.decomposition`](./pm.md#pmanalyticsdecomposition) | `GET /api/pm/projects/{id}/analytics/decomposition` | 単発 | 1000 / - | なし | `browser` |
| [`pm.analytics.progress`](./pm.md#pmanalyticsprogress) | `GET /api/pm/projects/{id}/analytics/progress` | 単発 | 1000 / - | なし | `browser` |
| [`pm.analytics.gompertz`](./pm.md#pmanalyticsgompertz) | `GET /api/pm/projects/{id}/analytics/gompertz` | 単発 | 1000 / - | なし | `browser` |
| [`pm.analytics.report`](./pm.md#pmanalyticsreport) | `GET /api/pm/projects/{id}/analytics/report` | 単発 | 1000 / - | なし | `browser` |
| [`pm.task.read`](./pm.md#pmtaskread) | `GET /api/pm/tasks/{id}` | 単発 | 1000 / - | なし | `browser` |
| [`pm.task.update`](./pm.md#pmtaskupdate) | `PUT /api/pm/tasks/{taskId}` | 単発 | 1000 / - | あり | `browser` |
| [`pm.task.history`](./pm.md#pmtaskhistory) | `GET /api/pm/tasks/{id}/history` | 単発 | 1000 / - | なし | `browser` |
| [`pm.task.validation.read`](./pm.md#pmtaskvalidationread) | `GET /api/pm/tasks/{id}/validation` | 単発 | 1000 / - | なし | `browser` |
| [`pm.task.validate`](./pm.md#pmtaskvalidate) | `POST /api/pm/tasks/{id}/validate` | 単発 | 1000 / - | あり | `browser` |
| [`pm.task.related-commits`](./pm.md#pmtaskrelated-commits) | `GET /api/pm/tasks/{taskId}/related-commits` | チェーン (運び方は未確定) | 1000 / 120000 | なし | `browser` |
| [`pm.task.test-coverage`](./pm.md#pmtasktest-coverage) | `GET /api/pm/tasks/{taskId}/test-coverage` | チェーン (運び方は未確定) | 1000 / 120000 | なし | `browser` |
| [`pm.project.sync`](./pm.md#pmprojectsync) | `POST /api/pm/projects/{id}/sync`<br>`/ws pm.sync` | チェーン (運び方は未確定) | 1000 / 900000 | あり | `browser` |
| [`pm.project.sync-status`](./pm.md#pmprojectsync-status) | `GET /api/pm/projects/{id}/sync/status` | 単発 | 1000 / - | なし | `browser` |

### [Praeforma との連携 API](./praeforma.md) (11)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`praeforma.project.list`](./praeforma.md#praeformaprojectlist) | `GET /api/teams/{teamId}/planning/praeforma/projects` | チェーン (運び方は未確定) | 1000 / 130000 | なし | `browser` |
| [`praeforma.spec.list`](./praeforma.md#praeformaspeclist) | `GET /api/teams/{teamId}/planning/praeforma/projects/{pid}/specs` | チェーン (運び方は未確定) | 1000 / 130000 | なし | `browser` |
| [`praeforma.spec.read`](./praeforma.md#praeformaspecread) | `GET /api/teams/{teamId}/planning/praeforma/projects/{pid}/specs/{sid}` | 単発 | 10000 / - | なし | `browser` |
| [`praeforma.spec.import`](./praeforma.md#praeformaspecimport) | `POST /api/teams/{teamId}/planning/praeforma/projects/{pid}/specs/{sid}/backlog` | 単発 | 10000 / - | あり | `browser` |
| [`praeforma.implementation.list`](./praeforma.md#praeformaimplementationlist) | `GET /api/teams/{teamId}/planning/praeforma/projects/{pid}/implementation` | 単発 | 10000 / - | なし | `browser` |
| [`praeforma.implementation.list-for-service`](./praeforma.md#praeformaimplementationlist-for-service) | `GET /api/teams/{teamId}/planning/praeforma/projects/{pid}/implementation/service` | 単発 | 10000 / - | なし | `Praeforma` |
| [`praeforma.implementation.change`](./praeforma.md#praeformaimplementationchange) | `POST /api/teams/{teamId}/planning/praeforma/projects/{pid}/implementation/{kind}/{id}` | 単発 | 10000 / - | あり | `browser` |
| [`praeforma.revision-task.list`](./praeforma.md#praeformarevision-tasklist) | `GET /api/teams/{teamId}/planning/praeforma/projects/{pid}/revision-tasks` | 単発 | 10000 / - | なし | `browser` |
| [`praeforma.revision-task.read`](./praeforma.md#praeformarevision-taskread) | `GET /api/teams/{teamId}/planning/praeforma/projects/{pid}/revision-tasks/{tid}` | 単発 | 10000 / - | なし | `browser` |
| [`praeforma.revision-task.image`](./praeforma.md#praeformarevision-taskimage) | `GET /api/teams/{teamId}/planning/praeforma/projects/{pid}/revision-tasks/{tid}/images/{shotId}` | 単発 | 10000 / - | なし | `browser` |
| [`praeforma.revision-task.register`](./praeforma.md#praeformarevision-taskregister) | `POST /api/teams/{teamId}/planning/praeforma/projects/{pid}/revision-tasks/{tid}/backlog` | チェーン (運び方は未確定) | 1000 / 35000 | あり | `browser` |

### [支援計画と委託の API](./terpsichore.md) (9)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`guidance.plan.read`](./terpsichore.md#guidanceplanread) | `GET /api/teams/{teamId}/planning/terpsichore/plan` | 単発 | 1000 / - | なし | `browser` |
| [`guidance.plan.save`](./terpsichore.md#guidanceplansave) | `PUT /api/teams/{teamId}/planning/terpsichore/plan` | 単発 | 1000 / - | あり | `browser` |
| [`guidance.assess`](./terpsichore.md#guidanceassess) | `POST /api/teams/{teamId}/planning/terpsichore/assess` | 単発 | 1000 / - | なし | `browser` |
| [`guidance.advice`](./terpsichore.md#guidanceadvice) | `POST /api/teams/{teamId}/planning/terpsichore/advice` | チェーン (運び方は未確定) | 1000 / 40000 | なし | `browser` |
| [`execution.template.list`](./terpsichore.md#executiontemplatelist) | `GET /api/teams/{teamId}/planning/terpsichore/execution/templates` | 単発 | 10000 / - | なし | `browser` |
| [`execution.preview`](./terpsichore.md#executionpreview) | `GET /api/teams/{teamId}/planning/terpsichore/execution/preview` | 単発 | 1000 / - | なし | `browser` |
| [`execution.manifest`](./terpsichore.md#executionmanifest) | `GET /api/teams/{teamId}/planning/terpsichore/execution/{id}/manifest` | 単発 | 1000 / - | なし | Concordia の委託先のセッション |
| [`execution.start`](./terpsichore.md#executionstart) | `POST /api/teams/{teamId}/planning/terpsichore/execution` | チェーン (運び方は未確定) | 1000 / 14460000 | あり | `browser` |
| [`execution.read`](./terpsichore.md#executionread) | `GET /api/teams/{teamId}/planning/terpsichore/execution` | 単発 | 1000 / - | あり | `browser` |

### [チャットの受付の API](./chat.md) (12)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`chat.local-team.create`](./chat.md#chatlocal-teamcreate) | `POST /api/teams/chat/local-team` | 単発 | 1000 / - | あり | `browser` |
| [`chat.local-project.create`](./chat.md#chatlocal-projectcreate) | `POST /api/teams/chat/local-project` | 単発 | 1000 / - | あり | `browser` |
| [`chat.state.read`](./chat.md#chatstateread) | `GET /api/teams/{teamId}/chat/state` | 単発 | 1000 / - | なし | `browser` |
| [`chat.log.read`](./chat.md#chatlogread) | `GET /api/teams/{teamId}/chat/logs/{channel}` | 単発 | 1000 / - | なし | `browser` |
| [`chat.connection.save`](./chat.md#chatconnectionsave) | `PUT /api/teams/{teamId}/chat/connection` | チェーン (運び方は未確定) | 1000 / 80000 | あり | `browser` |
| [`chat.destination.change`](./chat.md#chatdestinationchange) | `PUT /api/teams/{teamId}/chat/destination` | チェーン (運び方は未確定) | 1000 / 80000 | あり | `browser` |
| [`chat.command.register`](./chat.md#chatcommandregister) | `POST /api/teams/{teamId}/chat/commands` | チェーン (運び方は未確定) | 1000 / 90000 | あり | `browser` |
| [`chat.discussion.set`](./chat.md#chatdiscussionset) | `PUT /api/teams/{teamId}/chat/discussion/{channel}` | 単発 | 1000 / - | あり | `browser` |
| [`chat.intake.confirm`](./chat.md#chatintakeconfirm) | `POST /api/teams/{teamId}/chat/intakes/{id}/confirm` | 単発 | 1000 / - | あり | `browser` |
| [`chat.outbox.retry`](./chat.md#chatoutboxretry) | `POST /api/teams/{teamId}/chat/outbox/{id}/retry` | 単発 | 1000 / - | あり | `browser` |
| [`chat.command.admit`](./chat.md#chatcommandadmit) | `POST /api/chat/commands/access` | 単発 | 1000 / - | なし | `Concordia` |
| [`chat.discord.interact`](./chat.md#chatdiscordinteract) | `POST /api/chat/commands/discord/{team}/interactions` | 単発 | 1000 / - | なし | `Discord` |

### [公開の API](./public.md) (1)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`public.issue.list`](./public.md#publicissuelist) | `GET /api/public/issues`<br>`HEAD /api/public/issues` | 単発 | 8000 / - | なし | `browser` |

### [WebSocket の API](./websocket.md) (20)

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`ws.connect`](./websocket.md#wsconnect) | `GET /ws (Upgrade)` | 単発 | 1000 / - | あり | `browser` |
| [`ws.group.create`](./websocket.md#wsgroupcreate) | `/ws group.create` | 単発 | 1000 / - | あり | `browser` |
| [`ws.group.join`](./websocket.md#wsgroupjoin) | `/ws group.join` | 単発 | 1000 / - | あり | `browser` |
| [`ws.group.leave`](./websocket.md#wsgroupleave) | `/ws group.leave` | 単発 | 1000 / - | あり | `browser` |
| [`ws.group.invite`](./websocket.md#wsgroupinvite) | `/ws group.invite` | 単発 | 1000 / - | あり | `browser` |
| [`ws.group.member-role`](./websocket.md#wsgroupmember-role) | `/ws group.update_member_role` | 単発 | 1000 / - | あり | `browser` |
| [`ws.group.module-update`](./websocket.md#wsgroupmodule-update) | `/ws group.update_modules` | 単発 | 1000 / - | あり | `browser` |
| [`ws.group.schedule-create`](./websocket.md#wsgroupschedule-create) | `/ws group.create_schedule` | 単発 | 1000 / - | あり | `browser` |
| [`ws.group.event-create`](./websocket.md#wsgroupevent-create) | `/ws group.create_event` | 単発 | 1000 / - | あり | `browser` |
| [`ws.group.event-update`](./websocket.md#wsgroupevent-update) | `/ws group.update_event` | 単発 | 1000 / - | あり | `browser` |
| [`ws.group.event-delete`](./websocket.md#wsgroupevent-delete) | `/ws group.delete_event` | 単発 | 1000 / - | あり | `browser` |
| [`ws.pm.project-create`](./websocket.md#wspmproject-create) | `/ws pm.create_project` | 単発 | 1000 / - | あり | `browser` |
| [`ws.pm.project-update`](./websocket.md#wspmproject-update) | `/ws pm.update_project` | 単発 | 1000 / - | あり | `browser` |
| [`ws.pm.project-delete`](./websocket.md#wspmproject-delete) | `/ws pm.delete_project` | 単発 | 1000 / - | あり | `browser` |
| [`ws.pm.task-update`](./websocket.md#wspmtask-update) | `/ws pm.update_task` | 単発 | 1000 / - | あり | `browser` |
| [`ws.pm.conflict-resolve`](./websocket.md#wspmconflict-resolve) | `/ws pm.resolve_conflict` | 単発 | 1000 / - | あり | `browser` |
| [`ws.pm.task-validate`](./websocket.md#wspmtask-validate) | `/ws pm.validate_task` | 単発 | 1000 / - | あり | `browser` |
| [`ws.admin.settings-update`](./websocket.md#wsadminsettings-update) | `/ws admin.update_settings` | 単発 | 1000 / - | あり | `browser` |
| [`ws.admin.user-role-gone`](./websocket.md#wsadminuser-role-gone) | `/ws admin.update_user_role` | 単発 | 1000 / - | なし | `browser` |
| [`ws.example.ping`](./websocket.md#wsexampleping) | `/ws example.ping` | 単発 | 1000 / - | あり | `browser` |

## 今の実装との食い違い

2026-12-25 に、main の `c08e3ff` と、そのとき手に入った相手のコードを読んで見つけた。動かして確かめたものではない。同じ番号の行は、同じ種類の食い違いである。
権限の確かめの点検は、ここに含めない。直す単位と順番も、この文書では決めない。

### 重いもの

| 番号 | 食い違い | 根拠 | 影響 |
|---|---|---|---|
| 1 | **相手が期待する形と違う。** Memoria は `task.list` に `limit` も `cursor` も `include` も渡さず、`nextCursor` を読まない | Memoria `native/server/src/tasks/actio_tasks.cpp:57`、`server/tasks/actio.ts:36` | 自分のタスクが 100 件を超えると、古いものが Memoria に出ない。本文はいつも抜ける |
| 1 | Praeforma が Actio を待つのは 15 秒、Actio の口は 20 秒。Actio はその中で Praeforma を呼び返す | Praeforma `server/src/lib/actio-implementation.ts:19`、`cpp/areas/plansupport/praeforma/implementation_routes.cpp:65` | Praeforma が諦めた後も Actio は進む。Praeforma が混むと、互いに待つ |
| 1 | Concordia が Actio を待つのは、受付の確かめで 5 秒、読み取りの初めの 1 回で 5 秒。Actio の口は 8 秒 | Concordia `src/platform/actio-chat-admission.ts:21`、`src/taskflow/actio-transport.ts:150` | Actio の答えを受け取れずに、もう一度読む |
| 1 | Concordia の委託の状態 `blocked` を、`execution.read` は `running` と見せる | `cpp/areas/plansupport/terpsichore/execution_routes.cpp:35`、Concordia `src/db/delegation-repo.ts` | 人の答えを待って止まっている委託が、動いて見える |
| 2 | **`pm.project.sync` に全体の期限が無い。** 外への要求は 1 回 30 秒までで、ページと書き戻しの回数に上限が無い。口の 120 秒は、データベースの期限にしか効かない | `cpp/areas/pm/external.cpp:13`・`:94`・`:120`、`cpp/areas/pm/routes.cpp:103` | 課題の多いリポジトリで、画面の要求が何分も終わらない。GitHub のマイルストーンは 100 件を超えると抜ける |

### 直すと良いもの

| 番号 | 食い違い | 根拠 | 影響 |
|---|---|---|---|
| 3 | 内部の文を外へ出す。`health.ready` の `db_error`、`auth.exchange` に入る Cernere の本文、`admin.db.table.read` と `group.read` の `detail`、本番でない配置の 500 の `message` | `cpp/areas/platform/info_routes.cpp:43`、`cpp/areas/access/auth_routes.cpp:33`、`cpp/areas/platform/database_viewer.cpp:17`、`cpp/areas/collab/group_routes.cpp:21`、`cpp/areas/platform/envelope.cpp:110` | 中の作りが見える。`health.ready` は、だれでも読める |
| 4 | ほかのサービスを待つ長さが `waitMs` の 10 秒を超える。Cernere 25 秒、Praeforma 20 秒、AI の担当者 18 秒、秘密 15 秒、委託の口 60 秒 | `cpp/areas/access/routes.hpp:14`、`cpp/areas/plansupport/praeforma/spec_routes.cpp:11`、`cpp/areas/team/ai_member_routes.cpp:75`、`cpp/areas/platform/secret_routes.cpp:36`、`cpp/areas/plansupport/terpsichore/execution_routes.cpp:152` | 規定時間を守れない |
| 5 | 件数に上限が無い一覧がある。通知の履歴、送り先の記録、外部のプロジェクトのタスク、外部向けのタスク | `cpp/areas/collab/notify_routes.cpp:121`・`:146`、`cpp/src/db/pm_resource_read.cpp:43`、`cpp/areas/collab/external_tasks.cpp:42` | 増えるほど遅くなり、応答が大きくなる |
| 6 | 形がそろっていない。壊れた JSON が `settings.update` だけ 500、`group.module.update` は必ず失敗、`group.invite` の文に `null`、資格の説明の既定の scope が違う、Praeforma に無い ID も 502、WebSocket の `error` から命令が分からない、`external.client.update` に null を渡すと 500 | `cpp/areas/platform/app_settings.cpp:68`、`cpp/areas/collab/group_routes.cpp:58`・`:88`、`cpp/areas/collab/external_docs.cpp:32`、`cpp/src/ws/service.cpp:270` | 相手が、直せる失敗かどうかを決められない |
| 7 | 値の確かめが足りないか、向きで違う。モジュールの有効化で `scopeId` を省いても断らない、`task.list` の `dueBefore` が読めないと条件を捨てる、外部の予定を直すときに `day` と `period` を見ない、リンクは両向きに作って片方だけ消す | `cpp/areas/platform/module_host.cpp:137`、`cpp/src/db/task_list_query.cpp:160`、`cpp/src/db/external_input.cpp:75`、`cpp/src/db/issue_links.cpp:82` | 間違えた値が、断られずに通る |
| 8 | 登録した通知の送り先へ送る処理が無い。送り先の登録、記録の一覧、秘密の作り直しだけが動く | `cpp/areas/collab/webhooks.cpp` が唯一の使う所。TypeScript の版にも送る処理は見つからない | 登録しても何も届かない |
| 9 | React の画面が、C++ に無い口を 95 種類呼ぶ (`/api/m1`、`/api/m3`、`/api/calendar`、`/api/integrations`、`/api/voting` など) | `frontend/src/lib/api.ts` | C++ の画面へ替えると無くなる。それまで、その画面は動かない |
