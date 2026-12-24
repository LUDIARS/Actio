---
title: 支援計画と委託の API
type: interface
service: actio
domain: terpsichore-guidance
status: draft
updated: 2026-12-25
---

# 支援計画と委託の API

計画の点検、助言、AI への一括の委託の口。`lib/terpsichore` を含めてビルドしたときだけある。計画の入力の中身と点検の規則は、その非公開のリポジトリにあるので、ここには写さない。

認証、大きさの上限、共通のエラー、書き方の決まりは [一覧](./README.md) にある。下の `error` には、共通のエラーを書かない。

## guidance.plan.read

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、保存した支援計画と、今の点検の結果を読む |
| 口 | `GET /api/teams/{teamId}/planning/terpsichore/plan` |
| 版 | 1 |
| 認証と認可 | チームの member か leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う。本文は 1 MiB まで |
| コード | `cpp/areas/plansupport/terpsichore/guidance_routes.cpp:93` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `projectId`、`sprintId` (query) | 文字列 | 任意 | 1〜200 字。省くと、その範囲の全体 |

**応答とエラー**

`plan:{ revision, input, updatedAt }` か null、`input`、`report`、`warning` (計画のタスクが無くなったときの文)。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | 範囲の文 | 0 | 知らない項目か、形が違う |
| 404・409 | 点検できない文 | 0 | スプリントが無い、タスクが合わない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 保存が無い | 200、`plan:null` |
| 計画のタスクが消えた | 200、`warning` が入る |

## guidance.plan.save

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、点検した支援計画を保存する |
| 口 | `PUT /api/teams/{teamId}/planning/terpsichore/plan` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | 計画を書き換え、`revision` を 1 増やす |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う。本文は 1 MiB まで |
| コード | `cpp/areas/plansupport/terpsichore/guidance_routes.cpp:94` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `input` | オブジェクト | 必須 | 支援計画。形は `lib/terpsichore` の `checkInput` が決める |
| `revision` | 整数 | 必須 | 読んだときの版。新しい計画は 0 |
| `sourceFingerprint` | 文字列 | 必須 | `guidance.assess` の値 |

**応答とエラー**

`plan`、`report`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | 値域の文 | 0 | 合わない |
| 409 | `バックログかスプリントが変わっています。再評価してから保存してください`、`支援計画が他で更新されています。…` | 0 | 読み直す |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 点検したままの値 | 200 |
| 間にバックログが変わった | 409。保存しない |

## guidance.assess

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、保存する前に支援計画を点検する |
| 口 | `POST /api/teams/{teamId}/planning/terpsichore/assess` |
| 版 | 1 |
| 認証と認可 | チームの member か leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う。本文は 1 MiB まで |
| コード | `cpp/areas/plansupport/terpsichore/guidance_routes.cpp:95` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| 本文の全体 | オブジェクト | 必須 | `guidance.plan.save` の `input` と同じ |

**応答とエラー**

`report`。`sourceFingerprint` を含む。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | 値域の文 | 0 | 合わない |
| 404・409 | 点検できない文 | 0 | スプリントが無い、タスクが合わない |

データベースと計算だけで終わる。Concordia も Genius も呼ばない。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 正しい計画 | 200 |
| 無いスプリント | 404 |

## guidance.advice

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、点検で見つけた所に合う知見を Genius から受け取る |
| 口 | `POST /api/teams/{teamId}/planning/terpsichore/advice` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| `timeoutMs` | 40000。`assess` 5 秒、`retrieve` 30 秒に、余裕の 5 秒。`retrieve` の上限は仮の値で、Genius の定義が決まったら合わせる |
| `retainMs` | 3600000 |
| `durable` | `false`。読むだけなので、消えたらやり直せる |
| `cancel` | `cooperative` |
| 同時に進める数 | チームごとに 1。サービス全体で 4 |
| コード | `cpp/areas/plansupport/terpsichore/guidance_routes.cpp:96` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| 本文の全体 | オブジェクト | 必須 | `guidance.assess` と同じ |

### チェーンの形

