# チャットの受付 (`intakes`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

チャットで頼まれた事を、人が確かめてからバックログに入れます。

開く所: `#intakes`

受け取る値 (`#intakes?名前=値`): `team`

必須パーツ:

- `team-pick`: どのチームの物かを決めます。
- `intake-list`: 確かめを待っている頼みを見つけます。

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

チームのチャットのつなぎ先、受付、送った物の様子。段は `read`。使うパーツ: `intake-list`

今の口: `GET /api/teams/:teamId/chat/state`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `intakes[].content` | 文字 | 必ず |
| `intakes[].id` | 文字 | 必ず |
| `intakes[].review.title` | 文字 | 無い時がある |
| `intakes[].sourceDeleted` | 真偽 | 必ず |
| `intakes[].state` | `checking` `needs_review` `needs_information` `registered` | 必ず |

1 件も無い時: 「この状態の受付はありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `人間のログインで操作してください`: ログインした人だけが行えます。
- `入力内容を確認してください`: 入力内容を確認してください。
- `チャット処理を完了できませんでした`: チャットの処理を終えられませんでした。少し待って、もう一度試してください。

## 移る先

`#chat-logs`、`#chat-settings`、`#hub-plan`、`#intake`、`#intakes`
