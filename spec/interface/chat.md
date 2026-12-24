---
title: チャットの受付の API
type: interface
service: actio
domain: task-chat
status: draft
updated: 2026-12-25
---

# チャットの受付の API

Discord と Slack の投稿をバックログの受付に取り込む設定と、確認の口。失敗の理由が決まっていないものは、すべて 503 と `チャット処理を完了できませんでした` になる。本文は 160 KB まで。

認証、大きさの上限、共通のエラー、書き方の決まりは [一覧](./README.md) にある。下の `error` には、共通のエラーを書かない。

## chat.local-team.create

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、Concordia に無いチームを作る |
| 口 | `POST /api/teams/chat/local-team` |
| 版 | 1 |
| 認証と認可 | 人のログイン |
| 副作用 | チームと、作った人を leader とするメンバーの行を作る |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/chat/routes.cpp:260` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `name` | 文字列 | 必須 | 1〜200 字 |

**応答とエラー**

201。`id`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `入力内容を確認してください` | 0 | 値域に合わない。知らない項目も不可 |
| 403 | `人間のログインが必要です` | 0 | 匿名かサービス |
| 503 | `チャット処理を完了できませんでした` | 1 | データベースか、つなぎ先の失敗。理由は出ない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 名前を渡す | 201 |
| 同じ要求を二度出す | 二つできる |

## chat.local-project.create

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、Concordia に無いプロジェクトを作る |
| 口 | `POST /api/teams/chat/local-project` |
| 版 | 1 |
| 認証と認可 | 所属先のすべてのチームの leader |
| 副作用 | プロジェクトの行を作る。符号の頭に `local:` を付ける |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/chat/routes.cpp:261` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `code` | 文字列 | 必須 | 英数字と `_` `-`、1〜60 字 |
| `name` | 文字列 | 必須 | 1〜200 字 |
| `teamIds` | 文字列の配列 | 必須 | 1〜100 件 |

**応答とエラー**

201。`code`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `入力内容を確認してください` | 0 | 値域に合わない。知らない項目も不可 |
| 403 | `人間のログインが必要です`、`所属先すべてのチームのリーダー権限が必要です` | 0 | 権限が無い |
| 409 | `同じコードのプロジェクトが存在します` | 0 | ある |
| 503 | `チャット処理を完了できませんでした` | 1 | データベースか、つなぎ先の失敗。理由は出ない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 新しい符号 | 201 |
| 二度目 | 409 |

## chat.state.read

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、つなぎ先、受付、配送の様子を一度に読む |
| 口 | `GET /api/teams/{teamId}/chat/state` |
| 版 | 1 |
| 認証と認可 | チームの member か leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/chat/routes.cpp:262` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |

**応答とエラー**

`mode`、`connections`、`intakes`、`surfaces`、`channels`、`discussionSettings`、`health`、`discussionHealth`、`outbox:{ id, state, kind, error }[]` (送れていないもの)、`canManage`、`diConfigured`。それぞれ新しい順に 200 件まで。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 503 | `チャット処理を完了できませんでした` | 1 | データベースか、つなぎ先の失敗。理由は出ない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| つなぎ先がある | 200 |
| 閲覧の権限を確かめられない | `intakes` と `channels` は空 |

## chat.log.read

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、受け取った会話を 50 件ずつ読む |
| 口 | `GET /api/teams/{teamId}/chat/logs/{channel}` |
| 版 | 1 |
| 認証と認可 | チームの member か leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/chat/routes.cpp:263` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `channel` (path) | 文字列 | 必須 | チャンネルの ID |
| `q` (query) | 文字列 | 任意 | 200 字まで |
| `offset` (query) | 整数 | 任意 | 0 以上 |

**応答とエラー**

`messages` (50 件まで)、`total`、`cursor`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `入力内容を確認してください` | 0 | 値域に合わない。知らない項目も不可 |
| 403 | `接続先の閲覧権限を再確認するまでログを表示できません` | 1 | 権限を確かめている間 |
| 404 | `ログがありません` | 0 | 無い |
| 503 | `チャット処理を完了できませんでした` | 1 | データベースか、つなぎ先の失敗。理由は出ない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 80 件ある | 50 件と `total:80` |
| `offset=-1` | 400 |

