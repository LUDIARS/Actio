---
title: WebSocket の API
type: interface
service: actio
domain: realtime
status: implemented
updated: 2026-12-25
---

# WebSocket の API

画面が使う、一本の WebSocket の口。命令と、サービスからの知らせを運ぶ。

認証、大きさの上限、共通のエラー、書き方の決まりは [一覧](./README.md) にある。下の `error` には、共通のエラーを書かない。

## ws.connect

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、命令を送り、知らせを受ける接続を開く |
| 口 | `GET /ws (Upgrade)` |
| 版 | 1 |
| 認証と認可 | `auth.ws-token` の `token` を query で渡す。この PC の持ち主は、直接の接続と origin の一致 |
| 副作用 | 接続の控えを作る |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 短い命令は全体で 4、長い命令 (`pm.sync`) は 2。それを超えると順番待ち |
| コード | `cpp/src/ws/service.cpp:170` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `token` (query) | 文字列 | この PC の持ち主のほかは必須 | `auth.ws-token` の値 |

**応答とエラー**

開くと `{ type:"connected", session_id, user:{ id, name, role } }`。その後は次の形。

| 向き | 形 | 意味 |
|---|---|---|
| 画面 → Actio | `{ type:"module_request", module, action, payload }` | 命令。`payload` は命令ごと |
| Actio → 画面 | `{ type:"module_response", module, action, payload }` | 命令の結果 |
| Actio → 画面 | `{ type:"error", code, message }` | 命令か接続の失敗 |
| Actio → 画面 | `{ type:"notification", event, payload, timestamp }` | 知らせ |
| Actio → 画面 | `{ type:"ping", ts }` | 30 秒ごと |
| 画面 → Actio | `{ type:"pong" }` | 40 秒来なければ切る |

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `parse_error` | `Invalid JSON` | 0 | JSON でないか、オブジェクトでない |
| `unknown_message_type` | `Unknown type: …` | 0 | 知らない `type` |
| `invalid_request` | `module and action are required` | 0 | 足りない |
| `auth_required`・`forbidden` | 文 | 0 | 命令の権限が無い |
| `command_error` | `Unknown module: …`、`Unknown action: …` | 0 | 知らない命令 |
| `command_error` | `Server busy` | 1 | 同じ命令が 16 件待っている |
| `auth_required` | `Missing token` | 0 | `token` が無い。この後 1008 で切る |
| `auth_failed` | `Authentication failed` | 0 | `token` が違うか切れた。この後 1008 で切る |
| (切断 1011) | `Server busy`、`Local identity unavailable` | 1 | 混んでいるか、自分の起動が済んでいない |

