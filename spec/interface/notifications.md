---
title: 通知の API
type: interface
service: actio
domain: notification
status: implemented
updated: 2026-12-25
---

# 通知の API

通知の受け取り方、履歴、文の雛形、送り先 (Webhook) の口。同じ定義を `/api/m5` と `/api/webhooks` の二か所に置いている。表には両方を書く。

認証、大きさの上限、共通のエラー、書き方の決まりは [一覧](./README.md) にある。下の `error` には、共通のエラーを書かない。

## notification.preference.read

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、通知の受け取り方を読む |
| 口 | `GET /api/m5/notifications/preferences`、`GET /api/webhooks/notifications/preferences` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:119` |

**要求**

なし

**応答とエラー**

`userId`、`preferences` の配列。項目は `channel`、`enabledEvents:文字列[]`、`reminder:{ dayBefore, dayBeforeTime, morningOf, morningOfTime, before, beforeMinutes }`、`quietHoursStart`、`quietHoursEnd`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Authentication required` | 0 | 匿名。ほかの口は 401 だが、ここは 400 |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 保存がある | 200 と一覧 |
| 匿名 | 400 |

## notification.preference.save

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、一つの送り先の受け取り方を保存する |
| 口 | `PUT /api/m5/notifications/preferences`、`PUT /api/webhooks/notifications/preferences` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者 |
| 副作用 | 送り先ごとに一行を作るか、渡した項目だけを書き換える |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:120` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `channel` | 文字列 | 必須 | 空でない |
| `enabledEvents` | 文字列の配列 | 任意 | 新しい行の既定は空 |
| `reminder` | オブジェクト | 任意 | `dayBefore`、`morningOf`、`before` は真偽、`dayBeforeTime`、`morningOfTime` は HH:MM、`beforeMinutes` は整数 |
| `quietHoursStart`、`quietHoursEnd` | 文字列 | 任意 | HH:MM。形は確かめていない |

**応答とエラー**

新しいときは 201、書き換えたときは 200。項目は `id`、`userId`、`channel`、`enabledEvents`、`reminderDayBefore`、`reminderDayBeforeTime`、`reminderMorningOf`、`reminderMorningOfTime`、`reminderBefore`、`reminderBeforeMinutes`、`quietHoursStart`、`quietHoursEnd`。読む口と形が違う。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Authentication required` | 0 | 匿名。ほかの口は 401 だが、ここは 400 |
| 400 | `<項目> must be …` | 0 | 値域に合わない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 初めての `channel` | 201。省いた項目は既定 |
| 二度目 | 200。省いた項目は前のまま |

## notification.history.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、届いた通知を並べる |
| 口 | `GET /api/m5/notifications/history`、`GET /api/webhooks/notifications/history` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:121` |

**要求**

なし

**応答とエラー**

`notifications` の配列。項目は `id`、`userId`、`event`、`channel`、`title`、`body`、`isRead`、`createdAt`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Authentication required` | 0 | 匿名。ほかの口は 401 だが、ここは 400 |

