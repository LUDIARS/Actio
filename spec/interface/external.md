---
title: 外部連携の API
type: interface
service: actio
domain: collaboration
status: implemented
updated: 2026-12-25
---

# 外部連携の API

API クライアントの鍵の管理と、鍵を使う外のサービスのための口。鍵は見出し `X-API-Client-ID` と `X-API-Client-Secret` で渡す。

認証、大きさの上限、共通のエラー、書き方の決まりは [一覧](./README.md) にある。下の `error` には、共通のエラーを書かない。

## external.client.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、自分の API クライアントを並べる |
| 口 | `GET /api/external/clients` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/external_area.cpp:82` |

**要求**

なし

**応答とエラー**

`clients` の配列。項目は `id`、`clientId`、`name`、`scopes`、`isActive`、`lastUsedAt`、`createdAt`。秘密は返さない。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 登録がある | 200 |
| 匿名 | 401 |

## external.client.create

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、API クライアントの鍵を作る |
| 口 | `POST /api/external/clients` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | 鍵の行を作る。秘密は bcrypt で保存する |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/external_area.cpp:85` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `name` | 文字列 | 必須 | 空でない |
| `scopes` | 文字列の配列 | 任意 | `calendar`、`reminders`、`schedules`、`tasks`、`autonomous-sprint`、`scrum-master`。既定は初めの三つ |

**応答とエラー**

201。`client:{ id, name, scopes, isActive, createdAt, clientId, clientSecret }`、`warning`。`clientSecret` を返すのは、このときと作り直しだけ。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `name is required`、`scopes must be an array`、`Invalid scope: …` | 0 | 値域に合わない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `name` だけ | 201。scope は三つ |
| 知らない scope | 400。鍵は作らない |

## external.client.regenerate

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、鍵を作り直す |
| 口 | `POST /api/external/clients/{id}/regenerate` |
| 版 | 1 |
| 認証と認可 | 鍵を作った本人 |
| 副作用 | `clientId` と秘密の両方が変わり、前の鍵はすぐに使えなくなる |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/external_area.cpp:86` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 鍵の ID |

**応答とエラー**

`client:{ id, name, scopes, isActive, clientId, clientSecret }`、`warning`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `API client not found` | 0 | 無いか、人の鍵 |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 自分の鍵 | 200 と新しい鍵 |
| 応答を受け取れない | 鍵は変わっている。もう一度作り直す |

## external.client.update

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、鍵の名前、scope、有効かどうかを変える |
| 口 | `PUT /api/external/clients/{id}` |
| 版 | 1 |
| 認証と認可 | 鍵を作った本人 |
| 副作用 | 渡した項目だけを書き換える |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/external_area.cpp:87` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 鍵の ID |
| `name` | 文字列 | 任意 | - |
| `scopes` | 文字列の配列 | 任意 | `external.client.create` と同じ |
| `isActive` | 真偽 | 任意 | - |

**応答とエラー**

`client`。項目は `external.client.list` と同じ。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `scopes must be an array`、`Invalid scope: …` | 0 | 値域に合わない |
| 404 | `API client not found` | 0 | 無いか、人の鍵 |
| 500 | 共通 | 0 | 項目に null を渡した。400 に直す |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `isActive:false` | 200。その鍵は 403 になる |
| 人の鍵 | 404 |

## external.client.delete

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、鍵を消す |
| 口 | `DELETE /api/external/clients/{id}` |
| 版 | 1 |
| 認証と認可 | 鍵を作った本人 |
| 副作用 | 鍵の行を消す。すぐに使えなくなる |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/external_area.cpp:88` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 鍵の ID |

**応答とエラー**

`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `API client not found` | 0 | 無いか、人の鍵 |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 自分の鍵 | 200 |
| 二度目 | 404 |

## external.docs

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスの開発者が、口の説明を読む |
| 口 | `GET /api/external/docs` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/external_area.cpp:92` |

**要求**

なし

**応答とエラー**

組み込みの説明の JSON。

説明の中で、scope の既定を「全スコープ」と書いているが、実際は `calendar`、`reminders`、`schedules` の三つである。この定義書を正本とし、説明を直す ([食い違い 6](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 読む | 200 |
| 匿名 | 200 |

## external.calendar.event.list

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、利用者の個人の予定を並べる |
| 口 | `GET /api/external/calendar/events` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `calendar`。その鍵を作った利用者として扱う |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/external_routes.cpp:77` |

**要求**

なし

**応答とエラー**

