---
title: チームとプロジェクトの API
type: interface
service: actio
domain: team-planning
status: implemented
updated: 2026-12-25
---

# チームとプロジェクトの API

チーム、メンバー、チームの設定、プロジェクトの口。チームとプロジェクトの正本は Concordia で、Actio は 10 分ごとに写しを取る。

認証、大きさの上限、共通のエラー、書き方の決まりは [一覧](./README.md) にある。下の `error` には、共通のエラーを書かない。

## team.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面とほかのサービスが、自分のチームと役割を並べる |
| 口 | `GET /api/teams` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser`、`Concordia` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/core_routes.cpp:40` |

**要求**

なし

**応答とエラー**

`teams:{ id, slug, name, role }[]`。`role` は `leader`、`member`、`admin`。この PC の持ち主は、写しにある全部のチームの `leader` になる。写しから消えたチームは `slug` と `name` が null。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| この PC から呼ぶ | 全部のチーム。`role` は `leader` |
| チームに入っていない | 空の一覧 |

## team.membership.list

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、ある利用者の所属を並べる |
| 口 | `GET /api/teams/memberships/{userId}` |
| 版 | 1 |
| 認証と認可 | この PC の持ち主か `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/team_routes.cpp:56` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `userId` (path) | 文字列 | 必須 | 利用者の ID |

**応答とエラー**

`memberships:{ teamId, role }[]`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 403 | `Forbidden` | 0 | 権限が無い。匿名も 403 |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 所属がある | 200 |
| いない ID | 200 と空の一覧 |

## team.member.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、チームのメンバーを並べる |
| 口 | `GET /api/teams/{teamId}/members` |
| 版 | 1 |
| 認証と認可 | チームの member か leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/team_routes.cpp:59` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |

**応答とエラー**

`members:{ userId, role, kind, callName }[]`。`kind` は `human` か `ai`。`callName` は AI のときだけ。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| メンバー | 200 |
| 入っていない人 | 403 |

## team.member.put

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、メンバーを足すか、役割を変える |
| 口 | `PUT /api/teams/{teamId}/members/{userId}` |
| 版 | 1 |
| 認証と認可 | この PC の持ち主か `admin` |
| 副作用 | メンバーの行を作るか書き換える |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/team_routes.cpp:62` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId`、`userId` (path) | 文字列 | 必須 | `ai:` で始まる利用者は不可 |
| `role` | 文字列 | 必須 | `leader` か `member` |

**応答とエラー**

`member:{ teamId, userId, role }`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `role is required`、`role must be one of: leader, member`、AI のメンバーの断り | 0 | 値域に合わない |
| 403 | `Forbidden` | 0 | 権限が無い |
| 404 | `Team not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 新しい人 | 200 |
| 同じ要求を二度出す | 二度目も 200。結果は同じ |

## team.member.remove

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、メンバーを外す |
| 口 | `DELETE /api/teams/{teamId}/members/{userId}` |
| 版 | 1 |
| 認証と認可 | この PC の持ち主か `admin` |
| 副作用 | メンバーの行を消す。担当のタスクはそのまま |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/team_routes.cpp:63` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId`、`userId` (path) | 文字列 | 必須 | `ai:` で始まる利用者は不可 |

**応答とエラー**

`ok:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | AI のメンバーの断り | 0 | `team.ai-member.remove` を使う |
| 403 | `Forbidden` | 0 | 権限が無い |
| 404 | `Member not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| メンバー | 200 |
| 二度目 | 404 |

## team.ai-member.add

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、Concordia の委託の雛形を、チームの AI のメンバーにする |
| 口 | `PUT /api/teams/{teamId}/ai-members/{identifier}` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | メンバーの行を作る |
| 使う相手 | `browser` |
| `waitMs` | 10000。Concordia を 1 回読む。今の期限は、読み取り 10 秒、口 18 秒 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/team/ai_member_routes.cpp:74` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `identifier` (path) | 文字列 | 必須 | 雛形の呼び名か ID |

**応答とエラー**

`member:{ userId, role, kind:"ai", callName, teamId, title }`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `identifier must be a delegation template call_name`、`delegation template not found in Concordia` | 0 | 形が違うか、Concordia に無い |
| 404 | `Team not found` | 0 | チームが無い |
| 502 | `Concordia で delegation template を確認できません。…` | 1 | Concordia に届かないか、答えが違う |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ある雛形 | 200 |
| Concordia が止まっている | 502。メンバーは増えない |

## team.ai-member.remove

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、AI のメンバーを外す |
| 口 | `DELETE /api/teams/{teamId}/ai-members/{callName}` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | メンバーの行を消す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/team/ai_member_routes.cpp:76` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `callName` (path) | 文字列 | 必須 | 雛形の呼び名 |

