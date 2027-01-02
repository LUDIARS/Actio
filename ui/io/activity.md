# 操作の記録 (`activity`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#activity`

必須パーツ:

- `activity-list`: だれがいつデータを変えたかを調べます。

## 読む

### `activity.list`

だれがデータを変えたかの記録。段は `read`。使うパーツ: `activity-list`

今の口: `GET /api/admin/activity-logs`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `limit` | 整数 | 任意 | `50` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `logs[].action` | 文字 | 必ず |
| `logs[].detail` | 文字 | 必ず |
| `logs[].timestamp` | ISO 8601 の時刻 | 必ず |
| `logs[].userName` | 文字 | 必ず |

1 件も無い時: 「記録はまだありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。

新しい順。1 件を見分ける ID は無い。

## 移る先

`#hub-admin`