## chat.connection.save

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、チームのつなぎ先を決め、動かすか止める |
| 口 | `PUT /api/teams/{teamId}/chat/connection` |
| 版 | 1 |
| 認証と認可 | 人のログインの leader か `admin`。初めてのつなぎ先と、Bot、場所の変更は、この PC の持ち主か `admin` (チャットの管理者) |
| 副作用 | つなぎ先の設定を書く。`enabled:true` なら、受付と配送が始まる |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| `timeoutMs` | 80000。60 秒、10 秒に、余裕の 10 秒 |
| `retainMs` | 3600000 |
| `durable` | `true` |
| `cancel` | `cooperative`。`save` を始めたら最後まで進める |
| 同時に進める数 | チームごとに 1 |
| コード | `cpp/areas/chat/routes.cpp:265` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `revision` | 整数 | 必須 | 読んだときの版。新しいつなぎ先は 0 |
| `connection.platform` | 文字列 | 必須 | `discord` か `slack` |
| `connection.workspaceId`、`connection.backlogChannelId` | 文字列 | 必須 | 1〜200 字。Discord は 5〜25 桁の数字 |
| `connection.categoryId`、`connection.archiveCategoryId` | 文字列 | 任意 | 同じ |
| `connection.tokenRef` | 文字列 | 任意 | `ACTIO_DISCORD_` で始まる設定の名前。鍵そのものではない |
| `connection.dailyAt` | 文字列 | 任意 | HH:MM。既定 09:00 |
| `connection.timezone` | 文字列 | 任意 | 既定 `Asia/Tokyo` |
| `connection.enabled`、`connection.joinDiscussion` | 真偽 | 任意 | 既定 `false` |

### チェーンの形

```text
chat.connection.save
├─ check                 つなぎ先に書けるかを、相手に確かめる
└─ save    after check   設定を書く
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 (上限) |
|---|---|---|---|---|---|---|
| `check` | - | 必須 | なし。確かめたことだけ | `destination-invalid`、`permission-missing` (再試行不可)、`provider-unavailable` (再試行可) | Discord か Slack。または Concordia の中継 | 計っていない (60 秒) |
| `save` | `check` | 必須 | `revision:整数` | `revision-changed` (再試行不可)、`delivery-running` (再試行可) | 自分 | 0.1 秒 (10 秒) |

- 深さは 2、単位の数は 3。
- `enabled` が `false` なら、`check` は `skipped` にする。

### 応答とエラー

保存したつなぎ先 (`revision` が 1 増える)。`pending` の間は `data` を入れない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `入力内容を確認してください` | 0 | 値域に合わない。知らない項目も不可 |
| 403 | `人間のログインで操作してください`、`Forbidden` | 0 | 権限が無い |
| 403 | `初回接続とBot・接続先の設定は管理者が行ってください` | 0 | leader が場所を変えようとした |
| 409 | `内容が更新されています。再読み込みして確認してください`、`このチャンネルは別チームへ接続済みです`、`チームの接続先はDiscordまたはSlackの一方です。…` | 0 | 読み直す |
| 503 | `チャット処理を完了できませんでした` | 1 | データベースか、つなぎ先の失敗。理由は出ない |
| `CHAIN_BUSY` | - | 1 | 同時に進める数の上限。時間を置いて、同じ要求を出し直す |

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| `enabled:false` | `check` は `skipped`。規定時間内に `succeeded` |
| Discord の確認に 6 秒かかる | 1 秒で `pending`。終わりが push で届く |
| Bot に権限が無い | `check` と根が `failed`。設定は変わらない |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | 同じ `PUT`。終わるまで答えない。口の期限は 4 分。Discord は 1 回 20 秒を最大 4 回、Concordia の中継は 1 回 35 秒 |
| 今の相手 | 計画の画面だけ |
| 変わること | 理由が 503 の一文ではなく、`check` の `error.kind` で分かる |
| 並べて動かす間 | 画面を替えるまで今の口を残す |

## chat.destination.change

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、止めてあるつなぎ先の場所を変える |
| 口 | `PUT /api/teams/{teamId}/chat/destination` |
| 版 | 1 |
| 認証と認可 | この PC の持ち主か `admin` (チャットの管理者) |
| 副作用 | つなぎ先の場所を書き換える。前の場所への送り待ちはやめる |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| `timeoutMs` | 80000。60 秒、10 秒に、余裕の 10 秒 |
| `retainMs` | 3600000 |
| `durable` | `true` |
| `cancel` | `cooperative`。`save` を始めたら最後まで進める |
| 同時に進める数 | チームごとに 1 |
| コード | `cpp/areas/chat/routes.cpp:266` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `revision` | 整数 | 必須 | 読んだときの版。新しいつなぎ先は 0 |
| `connection.platform` | 文字列 | 必須 | `discord` か `slack` |
| `connection.workspaceId`、`connection.backlogChannelId` | 文字列 | 必須 | 1〜200 字。Discord は 5〜25 桁の数字 |
| `connection.categoryId`、`connection.archiveCategoryId` | 文字列 | 任意 | 同じ |
| `connection.tokenRef` | 文字列 | 任意 | `ACTIO_DISCORD_` で始まる設定の名前。鍵そのものではない |
| `connection.dailyAt` | 文字列 | 任意 | HH:MM。既定 09:00 |
| `connection.timezone` | 文字列 | 任意 | 既定 `Asia/Tokyo` |
| `connection.enabled`、`connection.joinDiscussion` | 真偽 | 任意 | 既定 `false` |
| `connection.enabled` | 真偽 | 必須 | `false` だけ |

### チェーンの形

```text
chat.destination.change
├─ check                 つなぎ先に書けるかを、相手に確かめる
└─ save    after check   設定を書く
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 (上限) |
|---|---|---|---|---|---|---|
| `check` | - | 必須 | なし。確かめたことだけ | `destination-invalid`、`permission-missing` (再試行不可)、`provider-unavailable` (再試行可) | Discord か Slack。または Concordia の中継 | 計っていない (60 秒) |
| `save` | `check` | 必須 | `revision:整数` | `revision-changed` (再試行不可)、`delivery-running` (再試行可) | 自分 | 0.1 秒 (10 秒) |