件数の上限もページ分けも無い ([食い違い 5](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 通知がある | 200。全部を返す |
| 匿名 | 400 |

## notification.read-mark

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、通知を読んだことにする |
| 口 | `POST /api/m5/notifications/{id}/read`、`POST /api/webhooks/notifications/{id}/read` |
| 版 | 1 |
| 認証と認可 | 通知の宛先の本人か `admin` |
| 副作用 | `isRead` を真にする |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:122` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 通知の ID |

**応答とエラー**

`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Authentication required` | 0 | 匿名。ほかの口は 401 だが、ここは 400 |
| 403 | `Forbidden` | 0 | 人の通知 |
| 404 | `Notification not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 自分の通知 | 200 |
| 二度目 | 200。同じ状態 |

## notification.delete

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、通知を消す |
| 口 | `DELETE /api/m5/notifications/{id}`、`DELETE /api/webhooks/notifications/{id}` |
| 版 | 1 |
| 認証と認可 | 通知の宛先の本人か `admin` |
| 副作用 | 通知の行を消す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:123` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 通知の ID |

**応答とエラー**

`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Authentication required` | 0 | 匿名。ほかの口は 401 だが、ここは 400 |
| 403 | `Forbidden` | 0 | 人の通知 |
| 404 | `Notification not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 自分の通知 | 200 |
| 二度目 | 404 |

## notification.template.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、通知の文の雛形を並べる |
| 口 | `GET /api/m5/templates`、`GET /api/webhooks/templates` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:125` |

**要求**

なし

**応答とエラー**

`templates` の配列。項目は `id`、`event`、`platform`、`title`、`body`、`useCodeBlock`、`codeBlockLang`、`isDefault`、`createdBy`、`createdAt`、`updatedAt`。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 読む | 200 |

## notification.template.read

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、一つの雛形を読む |
| 口 | `GET /api/m5/templates/{id}`、`GET /api/webhooks/templates/{id}` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:128` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 雛形の ID |

**応答とエラー**

`template`。項目は `notification.template.list` と同じ。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `Template not found` | 0 | 無い |

`notification.template.list` と同じく、ログインを求めていない。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ある ID | 200 |
| 無い ID | 404 |

## notification.template.create

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、雛形を足す |
| 口 | `POST /api/m5/templates`、`POST /api/webhooks/templates` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者 |
| 副作用 | 雛形の行を作る。全員の通知の文が変わる |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:131` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `event` | 文字列 | 必須 | 空でない |
| `platform` | 文字列 | 任意 | 既定は `all` |
| `title`、`body` | 文字列 | 必須 | `{名前}` に値が入る |
| `useCodeBlock` | 真偽 | 任意 | 既定は `false` |
| `codeBlockLang` | 文字列か null | 任意 | - |

**応答とエラー**

201。`template`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Authentication required` | 0 | 匿名。ほかの口は 401 だが、ここは 400 |
| 400 | `<項目> must be …` | 0 | 値域に合わない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 必須の三つ | 201 |
| 同じ要求を二度出す | 二つできる |

## notification.template.update

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、雛形を直す |
| 口 | `PUT /api/m5/templates/{id}`、`PUT /api/webhooks/templates/{id}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者 |
| 副作用 | 渡した項目だけを書き換える。全員の通知の文が変わる |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:132` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 雛形の ID |
| `notification.template.create` の項目 | 同じ | 任意 | 同じ |

**応答とエラー**

`template`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Authentication required` | 0 | 匿名。ほかの口は 401 だが、ここは 400 |
| 404 | `Template not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `title` だけ渡す | 200。ほかは変わらない |

## notification.template.delete

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、雛形を消す |
| 口 | `DELETE /api/m5/templates/{id}`、`DELETE /api/webhooks/templates/{id}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者 |
| 副作用 | 雛形の行を消す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:133` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 雛形の ID |

**応答とエラー**

`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Authentication required` | 0 | 匿名。ほかの口は 401 だが、ここは 400 |
| 400 | `Cannot delete default template` | 0 | 既定の雛形 |
| 404 | `Template not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 足した雛形 | 200 |
| 既定の雛形 | 400 |

## notification.template.preview

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、値を入れた文を確かめる。何も送らない |
| 口 | `POST /api/m5/templates/preview`、`POST /api/webhooks/templates/preview` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:134` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `event` | 文字列 | 必須 | 空でない |
| `platform` | 文字列 | 任意 | 既定は `generic` |
| `sampleData` | オブジェクト | 任意 | 省くと見本の値 |

**応答とエラー**

`rendered:{ title, body, useCodeBlock, codeBlockLang }`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `event must be …` | 0 | 値域に合わない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `event` だけ | 200 と見本の値を入れた文 |
| 知らない `event` | 200。`通知: <event>` と値の一覧 |

## notification.test-send-gone

| 項目 | 内容 |
|---|---|
| 目的 | 廃止した試し送りに、廃止を知らせる |
| 口 | `POST /api/m5/test-send`、`POST /api/webhooks/test-send` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | なし (廃止) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:138` |

**要求**

読まない。

**応答とエラー**

成功は無い。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 501 | `test-send is no longer supported.` | 0 | いつも |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 呼ぶ | 501 |
| 匿名で呼ぶ | 501 |

## webhook.create

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、通知の送り先を登録する |
| 口 | `POST /api/m5/webhooks`、`POST /api/webhooks/webhooks` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者 |
| 副作用 | 送り先の行を作る |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:140` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `url` | 文字列 | 必須 | 空でない |
| `events` | 文字列の配列 | 任意 | 既定は空 |

**応答とエラー**

201。`id`、`url`、`events`、`isActive`、`createdAt`、`secret`。`secret` を返すのは、このときと `webhook.secret.rotate` だけ。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401 | `Authentication required` | 0 | 匿名 |
| 400 | `url must be …` | 0 | 値域に合わない |

**C++ の版には、登録した送り先へ送る処理が無い。** 登録しても何も届かない ([食い違い 8](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `url` を渡す | 201 と `secret` |
| 同じ要求を二度出す | 二つできる |

## webhook.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、自分の送り先を並べる |
| 口 | `GET /api/m5/webhooks`、`GET /api/webhooks/webhooks` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:141` |

**要求**

なし

**応答とエラー**

`webhooks` の配列。項目は `id`、`url`、`events`、`isActive`、`failCount`、`lastDeliveredAt`、`createdAt`。`secret` は返さない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401 | `Authentication required` | 0 | 匿名 |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 登録がある | 200 |
| 匿名 | 401 |

## webhook.update

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、送り先を直すか止める |
| 口 | `PUT /api/m5/webhooks/{id}`、`PUT /api/webhooks/webhooks/{id}` |
| 版 | 1 |
| 認証と認可 | 送り先を作った本人か `admin` |
| 副作用 | 渡した項目だけを書き換える |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:142` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 送り先の ID |
| `url` | 文字列 | 任意 | - |
| `events` | 文字列の配列 | 任意 | - |
| `isActive` | 真偽 | 任意 | - |

**応答とエラー**

`id`、`url`、`events`、`isActive`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401 | `Authentication required` | 0 | 匿名 |
| 403 | `Forbidden` | 0 | 人の送り先 |
| 404 | `Webhook not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `isActive:false` | 200 |
| 人の送り先 | 403 |

## webhook.delete

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、送り先を消す |
| 口 | `DELETE /api/m5/webhooks/{id}`、`DELETE /api/webhooks/webhooks/{id}` |
| 版 | 1 |
| 認証と認可 | 送り先を作った本人か `admin` |
| 副作用 | 送り先の行を消す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:143` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 送り先の ID |

**応答とエラー**

`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401 | `Authentication required` | 0 | 匿名 |
| 403 | `Forbidden` | 0 | 人の送り先 |
| 404 | `Webhook not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 自分の送り先 | 200 |
| 二度目 | 404 |

## webhook.test-gone

| 項目 | 内容 |
|---|---|
| 目的 | 廃止した試し送りに、廃止を知らせる |
| 口 | `POST /api/m5/webhooks/{id}/test`、`POST /api/webhooks/webhooks/{id}/test` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:144` |

**要求**

読まない。

**応答とエラー**

成功は無い。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 501 | `Webhook test send is no longer supported.` | 0 | いつも |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 呼ぶ | 501 |
| 無い ID | 501 |

## webhook.secret.rotate

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、送り先の署名の秘密を作り直す |
| 口 | `POST /api/m5/webhooks/{id}/rotate-secret`、`POST /api/webhooks/webhooks/{id}/rotate-secret` |
| 版 | 1 |
| 認証と認可 | 送り先を作った本人か `admin` |
| 副作用 | 前の秘密はすぐに使えなくなる |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:145` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 送り先の ID |

**応答とエラー**

`id`、`secret`、`message`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401 | `Authentication required` | 0 | 匿名 |
| 403 | `Forbidden` | 0 | 人の送り先 |
| 404 | `Webhook not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 自分の送り先 | 200 と新しい `secret` |
| 応答を受け取れない | 秘密は変わっている。もう一度作り直す |

## webhook.log.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、送った記録を見る |
| 口 | `GET /api/m5/webhooks/{id}/logs`、`GET /api/webhooks/webhooks/{id}/logs` |
| 版 | 1 |
| 認証と認可 | 送り先を作った本人か `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/collab/notify_routes.cpp:146` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 送り先の ID |

**応答とエラー**

`logs:{ id, webhookId, deliveryId, event, statusCode, success, retryCount, latencyMs, createdAt }[]`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401 | `Authentication required` | 0 | 匿名 |
| 403 | `Forbidden` | 0 | 人の送り先 |
| 404 | `Webhook not found` | 0 | 無い |

件数の上限が無い ([食い違い 5](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 記録がある | 200。全部を返す |
| 人の送り先 | 403 |
