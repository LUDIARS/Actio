# ぶつかりを決める (`pm-conflicts`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

Actio と外の両方で、同じ所が変わった物です。

開く所: `#pm-conflicts`

受け取る値 (`#pm-conflicts?名前=値`): `project`

必須パーツ:

- `pm-conflict-list`: 2 つの中身を比べて、どちらを採るかを決めます。

## 読む

### `pm-conflicts.list`

Actio と外の両方で変わり、どちらを採るか決まっていない物。段は `read`。使うパーツ: `pm-conflict-list`

今の口: `GET /api/pm/projects/:id/conflicts`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `conflicts[].createdAt` | ISO 8601 の時刻 | 必ず |
| `conflicts[].externalVersion.assignees` | 文字の並び | 必ず |
| `conflicts[].externalVersion.description` | 文字 (空あり) | 無い時がある |
| `conflicts[].externalVersion.dueDate` | 文字 (空あり) | 無い時がある |
| `conflicts[].externalVersion.labels` | 文字の並び | 必ず |
| `conflicts[].externalVersion.milestoneName` | 文字 (空あり) | 無い時がある |
| `conflicts[].externalVersion.priority` | `low` `medium` `high` `critical` | 必ず |
| `conflicts[].externalVersion.status` | `open` `in_progress` `review` `closed` | 必ず |
| `conflicts[].externalVersion.title` | 文字 | 必ず |
| `conflicts[].id` | 文字 | 必ず |
| `conflicts[].localVersion.assignees` | 文字の並び | 必ず |
| `conflicts[].localVersion.description` | 文字 (空あり) | 無い時がある |
| `conflicts[].localVersion.dueDate` | 文字 (空あり) | 無い時がある |
| `conflicts[].localVersion.labels` | 文字の並び | 必ず |
| `conflicts[].localVersion.milestoneName` | 文字 (空あり) | 無い時がある |
| `conflicts[].localVersion.priority` | `low` `medium` `high` `critical` | 必ず |
| `conflicts[].localVersion.status` | `open` `in_progress` `review` `closed` | 必ず |
| `conflicts[].localVersion.title` | 文字 | 必ず |

1 件も無い時: 「ぶつかっている物はありません。」

断り:

- `Authentication required`: ログインしてください。
- `Project not found`: そのプロジェクトは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 行う

### `pm-conflicts.resolve`

どちらを採るか決める。段は `write`。行う前に確かめる。使うパーツ: `pm-conflict-list`

今の口: `POST /api/pm/conflicts/:id/resolve`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{id}` |
| `resolution` | `force_external` `keep_local` | 必須 | `force_external`、`keep_local` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Conflict not found`: そのぶつかりは見つかりません。もう決まっています。
- `このコンフリクトは解決済みです`: このぶつかりは、もう決まっています。
- `Invalid request`: 送った中身が正しくありません。入れた値を確かめてください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。

### `pm-conflicts.merge`

AI に 2 つを合わせさせる。段は `write`。行う前に確かめる。使うパーツ: `pm-conflict-list`

今の口: `POST /api/pm/conflicts/:id/auto-merge`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Conflict not found`: そのぶつかりは見つかりません。もう決まっています。
- `このコンフリクトは解決済みです`: このぶつかりは、もう決まっています。
- `Invalid request`: 送った中身が正しくありません。入れた値を確かめてください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `LLM マージの提供元が未設定です。手動で解決してください`: 合わせる AI が設定されていません。どちらを採るかを選んでください。

合わせられなかった時は「LLM マージに失敗しました: …」の文を返す (文が毎回変わるので、断りの語の一覧には書けない)。

## 移る先

`#pm-project`