**応答とエラー**

`ok:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `callName must be a delegation template call_name` | 0 | 形が違う |
| 404 | `AI member not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 登録がある | 200。Concordia は呼ばない |
| 二度目 | 404 |

## team.settings.read

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、チームの設定を読む |
| 口 | `GET /api/teams/{teamId}/settings` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/team_routes.cpp:66` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |

**応答とエラー**

`settings` (`team.settings.update` の 16 項目)、`cc_settings` (Concordia から写した設定)。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `Team not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| leader | 200 |
| member | 403 |

## team.settings.update

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、チームの設定の一部を変える |
| 口 | `PATCH /api/teams/{teamId}/settings` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | 渡した項目だけを書き換える |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/team_routes.cpp:71` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `input_mode` | 文字列 | 任意 | `minimal`、`full`。既定 `minimal` |
| `default_daily_minutes` | 整数 | 任意 | 1 以上。既定 120 |
| `notify_before_minutes` | 整数 | 任意 | 1〜1440。既定 60 |
| `sprint_length_days` | 整数 | 任意 | 1 以上。既定 7 |
| `review_slots` | 文字列の配列 | 任意 | HH:MM。既定 09:00 と 18:00 |
| `completion_threshold` | 数 | 任意 | 0〜1。既定 0.8 |
| `delay_grace_days`、`daily_stale_days` | 整数 | 任意 | 0 以上。既定 0 と 14 |
| `standup_enabled` | 真偽 | 任意 | 既定 `true` |
| `timezone` | 文字列 | 任意 | 空でない。既定 `Asia/Tokyo` |
| `wip_limit_per_member`、`minutes_per_point` | 整数 | 任意 | 1 以上。既定 2 と 60 |
| `work_window` | 文字列の配列 | 任意 | HH:MM を二つ。既定 10:00 と 23:00 |
| `dod` | 文字列の配列 | 任意 | 空でない文字。既定は空 |
| `phase` | 文字列 | 任意 | `concept`、`prototype`、`production`、`polish`、`release`、`maintenance` |
| `phase_targets` | オブジェクト | 任意 | 既定は空 |

**応答とエラー**

`settings` (変えた後の 16 項目)。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | 設定の断りの文。`issues:{ code, path, message }[]` が付く | 0 | 値域に合わないか、知らない項目 |
| 404 | `Team not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 二項目を渡す | 200。残りは変わらない |
| 一つが値域の外 | 400。何も変わらない |

## team.project.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、チームのプロジェクトを並べる |
| 口 | `GET /api/teams/{teamId}/projects` |
| 版 | 1 |
| 認証と認可 | チームの member か leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/team_routes.cpp:72` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |

**応答とエラー**

`projects:{ code, name }[]`。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| メンバー | 200。符号の順 |
| 入っていない人 | 403 |

## project.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面とほかのサービスが、有効なプロジェクトを並べる |
| 口 | `GET /api/projects/cc` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser`、`Concordia` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/core_routes.cpp:41` |

**要求**

なし

**応答とエラー**

`projects:{ code, name, teamIds, syncedAt }[]`。符号の順。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 写しがある | 200 |
| 写しが無い | 空の一覧 |

## project.sprint.summary

| 項目 | 内容 |
|---|---|
| 目的 | Concordia の窓口が、プロジェクトごとのスプリントの様子を読む |
| 口 | `GET /api/projects/cc/{code}/sprints` |
| 版 | 1 |
| 認証と認可 | この PC からの直接の呼び出しか `admin` |
| 副作用 | なし |
| 使う相手 | `Concordia` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/team/planning_routes.cpp:31` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `code` (path) | 文字列 | 必須 | プロジェクトの符号 |

**応答とエラー**

`project`、`generatedAt`、`teams:{ teamId, teamName, activeSprint, planningSprints, backlogUnassigned }[]`。`activeSprint.tasks` に件数と見積りの合計が入る。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 403 | `Forbidden` | 0 | この PC の外から |
| 404 | `unknown_project` | 0 | 無いか、外したプロジェクト |

Concordia の main では、呼ぶ所を見つけられなかった (2026-12-25)。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 進行中のスプリントがある | 200 と件数 |
| 知らない符号 | 404 |
