---
title: Praeforma との連携 API
type: interface
service: actio
domain: praeforma-link
status: draft
updated: 2026-12-25
---

# Praeforma との連携 API

Praeforma の仕様、実装の状況、仕様修正タスクを、Actio のバックログにつなぐ口。Praeforma の口の定義は、Praeforma のリポジトリにある。

認証、大きさの上限、共通のエラー、書き方の決まりは [一覧](./README.md) にある。下の `error` には、共通のエラーを書かない。

## praeforma.project.list

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、Praeforma のプロジェクトを選ぶために並べる |
| 口 | `GET /api/teams/{teamId}/planning/praeforma/projects` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| `timeoutMs` | 130000。`read` の上限 120 秒に、余裕の 10 秒 |
| `retainMs` | 3600000 |
| `durable` | `false`。読むだけなので、消えたらやり直せる |
| `cancel` | `cooperative` |
| 同時に進める数 | チームごとに 2。サービス全体で 4 |
| コード | `cpp/areas/plansupport/praeforma/spec_routes.cpp:69` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |

### チェーンの形

```text
praeforma.project.list
└─ read      一覧を、続きが無くなるまで読む
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 (上限) |
|---|---|---|---|---|---|---|
| `read` | - | 必須 | `pages:整数, items:整数` (読めた数) | `praeforma-unavailable` (再試行可)、`praeforma-invalid-answer` (再試行不可)、`unit-limit` (40 ページを超えた) | Praeforma。1 ページ 50 件を順に | 計っていない (120 秒) |

- 深さは 2、単位の数は 2。ページごとには単位を作らない。
- 途中の一覧は欠けているので、呼び出し元に渡さない。

### 応答とエラー

`items:{ id, name }[]`。 `pending` の間は `data` を入れない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 502 | `Pf に接続できません。PRAEFORMA_URL と Pf の認証設定を確認してください` | 1 | Praeforma に届かないか、答えの形が違う |
| `CHAIN_BUSY` | - | 1 | 同時に進める数の上限。時間を置いて、同じ要求を出し直す |

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 1 ページで終わる | 規定時間内に `succeeded` |
| 7 ページある | 1 秒で `pending`。読めた件数が `seq` とともに増え、終わりが push で届く |
| 3 ページ目で Praeforma が止まる | `read` と根が `failed`。一覧は返さない |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | 同じ `GET`。全部のページを読み終わるまで答えない。口の期限は 20 秒だが、1 ページ 10 秒を最大 200 ページ待つので、最悪は 2,000 秒になる |
| 今の相手 | 計画の画面だけ |
| 変わること | 1 秒で受付が返る。40 ページ (2,000 件) を超えると失敗にする。今は 200 ページまで |
| 並べて動かす間 | 画面を替えるまで今の口を残す |

## praeforma.spec.list

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、プロジェクトの仕様を並べる |
| 口 | `GET /api/teams/{teamId}/planning/praeforma/projects/{pid}/specs` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| `timeoutMs` | 130000。`read` の上限 120 秒に、余裕の 10 秒 |
| `retainMs` | 3600000 |
| `durable` | `false`。読むだけなので、消えたらやり直せる |
| `cancel` | `cooperative` |
| 同時に進める数 | チームごとに 2。サービス全体で 4 |
| コード | `cpp/areas/plansupport/praeforma/spec_routes.cpp:70` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `pid` (path) | 文字列 | 必須 | Praeforma のプロジェクトの ID |

### チェーンの形

```text
praeforma.spec.list
└─ read      一覧を、続きが無くなるまで読む
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 (上限) |
|---|---|---|---|---|---|---|
| `read` | - | 必須 | `pages:整数, items:整数` (読めた数) | `praeforma-unavailable` (再試行可)、`praeforma-invalid-answer` (再試行不可)、`unit-limit` (40 ページを超えた) | Praeforma。1 ページ 50 件を順に | 計っていない (120 秒) |

