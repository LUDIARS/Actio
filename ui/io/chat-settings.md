# チャットのつなぎ先 (`chat-settings`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#chat-settings`

受け取る値 (`#chat-settings?名前=値`): `team`

必須パーツ:

- `team-pick`: どのチームの物かを決めます。
- `chat-connection`: どのチャンネルで頼みを受けるかを決めます。

## 読む

### `teams.list`

自分が入っているチームと、そこでの役割。段は `read`。使うパーツ: `team-pick`

今の口: `GET /api/teams`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `teams` | 並び | 必ず |
| `teams[].id` | 文字 | 必ず |
| `teams[].name` | 文字 (空あり) | 無い時がある |
| `teams[].role` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `chat.show`

チームのチャットのつなぎ先、受付、送った物の様子。段は `read`。使うパーツ: `chat-commands`、`chat-connection`、`chat-project-new`

今の口: `GET /api/teams/:teamId/chat/state`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `canManage` | 真偽 | 必ず |
| `connections` | 並び | 必ず |
| `connections[].archiveCategoryId` | 文字 (空あり) | 無い時がある |
| `connections[].backlogChannelId` | 文字 | 必ず |
| `connections[].categoryId` | 文字 (空あり) | 無い時がある |
| `connections[].dailyAt` | 文字 | 必ず |
| `connections[].enabled` | 真偽 | 必ず |
| `connections[].platform` | `discord` `slack` | 必ず |
| `connections[].revision` | 整数 | 必ず |
| `connections[].timezone` | 文字 | 必ず |
| `connections[].tokenRef` | 文字 (空あり) | 無い時がある |
| `connections[].workspaceId` | 文字 | 必ず |
| `diConfigured` | 真偽 | 必ず |
| `discussionHealth[].at` | ISO 8601 の時刻 | 必ず |
| `discussionHealth[].error` | 文字 (空あり) | 無い時がある |
| `health[].at` | ISO 8601 の時刻 | 必ず |
| `health[].error` | 文字 (空あり) | 無い時がある |
| `mode` | `discord` `concordia` | 必ず |

1 件も無い時: 「つなぎ先はまだありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `人間のログインで操作してください`: ログインした人だけが行えます。
- `入力内容を確認してください`: 入力内容を確認してください。
- `チャット処理を完了できませんでした`: チャットの処理を終えられませんでした。少し待って、もう一度試してください。

## 行う

### `chat.save-connection`

チームのチャットのつなぎ先を保存する。段は `human`。行う前に確かめる。使うパーツ: `chat-connection`

今の口: `PUT /api/teams/:teamId/chat/connection`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `platform` | `discord` `slack` | 必須 | 入力欄「相手」 |
| `workspaceId` | 文字、200 文字まで | 必須 | 入力欄「サーバーかワークスペースの ID」 |
| `backlogChannelId` | 文字、200 文字まで | 必須 | 入力欄「受付のチャンネルの ID」 |
| `categoryId` | 文字、200 文字まで | 任意 | 入力欄「チャンネルを作る所の ID」 |
| `archiveCategoryId` | 文字、200 文字まで | 任意 | 入力欄「しまう所の ID」 |
| `tokenRef` | 文字、200 文字まで | 任意 | 入力欄「ボットの鍵を置いた所の名前」 |
| `dailyAt` | 文字、5 文字まで | 必須 | 入力欄「朝のまとめの時刻」 |
| `timezone` | 文字、64 文字まで | 必須 | 入力欄「時刻の地域」 |
| `enabled` | 真偽 | 必須 | 入力欄「受付と投稿を動かす」、`{$input.enabled}` |
| `team` | 文字 | 必須 | `{$props.team}` |
| `revision` | 整数 | 必須 | `{revision}`、`0` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `人間のログインで操作してください`: ログインした人だけが行えます。
- `入力内容を確認してください`: 入力内容を確認してください。
- `チャット処理を完了できませんでした`: チャットの処理を終えられませんでした。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `内容が更新されています。再読み込みして確認してください`: 内容が更新されています。読み直してください。
- `初回接続とBot・接続先の設定は管理者が行ってください`: 初めてつなぐ事と、つなぎ先を変える事は、管理者だけが行えます。
- `チームの接続先はDiscordまたはSlackの一方です。履歴を維持する移行が必要です`: 1 つのチームがつなげるのは、Discord か Slack の 1 つだけです。
- `このチャンネルは別チームへ接続済みです`: このチャンネルは別チームへ接続済みです。
- `履歴を保護するため通常の設定保存では接続先を変更できません。停止して投稿先変更を使用してください`: 会話の記録を守るため、ここではつなぎ先を変えられません。

画面の口は、平らな入力を受けて、今の口の形に組み直す。 今の口は { revision, connection: { … } } を受ける。tokenRef は鍵の値ではなく、鍵を置いた所の名前。joinDiscussion は、いつも false で渡す (今の画面と同じ)。

### `chat.register-commands`

Discord にコマンドを登録する。段は `human`。行う前に確かめる。使うパーツ: `chat-commands`

今の口: `POST /api/teams/:teamId/chat/commands`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `人間のログインで操作してください`: ログインした人だけが行えます。
- `入力内容を確認してください`: 入力内容を確認してください。
- `チャット処理を完了できませんでした`: チャットの処理を終えられませんでした。少し待って、もう一度試してください。
- `独立Discord Botの管理者が登録してください`: コマンドを登録できるのは、ボットを動かしている管理者だけです。
- `BotのPUBLIC_KEYとInteractions Endpointを設定してください`: Discord の公開鍵と、応答の送り先を、先に設定してください。
- `Developer PortalのInteractions Endpointをこのチーム用に設定してください`: Discord の開発者の画面で、応答の送り先をこのチームの物にしてください。

### `chat.create-project`

このチームのプロジェクトを作る。段は `human`。行う前に確かめる。使うパーツ: `chat-project-new`

今の口: `POST /api/teams/chat/local-project`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `code` | 文字、64 文字まで | 必須 | 入力欄「コード」 |
| `name` | 文字、200 文字まで | 必須 | 入力欄「名前」 |
| `team` | 文字 | 必須 | `{$props.team}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `人間のログインが必要です`: ログインした人だけが行えます。
- `入力内容を確認してください`: 入力内容を確認してください。
- `チャット処理を完了できませんでした`: チャットの処理を終えられませんでした。少し待って、もう一度試してください。
- `同じコードのプロジェクトが存在します`: 同じコードのプロジェクトが存在します。
- `所属先すべてのチームのリーダー権限が必要です`: 作れるのは、チームのリーダーだけです。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

今の口は teamIds (並び) を受ける。画面の口が、いまのチーム 1 つを並びにして渡す。

### `chat.create-team`

Actio だけで持つチームを作る。段は `human`。行う前に確かめる。使うパーツ: `chat-team-new`

今の口: `POST /api/teams/chat/local-team`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `name` | 文字、200 文字まで | 必須 | 入力欄「チームの名前」 |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `人間のログインが必要です`: ログインした人だけが行えます。
- `入力内容を確認してください`: 入力内容を確認してください。
- `チャット処理を完了できませんでした`: チャットの処理を終えられませんでした。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 移る先

`#chat-settings`、`#hub-plan`、`#intakes`
