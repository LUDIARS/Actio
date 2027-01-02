# 送る物の様子 (`chat-deliveries`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

チャットへの投稿と、スプリントごとの会話の場所の様子です。

開く所: `#chat-deliveries`

受け取る値 (`#chat-deliveries?名前=値`): `team`

必須パーツ:

- `team-pick`: どのチームの物かを決めます。
- `chat-delivery-list`: 届かなかった投稿を、確かめてから送り直します。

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

チームのチャットのつなぎ先、受付、送った物の様子。段は `read`。使うパーツ: `chat-delivery-list`、`chat-surface-list`

今の口: `GET /api/teams/:teamId/chat/state`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `canManage` | 真偽 | 必ず |
| `outbox[].error` | 文字 (空あり) | 無い時がある |
| `outbox[].id` | 文字 | 必ず |
| `outbox[].kind` | 文字 | 必ず |
| `outbox[].state` | `queued` `sending` `unknown` `failed` | 必ず |
| `surfaces[].lastError` | 文字 (空あり) | 無い時がある |
| `surfaces[].logCaughtUp` | 真偽 | 必ず |
| `surfaces[].sprintId` | 文字 | 必ず |
| `surfaces[].state` | `pending` `active` `archive_pending` `archived` | 必ず |

1 件も無い時: 「待っている物はありません。」、「まだありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `人間のログインで操作してください`: ログインした人だけが行えます。
- `入力内容を確認してください`: 入力内容を確認してください。
- `チャット処理を完了できませんでした`: チャットの処理を終えられませんでした。少し待って、もう一度試してください。

## 行う

### `chat.retry-delivery`

届いたか分からない投稿を、もう一度送ってよいと決める。段は `human`。行う前に確かめる。使うパーツ: `chat-delivery-list`

今の口: `POST /api/teams/:teamId/chat/outbox/:id/retry`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `checkedExternalState` | 真偽 | 必須 | 入力欄「チャットの側を見て、もう一度送る必要があると判断した」 |
| `reason` | 文字、2000 文字まで | 必須 | 入力欄「見た事と、送る訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `delivery` | 文字 | 必須 | `{id}` |
| `expectedState` | `unknown` `failed` | 必須 | `{state}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `人間のログインで操作してください`: ログインした人だけが行えます。
- `入力内容を確認してください`: 入力内容を確認してください。
- `チャット処理を完了できませんでした`: チャットの処理を終えられませんでした。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `配送状態が変わりました。再読み込みしてください`: 様子が変わりました。読み直してください。
- `議論の発言案は再送しません。新しい会話で再判断します`: 議論での発言は送り直しません。新しい会話で、改めて決めます。

## 移る先

`#chat-deliveries`、`#hub-plan`
