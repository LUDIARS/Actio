---
title: グループの API
type: interface
service: actio
domain: collaboration
status: implemented
updated: 2026-12-25
---

# グループの API

グループ、メンバー、グループの予定の口。

認証、大きさの上限、共通のエラー、書き方の決まりは [一覧](./README.md) にある。下の `error` には、共通のエラーを書かない。

## group.list-mine

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、自分の入っているグループを並べる |
| 口 | `GET /api/groups/my` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_routes.cpp:94` |

**要求**

なし

**応答とエラー**

`groups:{ id, name, description, memberCount, role, createdAt }[]`。`role` は `owner`、`leader`、`member`。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 入っている | 200 と一覧 |
| どこにも入っていない | 空の一覧 |

## group.invitable-user.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、招待できる利用者を並べる |
| 口 | `GET /api/groups/users/search` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_routes.cpp:97` |

**要求**

なし

**応答とエラー**

`users:{ id }[]`。名前は入らない。

名前に `search` とあるが、絞り込みの項目は無く、いつも全員を返す。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 読む | 200。登録のある利用者の全員 |
| 匿名 | 401 |

## group.read

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、一つのグループの全体を読む |
| 口 | `GET /api/groups/{id}` |
| 版 | 1 |
| 認証と認可 | グループのメンバー |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_routes.cpp:100` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | グループの ID |

**応答とエラー**

`group:{ id, name, description, enabledModules:[], members:{ userId, name, email, role }[], schedules[], events[] }`。`enabledModules` はいつも空。`members` の `name` は今いつも `Unknown`、`email` は空。`events` は `group.event.list` と同じ項目。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 403 | `Not a member of this group` | 0 | 入っていない |
| 404 | `Group not found` | 0 | 無い |
| 500 | `グループ情報の取得に失敗しました` | 1 | データベースの拒否。`detail` に内部の文が入る |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| メンバー | 200 |
| メンバーでない | 403 |

## group.create

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、グループを作る |
| 口 | `POST /api/groups` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | グループと、作った人を owner とするメンバーの行を作る |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_routes.cpp:101` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `name` | 文字列 | 必須 | 空でない |
| `description` | 文字列か null | 任意 | - |

**応答とエラー**

201。`groupId`、`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `name is required` | 0 | 空か無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `name` を渡す | 201。作った人が owner |
| 同じ要求を二度出す | グループが二つできる。結果を受け取れなかったら `group.list-mine` で確かめる |

## group.join

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、自分をグループに入れる |
| 口 | `POST /api/groups/{id}/join` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | メンバーの行を作る |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_routes.cpp:102` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | グループの ID |

**応答とエラー**

`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `Group not found` | 0 | 無い |
| 409 | `Already a member` | 0 | もう入っている |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 入っていない | 200 |
| 二度目 | 409。所属は一つのまま |

## group.leave

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、自分をグループから外す |
| 口 | `POST /api/groups/{id}/leave` |
| 版 | 1 |
| 認証と認可 | グループのメンバー |
| 副作用 | メンバーの行を消す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_routes.cpp:103` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | グループの ID |

**応答とエラー**

`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `Group not found`、`Not a member` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 入っている | 200 |
| 二度目 | 404 |

## group.invite

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、ほかの利用者をグループに入れる |
| 口 | `POST /api/groups/{id}/invite` |
| 版 | 1 |
| 認証と認可 | グループの owner か leader、または `admin` |
| 副作用 | 相手のメンバーの行を作る。相手の承諾は求めない |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_routes.cpp:104` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | グループの ID |
| `userId` | 文字列 | 必須 | 登録のある利用者 |

**応答とエラー**

`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `userId is required` | 0 | 無い |
| 403 | `グループリーダーまたは管理者のみ招待できます` | 0 | 権限が無い |
| 404 | `Group not found`、`User not found` | 0 | 無い |
| 409 | `既にグループのメンバーです` | 0 | もう入っている |

今の `message` は名前の所が `null` になる ([食い違い 6](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| leader が招待する | 200。相手は member |
| member が招待する | 403 |

## group.member.role

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、メンバーの役割を変える |
| 口 | `PUT /api/groups/{id}/members/{memberId}/role` |
| 版 | 1 |
| 認証と認可 | グループの owner か leader、または `admin` |
| 副作用 | 役割を書き換える |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_routes.cpp:105` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | グループの ID |
| `memberId` (path) | 文字列 | 必須 | 利用者の ID |
| `role` | 文字列 | 必須 | `leader` か `member` |

**応答とエラー**

`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `role は leader/member のいずれかを指定してください` | 0 | 値域に合わない |
| 403 | `グループリーダーまたは管理者のみロールを変更できます`、`オーナーのロールは変更できません` | 0 | 権限が無い |
| 404 | `Group not found`、`対象メンバーが見つかりません` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| member を leader に | 200 |
| owner を変える | 403 |

## group.module.read

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、グループで使うモジュールを読む |
| 口 | `GET /api/groups/{id}/modules` |
| 版 | 1 |
| 認証と認可 | グループのメンバー |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_routes.cpp:106` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | グループの ID |

