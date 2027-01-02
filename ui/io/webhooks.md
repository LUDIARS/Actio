# 通知を送る先 (`webhooks`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#webhooks`

必須パーツ:

- `webhook-list`: 外へ届いているか、止まっていないかを見ます。

## 読む

### `webhooks.list`

通知を送る先。段は `read`。使うパーツ: `webhook-list`

今の口: `GET /api/m5/webhooks`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `webhooks[].events` | 文字の並び | 必ず |
| `webhooks[].failCount` | 整数 | 必ず |
| `webhooks[].id` | 文字 | 必ず |
| `webhooks[].isActive` | 真偽 | 必ず |
| `webhooks[].lastDeliveredAt` | ISO 8601 の時刻 (空あり) | 無い時がある |
| `webhooks[].url` | 文字 | 必ず |

1 件も無い時: 「送る先はまだありません。」

断り:

- `Authentication required`: ログインしてください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 行う

### `webhooks.remove`

通知を送る先を消す。段は `human`。行う前に確かめる。使うパーツ: `webhook-list`

今の口: `DELETE /api/m5/webhooks/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Webhook not found`: その送り先は見つかりません。もう消されています。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 移る先

`#notice-templates`、`#notices`、`#webhooks`、`/notifications?tab=webhooks`、`/notifications?tab=webhooks&open=new`
