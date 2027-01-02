# 会話の記録 (`chat-log`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#chat-log`

受け取る値 (`#chat-log?名前=値`): `team`、`channel`

必須パーツ:

- `chat-log`: 決まった訳を、もとの会話で確かめます。

## 読む

### `chat.log`

チャンネルの会話の記録を 50 件ずつ。段は `read`。使うパーツ: `chat-log`

今の口: `GET /api/teams/:teamId/chat/logs/:channel`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `channel` | 文字 | 必須 | `{$props.channel}` |
| `q` | 文字、200 文字まで | 任意 | `{$state.q}` |
| `offset` | 整数 | 任意 | `{$state.from\|num}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `cursor.complete` | 真偽 | 無い時がある |
| `messages[].attachments[].name` | 文字 | 必ず |
| `messages[].attachments[].url` | 文字 | 必ず |
| `messages[].bot` | 真偽 | 必ず |
| `messages[].content` | 文字 | 必ず |
| `messages[].deleted` | 真偽 | 必ず |
| `messages[].editedAt` | ISO 8601 の時刻 (空あり) | 無い時がある |
| `messages[].id` | 文字 | 必ず |
| `messages[].occurredAt` | ISO 8601 の時刻 | 必ず |
| `messages[].parentId` | 文字 (空あり) | 無い時がある |
| `messages[].url` | 文字 | 必ず |
| `total` | 整数 | 必ず |

1 件も無い時: 「会話はありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `人間のログインで操作してください`: ログインした人だけが行えます。
- `入力内容を確認してください`: 入力内容を確認してください。
- `チャット処理を完了できませんでした`: チャットの処理を終えられませんでした。少し待って、もう一度試してください。
- `接続先の閲覧権限を再確認するまでログを表示できません`: チャンネルを見てよいかを確かめ直しているので、まだ読めません。
- `ログがありません`: このチャンネルの記録はありません。

## 移る先

`#chat-logs`
