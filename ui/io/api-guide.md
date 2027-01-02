# 外のアプリから使える口 (`api-guide`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#api-guide`

必須パーツ:

- `api-guide`: つなぐアプリが、どこを呼べばよいかを知ります。

## 読む

### `api-guide.show`

外のアプリから使える口の説明。段は `read`。使うパーツ: `api-guide`

今の口: `GET /api/external/docs`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `description` | 文字 | 必ず |
| `modules.calendar.basePath` | 文字 | 必ず |
| `modules.calendar.description` | 文字 | 必ず |
| `modules.calendar.endpoints[].description` | 文字 | 必ず |
| `modules.calendar.endpoints[].method` | 文字 | 必ず |
| `modules.calendar.endpoints[].path` | 文字 | 必ず |
| `modules.reminders.basePath` | 文字 | 必ず |
| `modules.reminders.description` | 文字 | 必ず |
| `modules.reminders.endpoints[].description` | 文字 | 必ず |
| `modules.reminders.endpoints[].method` | 文字 | 必ず |
| `modules.reminders.endpoints[].path` | 文字 | 必ず |
| `modules.schedules.basePath` | 文字 | 必ず |
| `modules.schedules.description` | 文字 | 必ず |
| `modules.schedules.endpoints[].description` | 文字 | 必ず |
| `modules.schedules.endpoints[].method` | 文字 | 必ず |
| `modules.schedules.endpoints[].path` | 文字 | 必ず |
| `modules.tasks.basePath` | 文字 | 必ず |
| `modules.tasks.description` | 文字 | 必ず |
| `modules.tasks.endpoints[].description` | 文字 | 必ず |
| `modules.tasks.endpoints[].method` | 文字 | 必ず |
| `modules.tasks.endpoints[].path` | 文字 | 必ず |

1 件も無い時: 「口はありません。」

答えには、認証の書き方など、ほかの欄もある。

## 移る先

`#api-keys`