**要求の番号が無い。** 画面は、同じ命令の答えを送った順に対応させる。`error` には `module` も `action` も入らないので、どの命令の失敗か見分けられない ([食い違い 6](./README.md#今の実装との食い違い))。

知らせ (`event`) は次のとおり。届かなくても送り直さないので、画面は、開き直したときに読み直す。

| `event` | 届く相手 | `payload` |
|---|---|---|
| `tasks.changed`、`groups.changed`、`pm.changed` | HTTP の書き込みに成功した本人の、ほかの画面 | 変わったことだけ。読み直しに使う |
| `group.member_joined`、`group.member_left` | グループのほかのメンバー | `groupId`、`userId`、`userName` |
| `group.member_invited` | グループのほかのメンバー | `groupId`、`invitedUserId`、`invitedUserName`、`invitedBy` |
| `group.schedule_created`、`group.event_created`、`group.event_updated`、`group.event_deleted` | グループのほかのメンバー。命令で変えたときだけ | `groupId` と、変わった行 |
| `pm.sync_completed` | プロジェクトの持ち主 (本人のほか) | `projectId`、`projectName`、`created`、`updated`、`conflicts` |
| `pm.task_updated` | プロジェクトの持ち主 (本人のほか) | `projectId`、`taskId`、`title` |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 正しい証明 | `connected` |
| `pong` を返さない | 40 秒を過ぎた次の確認で切れる |
| 同じ命令を二つ続けて送る | 送った順に答える。違う命令どうしの順は決まらない |

## ws.group.create

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、グループを作る |
| 口 | `/ws group.create` |
| 版 | 1 |
| 認証と認可 | [`group.create`](./groups.md#groupcreate) と同じ |
| 副作用 | [`group.create`](./groups.md#groupcreate) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_socket.cpp:46` |

**要求**

[`group.create`](./groups.md#groupcreate) と同じ。

**応答とエラー**

`groupId`、`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `name is required` | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `name` を渡す | `module_response` |
| `name` が無い | `command_error` |

## ws.group.join

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、自分をグループに入れる |
| 口 | `/ws group.join` |
| 版 | 1 |
| 認証と認可 | [`group.join`](./groups.md#groupjoin) と同じ |
| 副作用 | [`group.join`](./groups.md#groupjoin) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_socket.cpp:53` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `groupId` | 文字列 | 必須 | グループの ID |

**応答とエラー**

`message`。ほかのメンバーに `group.member_joined`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `Group not found`、`Already a member` | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 入っていない | `module_response` |
| 二度目 | `command_error` |

## ws.group.leave

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、自分をグループから外す |
| 口 | `/ws group.leave` |
| 版 | 1 |
| 認証と認可 | [`group.leave`](./groups.md#groupleave) と同じ |
| 副作用 | [`group.leave`](./groups.md#groupleave) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_socket.cpp:66` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `groupId` | 文字列 | 必須 | グループの ID |

**応答とエラー**

`message`。ほかのメンバーに `group.member_left`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `Group not found`、`Not a member` | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 入っている | `module_response` |
| 二度目 | `command_error` |

## ws.group.invite

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、ほかの利用者をグループに入れる |
| 口 | `/ws group.invite` |
| 版 | 1 |
| 認証と認可 | [`group.invite`](./groups.md#groupinvite) と同じ |
| 副作用 | [`group.invite`](./groups.md#groupinvite) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_socket.cpp:79` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `groupId` | 文字列 | 必須 | グループの ID |
| `targetUserId` | 文字列 | 必須 | 利用者の ID。HTTP の口では `userId` |

**応答とエラー**

`message`。ほかのメンバーに `group.member_invited`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `targetUserId is required`、`グループリーダーまたは管理者のみ招待できます`、`既にグループのメンバーです` | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| leader が招待する | `module_response` |
| member が招待する | `command_error` |

## ws.group.member-role

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、メンバーの役割を変える |
| 口 | `/ws group.update_member_role` |
| 版 | 1 |
| 認証と認可 | [`group.member.role`](./groups.md#groupmemberrole) と同じ |
| 副作用 | [`group.member.role`](./groups.md#groupmemberrole) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_socket.cpp:98` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `groupId` | 文字列 | 必須 | グループの ID |
| `targetUserId` | 文字列 | 必須 | 利用者の ID |
| `role` | 文字列 | 必須 | `leader` か `member` |

**応答とエラー**

`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `group.member.role` と同じ文 | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| member を leader に | `module_response` |
| owner を変える | `command_error` |

## ws.group.module-update

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、グループで使うモジュールを変える |
| 口 | `/ws group.update_modules` |
| 版 | 1 |
| 認証と認可 | [`group.module.update`](./groups.md#groupmoduleupdate) と同じ |
| 副作用 | [`group.module.update`](./groups.md#groupmoduleupdate) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_socket.cpp:116` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `groupId` | 文字列 | 必須 | グループの ID |
| `enabledModules` | 文字列の配列 | 必須 | 決まったモジュールの ID |

**応答とエラー**

今は成功しない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `Permission denied`、`Database operation failed` | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 正しい一覧 | 今は `command_error` |
| 権限が無い | `command_error` |

## ws.group.schedule-create

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、曜日と時限の予定を足す |
| 口 | `/ws group.create_schedule` |
| 版 | 1 |
| 認証と認可 | [`group.schedule.create`](./groups.md#groupschedulecreate) と同じ |
| 副作用 | [`group.schedule.create`](./groups.md#groupschedulecreate) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_socket.cpp:126` |

**要求**

`groupId` と、[`group.schedule.create`](./groups.md#groupschedulecreate) と同じ。

**応答とエラー**

`schedule`。ほかのメンバーに `group.schedule_created`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `Not a member`、`Event not found`、値域の文 | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| メンバー | `module_response`。ほかのメンバーに知らせが届く |
| メンバーでない | `command_error` |

## ws.group.event-create

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、日付の予定を足す |
| 口 | `/ws group.create_event` |
| 版 | 1 |
| 認証と認可 | [`group.event.create`](./groups.md#groupeventcreate) と同じ |
| 副作用 | [`group.event.create`](./groups.md#groupeventcreate) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_socket.cpp:126` |

**要求**

`groupId` と、[`group.event.create`](./groups.md#groupeventcreate) と同じ。

**応答とエラー**

`event`。ほかのメンバーに `group.event_created`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `Not a member`、`Event not found`、値域の文 | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| メンバー | `module_response`。ほかのメンバーに知らせが届く |
| メンバーでない | `command_error` |

## ws.group.event-update

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、日付の予定を直す |
| 口 | `/ws group.update_event` |
| 版 | 1 |
| 認証と認可 | [`group.event.update`](./groups.md#groupeventupdate) と同じ |
| 副作用 | [`group.event.update`](./groups.md#groupeventupdate) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_socket.cpp:126` |

**要求**

`groupId`、`eventId` と、[`group.event.update`](./groups.md#groupeventupdate) と同じ。

**応答とエラー**

`event`。ほかのメンバーに `group.event_updated`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `Not a member`、`Event not found`、値域の文 | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| メンバー | `module_response`。ほかのメンバーに知らせが届く |
| メンバーでない | `command_error` |

## ws.group.event-delete

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、日付の予定を消す |
| 口 | `/ws group.delete_event` |
| 版 | 1 |
| 認証と認可 | [`group.event.delete`](./groups.md#groupeventdelete) と同じ |
| 副作用 | [`group.event.delete`](./groups.md#groupeventdelete) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_socket.cpp:126` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `groupId` | 文字列 | 必須 | グループの ID |
| `eventId` | 文字列 | 必須 | 予定の ID |

**応答とエラー**

`deleted`。ほかのメンバーに `group.event_deleted`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `Not a member`、`Event not found`、値域の文 | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| メンバー | `module_response`。ほかのメンバーに知らせが届く |
| メンバーでない | `command_error` |

## ws.pm.project-create

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、連携するプロジェクトを登録する |
| 口 | `/ws pm.create_project` |
| 版 | 1 |
| 認証と認可 | [`pm.project.create`](./pm.md#pmprojectcreate) と同じ |
| 副作用 | [`pm.project.create`](./pm.md#pmprojectcreate) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/pm/commands.cpp:45` |

**要求**

[`pm.project.create`](./pm.md#pmprojectcreate) と同じ。

**応答とエラー**

プロジェクト。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `name is required`、`source must be 'github' or 'notion'`、`sourceConfig が不正です: …` | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 正しい設定 | `module_response` |
| 知らない `source` | `command_error` |

## ws.pm.project-update

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、名前、設定、間隔を変える |
| 口 | `/ws pm.update_project` |
| 版 | 1 |
| 認証と認可 | [`pm.project.update`](./pm.md#pmprojectupdate) と同じ |
| 副作用 | [`pm.project.update`](./pm.md#pmprojectupdate) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/pm/commands.cpp:61` |

**要求**

`id` と、[`pm.project.update`](./pm.md#pmprojectupdate) と同じ。

**応答とエラー**

プロジェクト。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `Project not found`、値域の文 | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `name` だけ | `module_response` |
| 無い ID | `command_error` |

## ws.pm.project-delete

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、プロジェクトと写したタスクを消す |
| 口 | `/ws pm.delete_project` |
| 版 | 1 |
| 認証と認可 | [`pm.project.delete`](./pm.md#pmprojectdelete) と同じ |
| 副作用 | [`pm.project.delete`](./pm.md#pmprojectdelete) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/pm/commands.cpp:84` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` | 文字列 | 必須 | プロジェクトの ID |

**応答とエラー**

`deleted`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `Project not found`、`同期中のため削除できません` | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 同期していない | `module_response` |
| 同期中 | `command_error` |

## ws.pm.task-update

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、写したタスクを直す |
| 口 | `/ws pm.update_task` |
| 版 | 1 |
| 認証と認可 | [`pm.task.update`](./pm.md#pmtaskupdate) と同じ |
| 副作用 | [`pm.task.update`](./pm.md#pmtaskupdate) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/pm/commands.cpp:105` |

**要求**

`taskId` と、[`pm.task.update`](./pm.md#pmtaskupdate) と同じ。

**応答とエラー**

タスク。持ち主に `pm.task_updated`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `Task not found`、`invalid status` など | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `title` を変える | `module_response` |
| 知らない `status` | `command_error` |

## ws.pm.conflict-resolve

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、食い違いを片づける |
| 口 | `/ws pm.resolve_conflict` |
| 版 | 1 |
| 認証と認可 | [`pm.conflict.resolve`](./pm.md#pmconflictresolve) と同じ |
| 副作用 | [`pm.conflict.resolve`](./pm.md#pmconflictresolve) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/pm/commands.cpp:118` |

**要求**

`conflictId` と、[`pm.conflict.resolve`](./pm.md#pmconflictresolve) と同じ。

**応答とエラー**

[`pm.conflict.resolve`](./pm.md#pmconflictresolve) と同じ。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `Conflict not found`、`このコンフリクトは解決済みです`、値域の文 | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `keep_local` | `module_response` |
| 二度目 | `command_error` |

## ws.pm.task-validate

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、写したタスクを点検する |
| 口 | `/ws pm.validate_task` |
| 版 | 1 |
| 認証と認可 | [`pm.task.validate`](./pm.md#pmtaskvalidate) と同じ |
| 副作用 | [`pm.task.validate`](./pm.md#pmtaskvalidate) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/pm/commands.cpp:131` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `taskId` | 文字列 | 必須 | 写したタスクの ID |

**応答とエラー**

[`pm.task.validate`](./pm.md#pmtaskvalidate) と同じ。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `Task not found` | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ある ID | `module_response` |
| 無い ID | `command_error` |

## ws.admin.settings-update

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、アプリの設定を保存する |
| 口 | `/ws admin.update_settings` |
| 版 | 1 |
| 認証と認可 | [`settings.update`](./platform.md#settingsupdate) と同じ |
| 副作用 | [`settings.update`](./platform.md#settingsupdate) と同じ |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/app_settings.cpp:133` |

**要求**

[`settings.update`](./platform.md#settingsupdate) と同じ。

**応答とエラー**

[`settings.update`](./platform.md#settingsupdate) と同じ。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `settings オブジェクトが必要です`、`管理者権限が必要です` | 0 | 値域に合わないか、権限が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `admin` | `module_response` |
| 一般の利用者 | `command_error` |

## ws.admin.user-role-gone

| 項目 | 内容 |
|---|---|
| 目的 | 廃止した役割の変更に、Cernere へ移ったことを知らせる |
| 口 | `/ws admin.update_user_role` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/app_settings.cpp:134` |

**要求**

読まない。

**応答とエラー**

成功は無い。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `Role management has moved to Cernere. …` | 0 | いつも |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 呼ぶ | `command_error` |
| 匿名で呼ぶ | `auth_required` |

## ws.example.ping

| 項目 | 内容 |
|---|---|
| 目的 | 開発者が、モジュールの命令が動くかを確かめる |
| 口 | `/ws example.ping` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者 |
| 副作用 | 活動の記録に一行残す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/module_host.cpp:189` |

**要求**

なし

**応答とエラー**

`pong:true`、`userId`、`moduleId`、`ts`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| `command_error` | `Unknown module: example`、`Module example is disabled` | 0 | 外したか、無効 |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 有効 | `module_response` |
| 無効 | `command_error` |