```text
guidance.advice
├─ assess                     支援計画を点検する
└─ retrieve   after assess    合う知見を集める (Genius の子のチェーン)
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 (上限) |
|---|---|---|---|---|---|---|
| `assess` | - | 必須 | `sourceFingerprint:文字列, findings:整数` | `sprint-not-found` (再試行不可)、`plan-stale` (再試行不可) | 自分 | 0.1 秒 (5 秒) |
| `retrieve` | `assess` | 必須 | `cards:整数` | `genius-unavailable` (再試行可)、`genius-refused` (再試行不可) | Genius | 計っていない (30 秒) |

- 深さは 2、単位の数は 3。Genius が子を返すなら、その分を `unitLimit` 16 まで足す。
- どの単位も残る副作用は無い。

### 応答とエラー

`cards`。`pending` の間は `data` を入れない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | 値域の文 | 0 | 合わない |
| Genius の失敗の番号 | Genius の断りの文 | 1 | 届かないか、断られた |
| `CHAIN_BUSY` | - | 1 | 同時に進める数の上限。時間を置いて、同じ要求を出し直す |

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| すぐに答える | 規定時間内に `succeeded` |
| Genius に 5 秒かかる | 1 秒で `pending`。`assess` の結果が先に入り、`retrieve` が push で届く |
| Genius が止まっている | `retrieve` と根が `failed`。`assess` の結果は使える |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | 同じ `POST`。終わるまで答えない。口の期限は 8 秒だが、Genius を待つ間には効かない |
| 今の相手 | 計画の画面だけ |
| 変わること | 点検の結果が先に見える |
| 並べて動かす間 | 画面を替えるまで今の口を残す |

## execution.template.list

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、委託に使える Concordia の雛形を並べる |
| 口 | `GET /api/teams/{teamId}/planning/terpsichore/execution/templates` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 10000。Concordia を 1 回読む。今の期限は、読み取り 15 秒、口 60 秒で、[食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う。本文は 1 MiB まで |
| コード | `cpp/areas/plansupport/terpsichore/execution_routes.cpp:154` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |

**応答とエラー**

`templates`。Concordia の委託の雛形。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| Concordia の失敗の番号 | 断りの文 | 1 | Concordia に届かないか、断られた |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| Concordia が動いている | 200 |
| 止まっている | 失敗の番号と文。空の一覧にはしない |

## execution.preview

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、今委託すると対象になるタスクを確かめる |
| 口 | `GET /api/teams/{teamId}/planning/terpsichore/execution/preview` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う。本文は 1 MiB まで |
| コード | `cpp/areas/plansupport/terpsichore/execution_routes.cpp:155` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `projectId` (query) | 文字列 | 必須 | 1〜120 字 |

**応答とエラー**

`planRevision`、`sourceFingerprint`、`tasks:{ id, title }[]`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 409 | `対象プロジェクトの全スプリント支援計画を先に保存してください` | 0 | 計画が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 対象がある | 200 |
| 計画が無い | 409 |

## execution.manifest

| 項目 | 内容 |
|---|---|
| 目的 | Concordia が起こした委託先のセッションが、受け付けたときのままの作業の一覧を読む |
| 口 | `GET /api/teams/{teamId}/planning/terpsichore/execution/{id}/manifest` |
| 版 | 1 |
| 認証と認可 | member。委託先は、この PC の持ち主として読む |
| 副作用 | なし |
| 使う相手 | Concordia の委託先のセッション |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う。本文は 1 MiB まで |
| コード | `cpp/areas/plansupport/terpsichore/execution_routes.cpp:156` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `id` (path) | 文字列 | 必須 | 委託の ID |

**応答とエラー**

受け付けたときに固めた作業の一覧。後でタスクが変わっても変わらない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `委託が見つかりません` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ある委託 | 200。いつ読んでも同じ |
| ほかのチームの委託 | 404 |

## execution.start

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、選ばれたタスクをまとめて Concordia に委託する |
| 口 | `POST /api/teams/{teamId}/planning/terpsichore/execution` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | 委託の行を作り、Concordia に委託の実行を一つ起こす。Concordia の台帳へ知らせる。タスクは委託先が進める |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| `timeoutMs` | 14460000 (4 時間と 1 分)。`delegate` の上限 4 時間に、`resolve` 15 秒、`reserve` 5 秒、`collect` 10 秒と余裕の 30 秒。4 時間は仮の値で、Concordia の委託の定義が決まったら合わせる |
| `retainMs` | 86400000。委託は長く、翌日に読む人がいる |
| `durable` | `true` |
| `cancel` | `cooperative`。Concordia が取り消せるときだけ |
| 同時に進める数 | プロジェクトごとに 1 |
| コード | `cpp/areas/plansupport/terpsichore/execution_routes.cpp:157` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `projectId` | 文字列 | 必須 | - |
| `callName` | 文字列 | 必須 | Concordia の雛形の呼び名 |
| `planRevision`、`sourceFingerprint` | `execution.preview` の値 | 必須 | 同じ |

### チェーンの形

```text
execution.start
├─ resolve                      雛形と動かす場所を確かめる
├─ reserve    after resolve     作業の一覧を固めて、行を作る
├─ delegate   after reserve     Concordia に委託する (子のチェーン)
└─ collect    after delegate    終わったタスクと残ったタスクを数える
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 (上限) |
|---|---|---|---|---|---|---|
| `resolve` | - | 必須 | `callName:文字列` | `template-not-found` (再試行不可)、`concordia-unavailable` (再試行可) | Concordia | 計っていない (15 秒) |
| `reserve` | `resolve` | 必須 | `id:Id, taskIds:Id[]` | `plan-stale`、`already-running` (再試行不可) | 自分 | 0.1 秒 (5 秒) |
| `delegate` | `reserve` | 必須 | `runId:Id, status:文字列` | `concordia-refused`、`run-failed`、`run-cancelled` (再試行不可)。`effect` は `partial` か `unknown` | Concordia の委託の口 (子のチェーン) | 数分〜数時間 (4 時間) |
| `collect` | `delegate` | 任意 | `done:Id[], remaining:Id[]` | `store-unavailable` (再試行可) | 自分 | 0.1 秒 (10 秒) |