`events` の配列。項目は `id`、`title`、`description`、`day`、`period`、`duration`、`startTime`、`endTime`、`eventType`、`isPrivate`、`createdAt`、`updatedAt`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 503 | `Database unavailable` | 0 | この PC だけで使う配置のほかでは、わざと閉じている |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 正しい鍵 | 200 |
| scope が無い | 403 |

## external.calendar.event.read

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、一つの予定を読む |
| 口 | `GET /api/external/calendar/events/{id}` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `calendar`。その鍵を作った利用者として扱う |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/external_routes.cpp:83` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 予定の ID |

**応答とエラー**

`event`。項目に `userId` と `planId` が加わる。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 404 | `Event not found` | 0 | 無いか、人の予定 |
| 503 | `Database unavailable` | 0 | この PC だけで使う配置のほかでは、わざと閉じている |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 自分の予定 | 200 |
| 人の予定 | 404 |

## external.calendar.event.create

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、予定を足す |
| 口 | `POST /api/external/calendar/events` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `calendar`。その鍵を作った利用者として扱う |
| 副作用 | 予定の行を作る |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/external_routes.cpp:91` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `title` | 文字列 | 必須 | 空でない |
| `day` | 整数 | 必須 | 0 (月)〜6 (日) |
| `period` | 整数 | 必須 | 0〜10 |
| `description`、`startTime`、`endTime` | 文字列 | 任意 | - |
| `duration` | 整数 | 任意 | 既定は 1 |
| `eventType` | 文字列 | 任意 | 既定は `personal` |
| `isPrivate` | 真偽 | 任意 | 既定は `true` |

**応答とエラー**

201。`event`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 400 | `title, day, period are required`、`day must be 0-6`、`period must be 0-10` | 0 | 値域に合わない |
| 503 | `Database unavailable` | 0 | この PC だけで使う配置のほかでは、わざと閉じている |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 必須の三つ | 201 |
| 同じ要求を二度出す | 二つできる |

## external.calendar.event.update

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、予定を直す |
| 口 | `PUT /api/external/calendar/events/{id}` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `calendar`。その鍵を作った利用者として扱う |
| 副作用 | 渡した項目だけを書き換える |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/external_routes.cpp:99` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 予定の ID |
| `external.calendar.event.create` の項目 | 同じ | 任意 | **`day` と `period` の範囲を確かめていない** |

**応答とエラー**

`event`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 400 | `<項目> must be …` | 0 | 型が違う |
| 404 | `Event not found` | 0 | 無いか、人の予定 |
| 503 | `Database unavailable` | 0 | この PC だけで使う配置のほかでは、わざと閉じている |

足すときは 0〜6 を確かめるが、直すときは確かめない ([食い違い 7](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `title` だけ | 200 |
| `day=9` | 今は 200。400 に直す |

## external.calendar.event.delete

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、予定を消す |
| 口 | `DELETE /api/external/calendar/events/{id}` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `calendar`。その鍵を作った利用者として扱う |
| 副作用 | 予定の行を消す |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/external_routes.cpp:111` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 予定の ID |

**応答とエラー**

`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 404 | `Event not found` | 0 | 無いか、人の予定 |
| 503 | `Database unavailable` | 0 | この PC だけで使う配置のほかでは、わざと閉じている |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 自分の予定 | 200 |
| 二度目 | 404 |

## external.schedule.plan.list

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、利用者の繰り返しの予定を並べる |
| 口 | `GET /api/external/schedules/plans` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `schedules`。その鍵を作った利用者として扱う |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/external_routes.cpp:143` |

**要求**

なし

**応答とエラー**

`plans:{ id, userId, name, description, days, startPeriod, duration, eventType, isPrivate, isActive, createdAt, updatedAt }[]`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 503 | `Database unavailable` | 0 | この PC だけで使う配置のほかでは、わざと閉じている |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 正しい鍵 | 200 |
| scope が無い | 403 |

## external.schedule.plan.create

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、繰り返しの予定を足す |
| 口 | `POST /api/external/schedules/plans` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `schedules`。その鍵を作った利用者として扱う |
| 副作用 | 予定の行を作る |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/external_routes.cpp:143` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `name` | 文字列 | 必須 | 空でない |
| `days` | 整数の配列 | 必須 | 1 件以上、各 0〜6 |
| `startPeriod` | 整数 | 必須 | 0〜10 |
| `description` | 文字列 | 任意 | - |
| `duration` | 整数 | 任意 | 既定は 1 |
| `eventType` | 文字列 | 任意 | 既定は `personal` |
| `isPrivate` | 真偽 | 任意 | 既定は `true` |

**応答とエラー**

201。`plan`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 400 | `name, days, startPeriod are required`、`days must contain values 0-6`、`startPeriod must be 0-10` | 0 | 値域に合わない |
| 503 | `Database unavailable` | 0 | この PC だけで使う配置のほかでは、わざと閉じている |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 必須の三つ | 201 |
| `days` が空 | 400 |

## external.schedule.plan.delete

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、繰り返しの予定と、それから作った予定を消す |
| 口 | `DELETE /api/external/schedules/plans/{id}` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `schedules`。その鍵を作った利用者として扱う |
| 副作用 | 予定と、そこから作った予定を消す |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/external_routes.cpp:143` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 予定の ID |

