# ホーム (`home`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

今日の予定と、急ぐ仕事を見る所です。

開く所: `#home`、メニューにある

受け取る値 (`#home?名前=値`): `month`

必須パーツ:

- `today-schedule`: 今日どこにいるかを、先に知ります。
- `urgent-tasks`: 次に手を付ける仕事を、急ぐ順に見ます。

## 読む

### `home.schedule`

自分の全部のグループの予定を、今日の分と、1 か月の日ごとの分にまとめた物。段は `read`。使うパーツ: `month-schedule`、`today-schedule`

**Actio (C++) に、まだ口が無い。** 今は画面が、グループの数だけ詳細を読んで、ばらばらの予定を日に並べ直している (`cpp/areas/screens/dashboard.cpp`)。1 回で読める口は無い。 想定する口: `GET /api/home/schedule?month=`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `month` | 文字、7 文字まで | 任意 | `{$props.month}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `days[].date` | 文字 | 必ず |
| `days[].isToday` | 真偽 | 必ず |
| `days[].items[].groupName` | 文字 | 必ず |
| `days[].items[].id` | 文字 | 必ず |
| `days[].items[].time` | 文字 | 必ず |
| `days[].items[].title` | 文字 | 必ず |
| `days[].weekday` | 文字 | 必ず |
| `month` | 文字 | 必ず |
| `months` | 並び | 必ず |
| `months[].label` | 文字 | 必ず |
| `months[].value` | 文字 | 必ず |
| `today.items[].groupName` | 文字 | 必ず |
| `today.items[].id` | 文字 | 必ず |
| `today.items[].time` | 文字 | 必ず |
| `today.items[].title` | 文字 | 必ず |

1 件も無い時: 「今日の予定はありません。」、「この月の予定はありません。」

断り:

- `Authentication required`: ログインしてください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

days は、予定のある日だけを日の順に返す。毎週の予定は曜日で、特定の日の予定はその日にだけ入れる。日を決めた予定も入れる。time は「9:30–10:30」か「終日」。months は「前の月」「今月」「次の月」の 3 つ。month が無ければ今月。

### `tasks.urgent`

終わっていないタスクを、優先度の高い方から 10 件。段は `read`。使うパーツ: `urgent-tasks`

今の口: `GET /api/tasks?scope=all&kind=task&status=open,in_progress,blocked&sort=priority&limit=10`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `tasks[].deadline` | 時刻 (秒) (空あり) | 無い時がある |
| `tasks[].id` | 文字 | 必ず |
| `tasks[].priority` | `low` `medium` `high` `critical` | 必ず |
| `tasks[].status` | `open` `in_progress` `blocked` `done` `cancelled` | 必ず |
| `tasks[].title` | 文字 | 必ず |

1 件も無い時: 「終わっていないタスクはありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Task list temporarily unavailable`: いまはタスクを読めません。少し待って、もう一度試してください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

絞り方は、画面の口が決まった値で渡す。今のダッシュボードと同じ。答えには、ここに書いていない欄もある。

### `pm-projects.list`

外とつないだプロジェクト。段は `read`。使うパーツ: `pm-count`

今の口: `GET /api/pm/projects`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `projects` | 並び | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

答えには sourceConfig、lastSyncResult、reminderSettings もある。画面では使わない。

## 移る先

`#backlog`、`#groups`、`#modules`、`#notices`、`#pm-projects`、`/tasks`、`/tasks/{id}/detail`
