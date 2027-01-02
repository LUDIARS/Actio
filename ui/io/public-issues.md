# パブリックイシュー (`public-issues`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

ログインしていない人にも見える画面です。

開く所: `#public-issues`

必須パーツ:

- `public-issue-list`: 報告した不具合がどうなったかを、だれでも確かめられます。

## 読む

### `public-issues.list`

だれでも見られるイシューと、賞金の付いた不具合。段は `read`。使うパーツ: `public-issue-list`

今の口: `GET /api/public/issues`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `projects` | 並び | 必ず |
| `projects[].bounty.available` | 真偽 | 必ず |
| `projects[].bounty.issues[].deployedAt` | ISO 8601 の時刻 (空あり) | 無い時がある |
| `projects[].bounty.issues[].publicName` | 文字 (空あり) | 無い時がある |
| `projects[].bounty.issues[].receivedAt` | ISO 8601 の時刻 (空あり) | 無い時がある |
| `projects[].bounty.issues[].reportId` | 文字 | 無い時がある |
| `projects[].bounty.issues[].rewardTokens` | 数 (空あり) | 無い時がある |
| `projects[].bounty.issues[].severity` | `s1` `s2` `s3` `s4` (空あり) | 無い時がある |
| `projects[].bounty.issues[].status` | 文字 (空あり) | 無い時がある |
| `projects[].bounty.issues[].summary` | 文字 (空あり) | 無い時がある |
| `projects[].bounty.issues[].taskStatus` | 文字 (空あり) | 無い時がある |
| `projects[].bounty.issues[].title` | 文字 | 無い時がある |
| `projects[].issues[].completedAt` | ISO 8601 の時刻 (空あり) | 無い時がある |
| `projects[].issues[].createdAt` | ISO 8601 の時刻 | 必ず |
| `projects[].issues[].id` | 文字 | 必ず |
| `projects[].issues[].priority` | `low` `medium` `high` `critical` | 必ず |
| `projects[].issues[].status` | `open` `in_progress` `blocked` `done` `cancelled` | 必ず |
| `projects[].issues[].summary` | 文字 (空あり) | 無い時がある |
| `projects[].issues[].title` | 文字 | 必ず |
| `projects[].project` | 文字 | 必ず |

1 件も無い時: 「公開しているプロジェクトはありません。」、「ありません。」

断り:

- `project must be a project code`: プロジェクトの名前が正しくありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

ログインが無くても読める。