- 深さは 2、単位の数は 3。
- いつも `check` を行う。

### 応答とエラー

保存したつなぎ先 (`revision` が 1 増える)。`pending` の間は `data` を入れない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `入力内容を確認してください` | 0 | 値域に合わない。知らない項目も不可 |
| 403 | `人間のログインで操作してください`、`Forbidden` | 0 | 権限が無い |
| 400 | `停止状態で投稿先を変更してください` | 0 | `enabled:true` を渡した |
| 403 | `投稿先の変更は管理者が行ってください` | 0 | leader が呼んだ |
| 409 | `既存の接続を先に停止してください`、`配送処理中です。停止したまま少し待って再試行してください`、`内容が更新されています。再読み込みして確認してください` | 1 | 止めてから、少し待つ |
| 503 | `チャット処理を完了できませんでした` | 1 | データベースか、つなぎ先の失敗。理由は出ない |
| `CHAIN_BUSY` | - | 1 | 同時に進める数の上限。時間を置いて、同じ要求を出し直す |

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 止めてあるつなぎ先 | 規定時間内か、`pending` の後に `succeeded` |
| Discord の確認に 6 秒かかる | 1 秒で `pending`。終わりが push で届く |
| 配送の途中 | `save` が `delivery-running` で `failed`。場所は変わらない |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | 同じ `PUT`。終わるまで答えない。口の期限は 4 分。Discord は 1 回 20 秒を最大 4 回、Concordia の中継は 1 回 35 秒 |
| 今の相手 | 計画の画面だけ |
| 変わること | 理由が 503 の一文ではなく、`check` の `error.kind` で分かる |
| 並べて動かす間 | 画面を替えるまで今の口を残す |

## chat.command.register

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 管理者の画面が、独立した Discord の Bot に、受付のコマンドを登録する |
| 口 | `POST /api/teams/{teamId}/chat/commands` |
| 版 | 1 |
| 認証と認可 | この PC の持ち主か `admin` (チャットの管理者)。Discord へ直接つなぐ配置だけ |
| 副作用 | Discord 側のコマンドを作るか書き換える |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| `timeoutMs` | 90000。20 秒、60 秒に、余裕の 10 秒 |
| `retainMs` | 3600000 |
| `durable` | `true` |
| `cancel` | `none` |
| 同時に進める数 | チームごとに 1 |
| コード | `cpp/areas/chat/routes.cpp:264` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |

### チェーンの形

