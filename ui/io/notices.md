# 通知 (`notices`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#notices`、メニューにある

必須パーツ:

- `notice-list`: まだ読んでいない知らせを見つけます。

## 読む

### `notices.list`

自分に届いた通知。段は `read`。使うパーツ: `notice-list`

今の口: `GET /api/m5/notifications/history`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `notifications[].body` | 文字 | 必ず |
| `notifications[].channel` | 文字 | 必ず |
| `notifications[].createdAt` | ISO 8601 の時刻 | 必ず |
| `notifications[].event` | 文字 | 必ず |
| `notifications[].id` | 文字 | 必ず |
| `notifications[].isRead` | 真偽 | 必ず |
| `notifications[].title` | 文字 | 必ず |

1 件も無い時: 「通知はありません。」

断り:

- `Authentication required`: ログインしてください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

件数の上限が無く、古い方から返る。

## 行う

### `notices.read`

通知を読んだ事にする。段は `write`。使うパーツ: `notice-list`

今の口: `POST /api/m5/notifications/:id/read`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Notification not found`: その通知は見つかりません。もう消されています。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `notices.remove`

通知を消す。段は `human`。行う前に確かめる。使うパーツ: `notice-list`

今の口: `DELETE /api/m5/notifications/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Notification not found`: その通知は見つかりません。もう消されています。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 移る先

`#notice-templates`、`#notices`、`#webhooks`