**応答とエラー**

`enabledModules:[]`。いつも空。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 403 | `Not a member` | 0 | 入っていない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| メンバー | 200 と空の一覧 |
| メンバーでない | 403 |

## group.module.update

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、グループで使うモジュールを変える |
| 口 | `PUT /api/groups/{id}/modules` |
| 版 | 1 |
| 認証と認可 | グループの owner か leader、または `admin` |
| 副作用 | なし (保存できない) |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/group_routes.cpp:107` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | グループの ID |
| `enabledModules` | 文字列の配列 | 必須 | 決まったモジュールの ID |

**応答とエラー**

今は成功しない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `enabledModules must be an array`、`Invalid module IDs: …` | 0 | 値域に合わない |
| 403 | `Permission denied` | 0 | 権限が無い |
| 500 | 共通 | 0 | いつも。保存する列が無い |

保存先の列が無いので必ず失敗する ([食い違い 6](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 正しい一覧 | 今は 500。廃止にして 410 を返す |
| 知らない ID | 400 |

## group.event.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、グループの日付の予定を並べる |
| 口 | `GET /api/groups/{id}/events` |
| 版 | 1 |
| 認証と認可 | グループのメンバー |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/group_event_routes.cpp:55` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | グループの ID |

**応答とエラー**

`events` の配列。項目は `id`、`groupId`、`title`、`description`、`date`、`endDate`、`allDay`、`period`、`duration`、`eventType`、`createdBy`、`createdAt`。日付の順。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 403 | `Not a member` | 0 | 入っていない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 予定がある | 200。日付の順 |
| メンバーでない | 403 |

## group.event.create

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、グループの日付の予定を足す |
| 口 | `POST /api/groups/{id}/events` |
| 版 | 1 |
| 認証と認可 | グループのメンバー |
| 副作用 | 予定の行を作る。ほかのメンバーの画面には知らせない (WebSocket の命令なら知らせる) |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/group_event_routes.cpp:56` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | グループの ID |
| `title` | 文字列 | 必須 | 空でない |
| `date` | 文字列 | 必須 | YYYY-MM-DD。形は確かめていない |
| `description`、`endDate` | 文字列か null | 任意 | - |
| `allDay` | 真偽 | 任意 | 既定は `true` |
| `period`、`duration` | 整数か null | 任意 | `duration` の既定は 1 |
| `eventType` | 文字列 | 任意 | 既定は `event` |

**応答とエラー**

201。`event`。項目は `group.event.list` と同じ。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `title and date are required`、`<項目> must be …` | 0 | 値域に合わない |
| 403 | `Not a member` | 0 | 入っていない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `title` と `date` | 201 |
| `date` を省く | 400 |

## group.event.update

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、予定を直す |
| 口 | `PUT /api/groups/{id}/events/{eventId}` |
| 版 | 1 |
| 認証と認可 | グループのメンバー |
| 副作用 | 渡した項目だけを書き換える |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/group_event_routes.cpp:57` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | グループの ID |
| `eventId` (path) | 文字列 | 必須 | 予定の ID |
| `group.event.create` の項目 | 同じ | 任意 | 同じ |

**応答とエラー**

`event`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `<項目> must be …` | 0 | 値域に合わない |
| 403 | `Not a member` | 0 | 入っていない |
| 404 | `Event not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `title` だけ渡す | 200。ほかは変わらない |
| 空のオブジェクト | 200。何も変わらない |

## group.event.delete

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、予定を消す |
| 口 | `DELETE /api/groups/{id}/events/{eventId}` |
| 版 | 1 |
| 認証と認可 | グループのメンバー |
| 副作用 | 予定の行を消す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/group_event_routes.cpp:58` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | グループの ID |
| `eventId` (path) | 文字列 | 必須 | 予定の ID |

**応答とエラー**

`deleted` (消した ID)。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 403 | `Not a member` | 0 | 入っていない |
| 404 | `Event not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ある予定 | 200 |
| 二度目 | 404 |

## group.schedule.create

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、曜日と時限の予定を足す |
| 口 | `POST /api/groups/{id}/schedules` |
| 版 | 1 |
| 認証と認可 | グループのメンバー |
| 副作用 | 予定の行を作る |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/group_event_routes.cpp:59` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | グループの ID |
| `title` | 文字列 | 必須 | 空でない |
| `day` | 整数 | 必須 | 0 (月)〜6 (日) |
| `period` | 整数 | 必須 | 0〜10 |
| `duration` | 整数 | 任意 | 既定は 1。0 も 1 になる |
| `date` | 文字列 | 任意 | - |
| `scheduleType` | 文字列 | 任意 | 既定は `recurring` |

**応答とエラー**

201。`schedule`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `title, day, period are required`、`day must be 0-6`、`period must be 0-10` | 0 | 値域に合わない |
| 403 | `Not a member` | 0 | 入っていない |

上限の無い `duration` を受け付ける。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 月曜の 1 限 | 201 |
| `day=7` | 400 |