```text
chat.command.register
├─ check                    Bot と、答える口の場所を確かめる
└─ register   after check   コマンドを一つずつ登録する
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 (上限) |
|---|---|---|---|---|---|---|
| `check` | - | 必須 | なし。確かめたことだけ | `endpoint-mismatch` (再試行不可)、`provider-unavailable` (再試行可) | Discord | 計っていない (20 秒) |
| `register` | `check` | 必須 | `registered:整数` | `provider-unavailable` (再試行可)。`effect` は `partial` | Discord | 計っていない (60 秒) |

- 深さは 2、単位の数は 3。コマンドごとには単位を作らない。

### 応答とエラー

`registered:true`、`interactionPath`。`pending` の間は `data` を入れない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `BotのPUBLIC_KEYとInteractions Endpointを設定してください`、`Developer PortalのInteractions Endpointをこのチーム用に設定してください` | 0 | Discord 側の設定が足りない |
| 403 | `人間のログインで操作してください`、`Forbidden` | 0 | 権限が無い |
| 403 | `独立Discord Botの管理者が登録してください` | 0 | 配置か権限が違う |
| 503 | `チャット処理を完了できませんでした` | 1 | データベースか、つなぎ先の失敗。理由は出ない |
| `CHAIN_BUSY` | - | 1 | 同時に進める数の上限。時間を置いて、同じ要求を出し直す |

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| Discord がすぐ答える | 規定時間内に `succeeded` |
| 全部で 4 秒かかる | 1 秒で `pending`。登録できた数が増え、終わりが push で届く |
| 二つ目のコマンドで Discord が失敗する | `register` と根が `failed`、`effect:partial`。出し直すと同じコマンドを上書きする |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | 同じ `POST`。終わるまで答えない。口の期限は 4 分 |
| 今の相手 | 計画の画面だけ |
| 変わること | 途中で止まった所が分かる |
| 並べて動かす間 | 画面を替えるまで今の口を残す |

## chat.discussion.set

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、チャンネルごとに Discutere の議論への参加を切り替える |
| 口 | `PUT /api/teams/{teamId}/chat/discussion/{channel}` |
| 版 | 1 |
| 認証と認可 | 人のログインの leader か `admin` |
| 副作用 | 設定を書き、`revision` を 1 増やす |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/chat/routes.cpp:267` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `channel` (path) | 文字列 | 必須 | チャンネルの ID |
| `revision` | 整数 | 必須 | 読んだときの版 |
| `enabled` | 真偽 | 必須 | - |

**応答とエラー**

`channelId`、`enabled`、`revision`、`enabledAt`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `入力内容を確認してください` | 0 | 値域に合わない。知らない項目も不可 |
| 403 | `人間のログインで操作してください`、`Forbidden` | 0 | 権限が無い |
| 404 | `管理対象のチャンネルを選択してください` | 0 | 無い |
| 409 | `内容が更新されています。再読み込みして確認してください` | 0 | 読み直す |
| 503 | `Diが未設定です。議論参加を有効にできません` | 0 | 設定が無い |
| 503 | `チャット処理を完了できませんでした` | 1 | データベースか、つなぎ先の失敗。理由は出ない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 読んだままの版 | 200 |
| 古い版 | 409 |