- 深さは、自分が 2。Concordia の子を足して 8 に収める。単位の数は、自分が 5。`delegate` に渡す `unitLimit` は 200 とする。
- `reserve` が終わるまで、外には何も起きない。`delegate` を始めた後の失敗では、委託先が変えたものが残りうる。
- `remaining` は、対象のうち `done` でないタスク。委託が `completed` でも、残っていれば人が見る。

### 応答とエラー

`execution:{ id, teamId, projectId, state, runId, createdAt, taskIds }`。`pending` の間は `data` を入れず、`reserve` の結果の `id` で見分ける。`state` は業務の状態で、`submitting`、`running`、`completed`、`failed`、`unknown`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | 値域の文 | 0 | 合わない |
| 409 | `支援計画が更新されています。…`、`タスクかスプリントが変更されています。再評価してください`、`定義と依存が揃った未着手のAIタスクがありません` | 0 | 読み直す |
| 409 | `このプロジェクトは実行中、または受付結果の確認待ちです。状態を確認してください` | 0 | 前の委託が終わっていない |
| 409 | `自律スプリントのタスクは dots が管制します` | 0 | 自律スプリントの対象 |
| 502 | `Ccの受付結果が未確定です。再送せず実行状態を確認してください` | 0 | 受け付けたか分からない。出し直さない |
| `CHAIN_BUSY` | - | 1 | 同時に進める数の上限。時間を置いて、同じ要求を出し直す |

出し直しは、同じ `idempotency` の鍵 (`terpsichore:<委託の ID>`) で Concordia が見分ける。今の実装は、答えが消えたら自分では出し直さない。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 受け付けが速く、委託がすぐ失敗する | 規定時間内に `failed`。`delegate` に理由 |
| 委託に 40 分かかる | 1 秒で `pending`。`resolve`、`reserve`、`delegate` の途中の様子が push で届く |
| Concordia が受け付けた後に答えが消える | `delegate` は `running` のまま。同じ `chain` で確かめ、二つ目は起こさない |
| 委託先が途中で失敗する | `delegate` と根が `failed`、`effect:partial`。`collect` は動き、終わらなかったタスクを返す |
| 途中で Actio が再起動する | `durable` なので、控えから Concordia を読み直して続ける |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | 同じ `POST` (202) と、`execution.read` の読み直し。画面が読みに行くまで、状態は変わらない |
| 今の相手 | 計画の画面。`/api/teams/…/execution/{id}/manifest` は委託先のセッション |
| 変わること | 終わりが push で届く。`blocked` で止まった委託が、`running` のままに見えなくなる |
| 並べて動かす間 | 画面と Concordia の委託の口の両方を替えるまで、今の口を残す。消すときは、持ち主の了承を得る |

## execution.read

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、いちばん新しい委託の様子と、残ったタスクを見る |
| 口 | `GET /api/teams/{teamId}/planning/terpsichore/execution` |
| 版 | 1 |
| 認証と認可 | チームの member か leader、または `admin` |
| 副作用 | 今は、読むと委託の行の状態を書き換える。チェーンへ変えた後は「なし」 |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う。本文は 1 MiB まで |
| コード | `cpp/areas/plansupport/terpsichore/execution_routes.cpp:158` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `projectId` (query) | 文字列 | 必須 | 1〜120 字 |

**応答とエラー**

`execution` (無ければ null)、`remoteStatus` (Concordia の状態の語)、`remainingTaskIds`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| Concordia の失敗の番号 | 断りの文 | 1 | Concordia に届かないか、断られた |

`waitMs` 1000 は、`execution.start` をチェーンにして、ここではデータベースだけを読む形にした後の値である。今は、終わっていない委託があると Concordia を最大 45 秒待つ。Concordia の `blocked` を `running` と見せる ([食い違い 1](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 委託が無い | 200、`execution:null` |
| 終わった委託 | 200。Concordia は読まない |
| 動いている委託 | 200。今は Concordia を最大 3 回、15 秒ずつ待つ |