- 深さは 2、単位の数は 2。ページごとには単位を作らない。
- 途中の一覧は欠けているので、呼び出し元に渡さない。

### 応答とエラー

`items` の配列。Praeforma の仕様の要約。 `pending` の間は `data` を入れない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 502 | `Pf の仕様一覧を取得できません` | 1 | Praeforma に届かないか、答えの形が違う |
| `CHAIN_BUSY` | - | 1 | 同時に進める数の上限。時間を置いて、同じ要求を出し直す |

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 1 ページで終わる | 規定時間内に `succeeded` |
| 7 ページある | 1 秒で `pending`。読めた件数が `seq` とともに増え、終わりが push で届く |
| 3 ページ目で Praeforma が止まる | `read` と根が `failed`。一覧は返さない |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | 同じ `GET`。全部のページを読み終わるまで答えない。口の期限は 20 秒だが、1 ページ 10 秒を最大 200 ページ待つので、最悪は 2,000 秒になる |
| 今の相手 | 計画の画面だけ |
| 変わること | 1 秒で受付が返る。40 ページ (2,000 件) を超えると失敗にする。今は 200 ページまで |
| 並べて動かす間 | 画面を替えるまで今の口を残す |

## praeforma.spec.read

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、登録する前の仕様と、もう登録したタスクを見る |
| 口 | `GET /api/teams/{teamId}/planning/praeforma/projects/{pid}/specs/{sid}` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 10000。Praeforma を 1 回読む。今の期限は、読み取り 10 秒、口 20 秒で、[食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/plansupport/praeforma/spec_routes.cpp:71` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `pid` (path) | 文字列 | 必須 | Praeforma のプロジェクトの ID |
| `sid` (path) | 文字列 | 必須 | 仕様の ID |

**応答とエラー**

`spec` と確認の材料、`fingerprint` (SHA-256)、`existingTask` (無ければ null)。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 502 | `Pf の仕様を取得できません` | 1 | Praeforma に届かないか、答えの形が違う |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 登録していない仕様 | 200、`existingTask:null` |
| Praeforma が止まっている | 502 |

## praeforma.spec.import

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、確かめた仕様をバックログに登録する |
| 口 | `POST /api/teams/{teamId}/planning/praeforma/projects/{pid}/specs/{sid}/backlog` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | タスクを作るか、同じ仕様のタスクを直す |
| 使う相手 | `browser` |
| `waitMs` | 10000。Praeforma を 1 回読む。今の期限は、読み取り 10 秒、口 20 秒で、[食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/plansupport/praeforma/spec_routes.cpp:72` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `pid` (path) | 文字列 | 必須 | Praeforma のプロジェクトの ID |
| `sid` (path) | 文字列 | 必須 | 仕様の ID |
| `fingerprint` | 文字列 | 必須 | `praeforma.spec.read` の値 |
| `existingFingerprint` | 文字列か null | 任意 | 登録済みのタスクの値 |
| `assigneeId` | 文字列 | 必須 | チームの人 |
| `deadline` | 日時 | 必須 | ISO 8601 |
| `estimatedMinutes` | 整数 | 必須 | 1 以上 |
| `reviewNote` | 文字列 | 必須 | 1〜5,000 字 |

**応答とエラー**

新しいときは 201、直したときは 200。`id`、`created`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | 値域の文、`廃止された仕様は登録できません`、`チームの担当者を指定してください` | 0 | 合わない |
| 409 | `確認後に Pf 仕様が変更されています。再精査してください`、`精査後に登録済みタスクが変更されています。再読み込みしてください`、`完了済みタスクの仕様は上書きできません。…` | 0 | 読み直す |
| 502 | `登録前の Pf 仕様再確認に失敗しました` | 1 | Praeforma に届かないか、答えの形が違う |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 読んだままの値 | 201 |
| 読んだ後に仕様が変わった | 409。何も作らない |
| 登録済みで `existingFingerprint` を省く | 200、`created:false`。今のタスクは変えない |

## praeforma.implementation.list

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、仕様とシナリオごとの実装の状況を見る |
| 口 | `GET /api/teams/{teamId}/planning/praeforma/projects/{pid}/implementation` |
| 版 | 1 |
| 認証と認可 | チームの member か leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 10000。Praeforma を 1 回読む。今の期限は、読み取り 10 秒、口 20 秒で、[食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/plansupport/praeforma/implementation_routes.cpp:67` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `pid` (path) | 文字列 | 必須 | Praeforma のプロジェクトの ID |

**応答とエラー**

`projectId`、`canConfirm`、`items:{ kind, id, title, specificationRevision, fingerprint, tasks:{ id, title, status, isBacklog, … }[], confirmation:{ actorId, confirmedAt, note } か null, state }[]`。`state` は `unregistered`、`in_progress`、`returned`、`specification_changed`、`awaiting_confirmation`、`completed`。`kind` は `spec` か `scenario`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 403 | `Pf プロジェクトのチームが一致しません` | 0 | ほかのチームのプロジェクト |
| 502 | `Pf の現行仕様を取得できません。接続設定を確認してください` | 1 | Praeforma に届かないか、答えの形が違う |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| メンバー | 200 |
| ほかのチームのプロジェクト | 403 |

## praeforma.implementation.list-for-service

| 項目 | 内容 |
|---|---|
| 目的 | Praeforma が、自分の画面に重ねる実装の状況を、見ている人の代わりに読む |
| 口 | `GET /api/teams/{teamId}/planning/praeforma/projects/{pid}/implementation/service` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `tasks`。見出し `X-Decided-By` の利用者がチームの人であること |
| 副作用 | なし |
| 使う相手 | `Praeforma` |
| `waitMs` | 10000。Praeforma を 1 回読む。今の期限は、読み取り 10 秒、口 20 秒で、[食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/plansupport/praeforma/implementation_routes.cpp:68` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `pid` (path) | 文字列 | 必須 | Praeforma のプロジェクトの ID |
| `X-Decided-By` (header) | 文字列 | 必須 | 見ている利用者の ID |

**応答とエラー**

`praeforma.implementation.list` と同じ。`canConfirm` はいつも `false`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵の問題か、チームの人でない |
| 403 | `Pf プロジェクトのチームが一致しません` | 0 | ほかのチームのプロジェクト |
| 502 | `Pf の現行仕様を取得できません。接続設定を確認してください` | 1 | Praeforma に届かないか、答えの形が違う |

Praeforma が Actio を呼び、Actio がその中で Praeforma を呼び返す。Praeforma は 15 秒で打ち切るが、Actio の口の期限は 20 秒で、待ちの長さが逆である ([食い違い 1](./README.md#今の実装との食い違い))。作り直すときは、Praeforma が仕様の一覧を要求に入れて渡し、呼び返しを無くす。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| チームの人の代わり | 200 |
| チームの人でない | 403 |

## praeforma.implementation.change

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、仕様にタスクをつなぐ、バックログを作る、実装を確認済みにする |
| 口 | `POST /api/teams/{teamId}/planning/praeforma/projects/{pid}/implementation/{kind}/{id}` |
| 版 | 1 |
| 認証と認可 | leader。`confirm` は、自分の証明でログインした人だけ。この PC の持ち主もサービスも不可 |
| 副作用 | タスクのつながり、タスク、確認の記録のどれかを書く |
| 使う相手 | `browser` |
| `waitMs` | 10000。Praeforma を 1 回読む。今の期限は、読み取り 10 秒、口 20 秒で、[食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う。本文は 128 KiB まで |
| コード | `cpp/areas/plansupport/praeforma/implementation_routes.cpp:69` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `pid` (path) | 文字列 | 必須 | Praeforma のプロジェクトの ID |
| `kind`、`id` (path) | 文字列 | 必須 | `spec` か `scenario` と、その ID |
| `action` | 文字列 | 必須 | `link`、`backlog`、`confirm` |
| `fingerprint` | 文字列 | 必須 | `praeforma.implementation.list` の値 |
| `note` | 文字列 | 必須 | 1〜5,000 字 |
| `taskId` | 文字列 | `link` | - |
| `title`、`assigneeId`、`deadline`、`estimatedMinutes` | `praeforma.spec.import` と同じ | `backlog` | `title` は 1〜200 字 |

**応答とエラー**

`item`。`praeforma.implementation.list` の一件と同じ。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | 値域の文、`チームの担当者を指定してください`、`同じチームのタスクを指定してください` | 0 | 合わない |
| 403 | `Actio にログインした人間の確認が必要です` | 0 | `confirm` を人でない相手が呼んだ |
| 403 | `Pf プロジェクトのチームが一致しません` | 0 | ほかのチームのプロジェクト |
| 404 | `仕様・シナリオが見つかりません` | 0 | 無い |
| 409 | `仕様またはタスクが変更されています。…`、`現行仕様のタスク完了後に人間が確認してください` | 0 | 読み直す |
| 502 | `確認前の Pf 仕様再取得に失敗しました` | 1 | Praeforma に届かないか、答えの形が違う |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 読んだままの `fingerprint` で `confirm` | 200。`state` は `completed` |
| 読んだ後にタスクが戻された | 409 |
| この PC の持ち主が `confirm` | 403 |

## praeforma.revision-task.list

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、Praeforma の仕様修正タスクを一ページずつ見る |
| 口 | `GET /api/teams/{teamId}/planning/praeforma/projects/{pid}/revision-tasks` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 10000。Praeforma を 1 回読む。今の期限は、読み取り 10 秒、口 20 秒で、[食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/plansupport/praeforma/revision_routes.cpp:130` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `pid` (path) | 文字列 | 必須 | Praeforma のプロジェクトの ID |
| `status` (query) | 文字列 | 任意 | `open` (既定)、`in_progress`、`resolved`、`rejected` |
| `offset` (query) | 整数 | 任意 | 0〜10,000。既定 0 |

**応答とエラー**

`items` (50 件まで)、`hasMore`、`counts`、`registered` (もう登録したもの)。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | 値域の文 | 0 | 合わない |
| 502 | `Pf の仕様修正タスク一覧を取得できません` | 1 | Praeforma に届かないか、答えの形が違う |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 50 件を超える | `hasMore:true`。`offset=50` で続き |
| `offset=abc` | 400 |

## praeforma.revision-task.read

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、一つの仕様修正タスクの指摘と画像の場所を見る |
| 口 | `GET /api/teams/{teamId}/planning/praeforma/projects/{pid}/revision-tasks/{tid}` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 10000。Praeforma を 1 回読む。今の期限は、読み取り 10 秒、口 20 秒で、[食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/plansupport/praeforma/revision_routes.cpp:131` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `pid` (path) | 文字列 | 必須 | Praeforma のプロジェクトの ID |
| `tid` (path) | 文字列 | 必須 | 仕様修正タスクの ID |

**応答とエラー**

`task`、`scene`、`annotations:{ id, shotId, kind, line }[]`、`images:{ shotId, path }[]`、`existingTask`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 502 | `Pf の仕様修正タスクを取得できません` | 1 | Praeforma に届かないか、答えの形が違う |

Praeforma に無い ID も 502 になり、止まっているときと見分けられない ([食い違い 6](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 指摘がある | 200 |
| Praeforma が止まっている | 502 |

## praeforma.revision-task.image

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、指摘の画像を、Actio を通して表示する |
| 口 | `GET /api/teams/{teamId}/planning/praeforma/projects/{pid}/revision-tasks/{tid}/images/{shotId}` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 10000。Praeforma を 1 回読む。今の期限は、読み取り 10 秒、口 20 秒で、[食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/plansupport/praeforma/revision_routes.cpp:132` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `pid` (path) | 文字列 | 必須 | Praeforma のプロジェクトの ID |
| `tid` (path) | 文字列 | 必須 | 仕様修正タスクの ID |
| `shotId` (path) | 文字列 | 必須 | 画像の ID |

**応答とエラー**

画像そのもの。`image/jpeg`、`image/png`、`image/webp` で 1 MiB まで。中身を動かさない見出し (`nosniff`、`sandbox`) を付ける。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 502 | `Pf の画像を取得できません` | 1 | Praeforma に届かないか、答えの形が違う、種類が違う、大きすぎる |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| PNG | 200 |
| 1 MiB を超える | 502 |

## praeforma.revision-task.register

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、仕様修正タスクをバックログに登録し、Praeforma 側を対応中にする |
| 口 | `POST /api/teams/{teamId}/planning/praeforma/projects/{pid}/revision-tasks/{tid}/backlog` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | タスクを作るか直す。Praeforma のタスクを対応中に変え、Actio のタスクの ID を書く |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| `timeoutMs` | 35000。10 秒、5 秒、10 秒に、余裕の 10 秒 |
| `retainMs` | 3600000 |
| `durable` | `true` |
| `cancel` | `none` |
| 同時に進める数 | 仕様修正タスクごとに 1 |
| コード | `cpp/areas/plansupport/praeforma/revision_routes.cpp:133` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `pid` (path) | 文字列 | 必須 | Praeforma のプロジェクトの ID |
| `tid` (path) | 文字列 | 必須 | 仕様修正タスクの ID |
| `assigneeId` | 文字列 | 必須 | チームの人 |
| `deadline` | 日時 | 必須 | ISO 8601 |
| `estimatedMinutes` | 整数 | 必須 | 1 以上 |
| `note` | 文字列 | 必須 | 1〜5,000 字 |

### チェーンの形

```text
praeforma.revision-task.register
├─ recheck                       Praeforma の今の内容を読み直す
├─ register    after recheck     バックログに登録する
└─ writeback   after register    Praeforma 側を対応中にする
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 (上限) |
|---|---|---|---|---|---|---|
| `recheck` | - | 必須 | `revision:整数` | `praeforma-unavailable` (再試行可)、`task-closed` (再試行不可) | Praeforma | 計っていない (10 秒) |
| `register` | `recheck` | 必須 | `id:Id, created:真偽` | `store-unavailable` (再試行可) | 自分 | 0.1 秒 (5 秒) |
| `writeback` | `register` | 任意。変えることが無ければ `skipped` | なし。成否だけを見る | `praeforma-unavailable` (再試行可)、`revision-changed` (再試行不可)。`register` の副作用は残る | Praeforma | 計っていない (10 秒) |

- 深さは 2、単位の数は 4。
- `register` の `id` は、`writeback` を待たずに使ってよい。

### 応答とエラー

新しいときは 201、もうあれば 200。`id`、`created`、`writeback:{ state, message }`。`state` は `skipped`、`applied`、`failed`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | 値域の文 | 0 | 合わない |
| 409 | 登録できない状態の文 | 0 | 解決済みか却下。Praeforma で確かめる |
| 502 | `登録前の Pf 仕様修正タスクの再確認に失敗しました` | 1 | Praeforma に届かないか、答えの形が違う |
| `CHAIN_BUSY` | - | 1 | 同時に進める数の上限。時間を置いて、同じ要求を出し直す |

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| すぐに終わる | 規定時間内に `succeeded` |
| Praeforma が 8 秒かかる | 1 秒で `pending`。`register` の `id` が先に届き、`writeback` が push で届く |
| 書き戻しだけ失敗する | `writeback` が `failed`、根は `succeeded`。タスクは残る |
| 同じ要求を二度出す | タスクは一つのまま。書き戻しだけやり直す |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | 同じ `POST`。終わるまで答えない。期限 20 秒 |
| 今の相手 | 計画の画面だけ |
| 変わること | `writeback.state` が、単位の状態で届く |
| 並べて動かす間 | 画面を替えるまで今の口を残す |
