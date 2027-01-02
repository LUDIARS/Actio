# 会話を読むチャンネル (`chat-logs`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#chat-logs`

受け取る値 (`#chat-logs?名前=値`): `team`

必須パーツ:

- `team-pick`: どのチームの物かを決めます。
- `chat-channel-list`: 読むチャンネルを選び、AI を議論に加えるかを決めます。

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

チームのチャットのつなぎ先、受付、送った物の様子。段は `read`。使うパーツ: `chat-channel-list`

今の口: `GET /api/teams/:teamId/chat/state`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `canManage` | 真偽 | 必ず |
| `channels[].id` | 文字 | 必ず |
| `channels[].parentId` | 文字 (空あり) | 無い時がある |
| `discussionSettings[].channelId` | 文字 | 必ず |
| `discussionSettings[].enabled` | 真偽 | 必ず |
| `discussionSettings[].revision` | 整数 | 必ず |

1 件も無い時: 「つないだチャンネルはありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `人間のログインで操作してください`: ログインした人だけが行えます。
- `入力内容を確認してください`: 入力内容を確認してください。
- `チャット処理を完了できませんでした`: チャットの処理を終えられませんでした。少し待って、もう一度試してください。

## 行う

### `chat.join-discussion`

チャンネルの議論に AI を加えるか、外す。段は `human`。行う前に確かめる。使うパーツ: `chat-channel-list`

今の口: `PUT /api/teams/:teamId/chat/discussion/:channel`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `channel` | 文字 | 必須 | `{channelId}`、`{id}` |
| `enabled` | 真偽 | 必須 | `false`、`true` |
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
- `管理対象のチャンネルを選択してください`: 管理対象のチャンネルを選択してください。
- `Diが未設定です。議論参加を有効にできません`: 議論を判断する仕組みが設定されていないので、加えられません。

## 移る先

`#chat-log`、`#chat-logs`、`#hub-plan`、`#intakes`