**応答とエラー**

`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 404 | 見つからない文 | 0 | 無いか、人の予定 |
| 503 | `Database unavailable` | 0 | この PC だけで使う配置のほかでは、わざと閉じている |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 自分の予定 | 200。作った予定も消える |
| 二度目 | 404 |

## external.schedule.myplan.list

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、利用者の週の型を並べる |
| 口 | `GET /api/external/schedules/myplans` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `schedules`。その鍵を作った利用者として扱う |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/external_routes.cpp:144` |

**要求**

なし

**応答とエラー**

`plans:{ id, userId, groupId, name, patternType, validFrom, validUntil, weeklySchedule, isActive, priority, createdAt, updatedAt }[]`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 503 | `Database unavailable` | 0 | この PC だけで使う配置のほかでは、わざと閉じている |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 正しい鍵 | 200 |
| scope が無い | 403 |

## external.schedule.myplan.create

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、週の型を足す |
| 口 | `POST /api/external/schedules/myplans` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `schedules`。その鍵を作った利用者として扱う |
| 副作用 | 型の行を作る |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/external_routes.cpp:144` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `name` | 文字列 | 必須 | 空でない |
| `patternType` | 文字列 | 任意 | 既定は `basic`。`special` は優先度が 10 になる |
| `validFrom`、`validUntil`、`groupId` | 文字列 | 任意 | - |
| `weeklySchedule` | オブジェクト | 任意 | 既定は空。中身は確かめていない |

**応答とエラー**

201。`plan`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 400 | `name is required`、`weeklySchedule must be an object` | 0 | 値域に合わない |
| 503 | `Database unavailable` | 0 | この PC だけで使う配置のほかでは、わざと閉じている |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `name` だけ | 201 |
| `weeklySchedule` に配列 | 400 |

## external.schedule.myplan.delete

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、週の型と、それから作った予定を消す |
| 口 | `DELETE /api/external/schedules/myplans/{id}` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `schedules`。その鍵を作った利用者として扱う |
| 副作用 | 型と、そこから作った予定を消す |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/external_routes.cpp:144` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 型の ID |

**応答とエラー**

`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 404 | 見つからない文 | 0 | 無いか、人の型 |
| 503 | `Database unavailable` | 0 | この PC だけで使う配置のほかでは、わざと閉じている |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 自分の型 | 200 |
| 二度目 | 404 |

## external.reminder.list

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、利用者のリマインドを並べる |
| 口 | `GET /api/external/reminders/reminders` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `reminders`。その鍵を作った利用者として扱う |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/external_routes.cpp:151` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `status` (query) | 文字列 | 任意 | `pending` だけ効く。ほかの値は全部を返す |

**応答とエラー**

`reminders:{ id, userId, title, description, remindAt, repeatRule, status, source, originalText, createdAt, updatedAt }[]`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 503 | `Database unavailable` | 0 | この PC だけで使う配置のほかでは、わざと閉じている |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `status=pending` | 待っているものだけ |
| `status=abc` | 今は全部。400 に直す |

## external.reminder.preference.read

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、通知の受け取り方を読む |
| 口 | `GET /api/external/reminders/preferences` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `reminders`。その鍵を作った利用者として扱う |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/external_area.cpp:95` |

**要求**

なし

**応答とエラー**

`preferences` の配列。`id` と、[`notification.preference.read`](./notifications.md#notificationpreferenceread) と同じ項目。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 正しい鍵 | 200 |
| scope が無い | 403 |

## external.reminder.preference.save

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、通知の受け取り方を保存する |
| 口 | `PUT /api/external/reminders/preferences` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `reminders`。その鍵を作った利用者として扱う |
| 副作用 | [`notification.preference.save`](./notifications.md#notificationpreferencesave) と同じ |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/external_area.cpp:100` |

**要求**