## chat.intake.confirm

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、確かめた受付をバックログのタスクにする |
| 口 | `POST /api/teams/{teamId}/chat/intakes/{id}/confirm` |
| 版 | 1 |
| 認証と認可 | 人のログインの leader か `admin` |
| 副作用 | タスクを作り、受付を確定する。チャットへの返事を積む |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/chat/routes.cpp:268` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `id` (path) | 文字列 | 必須 | 受付の ID |
| `revision` | 整数 | 必須 | 読んだときの版。1 以上 |
| `title` | 文字列 | 必須 | 1〜200 字 |
| `purpose`、`reviewNote` | 文字列 | 必須 | 1〜4,000 字 |
| `change` | 文字列 | 必須 | 1〜12,000 字 |
| `acceptance` | 文字列の配列 | 必須 | 1〜30 件、各 1〜1,000 字 |
| `projectId`、`assigneeId` | 文字列か null | 必須 | - |
| `deadline` | 日時か null | 必須 | UTC の ISO 8601 (`Z`) |

**応答とエラー**

`taskId`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `入力内容を確認してください` | 0 | 値域に合わない。知らない項目も不可 |
| 403 | `人間のログインで操作してください`、`Forbidden` | 0 | 権限が無い |
| 400 | `担当者がチームに所属していません`、`プロジェクトがチームに所属していません` | 0 | 選び直す |
| 403 | `確定にはチームリーダー権限が必要です` | 0 | 権限が無い |
| 404 | `受付が見つかりません` | 0 | 無い |
| 409 | `内容が更新されています。再読み込みして確認してください`、`元投稿が削除されています。…` | 0 | 読み直す |
| 503 | `チャット処理を完了できませんでした` | 1 | データベースか、つなぎ先の失敗。理由は出ない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 読んだままの版 | 200 |
| 同じ要求を二度出す | 二度目は 409。タスクは一つ |

## chat.outbox.retry

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、届いたか分からない送信を、人が相手側を確かめたうえで送り直す |
| 口 | `POST /api/teams/{teamId}/chat/outbox/{id}/retry` |
| 版 | 1 |
| 認証と認可 | 人のログインの leader か `admin` |
| 副作用 | 送り待ちに戻す。だれが、なぜ戻したかを残す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/chat/routes.cpp:269` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `id` (path) | 文字列 | 必須 | 送信の ID |
| `expectedState` | 文字列 | 必須 | `unknown` か `failed` |
| `checkedExternalState` | 真偽 | 必須 | `true` だけ。相手側を見たという申告 |
| `reason` | 文字列 | 必須 | 1〜2,000 字 |

**応答とエラー**

`queued:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `入力内容を確認してください` | 0 | 値域に合わない。知らない項目も不可 |
| 403 | `人間のログインで操作してください`、`Forbidden` | 0 | 権限が無い |
| 409 | `配送状態が変わりました。再読み込みしてください`、`議論の発言案は再送しません。…` | 0 | 読み直す |
| 503 | `チャット処理を完了できませんでした` | 1 | データベースか、つなぎ先の失敗。理由は出ない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `failed` の送信 | 200 |
| その間に送れていた | 409。二重には送らない |

## chat.command.admit

| 項目 | 内容 |
|---|---|
| 目的 | Concordia が、Discord のコマンドに答える前に、そのチャンネルが受付かを確かめる |
| 口 | `POST /api/chat/commands/access` |
| 版 | 1 |
| 認証と認可 | `Authorization: Bearer` で渡す共有の秘密。Concordia を通す配置だけ |
| 副作用 | なし |
| 使う相手 | `Concordia` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う。本文は 64 KB まで |
| コード | `cpp/areas/chat/command_routes.cpp:69` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `guildId`、`channelId` | 文字列 | 必須 | この二つだけ |

**応答とエラー**

`allowed:真偽`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `invalid_request` | 0 | 項目が違う |
| 401 | `unauthorized` | 0 | 秘密が違うか、配置が違う |
| 503 | `command_unavailable` | 1 | データベースの失敗か、本文が 64 KB を超えた |

Concordia は 5 秒で打ち切るが、口の期限は 8 秒で、待ちの長さが逆である ([食い違い 1](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 受付のチャンネル | `allowed:true` |
| ほかのチャンネル | `allowed:false` |
| 秘密が違う | 401 |

## chat.discord.interact

| 項目 | 内容 |
|---|---|
| 目的 | Discord が、独立した Bot のコマンドの入力を渡す |
| 口 | `POST /api/chat/commands/discord/{team}/interactions` |
| 版 | 1 |
| 認証と認可 | Discord の Ed25519 の署名 (`X-Signature-Ed25519`、`X-Signature-Timestamp`) |
| 副作用 | なし。返す文だけを作る |
| 使う相手 | `Discord` |
| `waitMs` | 1000。Discord は 3 秒で打ち切る |
| 同時に進める数 | 全体の上限に従う。本文は 64 KB まで |
| コード | `cpp/areas/chat/command_routes.cpp:70` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `team` (path) | 文字列 | 必須 | チームの ID |
| 本文 | Discord の Interaction | 必須 | Discord の定義に従う |

**応答とエラー**

Discord の Interaction の応答。種別 1 には `{ type:1 }`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401 | `unauthorized` | 0 | 署名が違うか古い |
| 404 | `disabled` | 0 | 独立した Bot を使わない配置 |
| 503 | `command_unavailable` | 1 | 失敗か、本文が 64 KB を超えた |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 正しい署名の種別 1 | 200、`type:1` |
| 署名が違う | 401 |
| 別のチャンネル | 200。使えないという本人だけの文 |