[`notification.preference.save`](./notifications.md#notificationpreferencesave) と同じ。

**応答とエラー**

新しいときは 201、書き換えたときは 200。`preference`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 400 | `channel is required` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 初めての `channel` | 201 |
| `channel` が無い | 400 |

## external.reminder.notification.list

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、届いた通知を並べる |
| 口 | `GET /api/external/reminders/notifications` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `reminders`。その鍵を作った利用者として扱う |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/external_area.cpp:97` |

**要求**

なし

**応答とエラー**

`notifications` の配列。[`notification.history.list`](./notifications.md#notificationhistorylist) と同じ項目。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 正しい鍵 | 200。全部を返す |
| scope が無い | 403 |

## external.reminder.notification.read-mark

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、通知を読んだことにする |
| 口 | `POST /api/external/reminders/notifications/{id}/read` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `reminders`。その鍵を作った利用者として扱う |
| 副作用 | `isRead` を真にする |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/external_area.cpp:101` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 通知の ID |

**応答とエラー**

`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 403 | `Forbidden` | 0 | 人の通知 |
| 404 | `Notification not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 自分の通知 | 200 |
| 二度目 | 200 |

## external.reminder.webhook.list

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、利用者の送り先を並べる |
| 口 | `GET /api/external/reminders/webhooks` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `reminders`。その鍵を作った利用者として扱う |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/external_area.cpp:98` |

**要求**

なし

**応答とエラー**

`webhooks` の配列。[`webhook.list`](./notifications.md#webhooklist) と同じ項目。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 正しい鍵 | 200。`secret` は返さない |
| scope が無い | 403 |

## external.task.list

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、一つのプロジェクトのタスクを並べる |
| 口 | `GET /api/external/tasks` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `tasks`。**利用者もチームも見ず、すべてのプロジェクトのタスクに届く** |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/external_area.cpp:104` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `project` (query) | 文字列 | 必須 | プロジェクトの符号 |

**応答とエラー**

`tasks` の配列。項目は [`task.read`](./tasks.md#taskread) と同じ。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 400 | `project is required` | 0 | 無い |

件数の上限が無い ([食い違い 5](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| あるプロジェクト | 200。全部を返す |
| `project` を省く | 400 |

## external.task.read

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、一つのタスクを読む |
| 口 | `GET /api/external/tasks/{id}` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `tasks`。**利用者もチームも見ず、すべてのプロジェクトのタスクに届く** |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/external_area.cpp:110` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | タスクの ID |

**応答とエラー**

`task`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 404 | `Task not found` | 0 | 無いか、プロジェクトの無いタスク |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ある ID | 200 |
| プロジェクトの無いタスク | 404 |

## external.task.create

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、タスクを足す |
| 口 | `POST /api/external/tasks` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `tasks`。**利用者もチームも見ず、すべてのプロジェクトのタスクに届く** |
| 副作用 | タスクの行を作る |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/external_area.cpp:114` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `projectId` | 文字列 | 必須 | `project_id` でもよい |
| `title` | 文字列 | 必須 | 空でない |
| `ownerId` | 文字列 | 必須 | 持ち主の利用者の ID |
| `description` | 文字列 | 任意 | - |
| `priority` | 文字列 | 任意 | `low`、`medium`、`high`、`critical`。既定は `medium` |
| `deadline` | 日時 | 任意 | - |
| `estimatedMinutes` | 整数 | 任意 | - |

**応答とエラー**

201。`task`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 400 | `projectId is required`、`title is required`、`ownerId is required`、`priority must be one of …`、`Invalid deadline` | 0 | 値域に合わない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 必須の三つ | 201。`status` は `open` |
| 同じ要求を二度出す | 二つできる。`source`/`source_ref` で防げない |

## external.task.update

| 項目 | 内容 |
|---|---|
| 目的 | 外のサービスが、状態、優先度、見積りを直す |
| 口 | `PUT /api/external/tasks/{id}` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `tasks`。**利用者もチームも見ず、すべてのプロジェクトのタスクに届く** |
| 副作用 | 渡した項目を書き換える。状態が変わると Concordia の台帳へ知らせる |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/external_area.cpp:118` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | タスクの ID |
| `status` | 文字列 | どれか一つ | `open`、`in_progress`、`blocked`、`done`、`cancelled`。`todo`、`doing` も受ける |
| `priority` | 文字列 | どれか一つ | `external.task.create` と同じ |
| `estimatedMinutes` | 整数 | どれか一つ | - |

**応答とエラー**

`task`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵が無い、違う、止めてある、scope が足りない |
| 400 | `at least one of status, priority, estimatedMinutes is required`、`status must be one of …` | 0 | 値域に合わない |
| 404 | `Task not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `status:"done"` | 200。`completedAt` が入る |
| 三つとも省く | 400 |
