# バックログとスプリント (`hub-plan`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

チームの仕事を積み、期間に分けて進める画面の入口です。

開く所: `#hub-plan`、メニューにある

受け取る値 (`#hub-plan?名前=値`): `team`

必須パーツ:

- `team-pick`: 先にチームを選んでおくと、どの画面もそのチームで開きます。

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

## 移る先

`#ai-members`、`#backlog`、`#backlog-groups`、`#backlog-new`、`#chat-deliveries`、`#chat-logs`、`#chat-settings`、`#hand-over`、`#hub-plan`、`#implementations`、`#intakes`、`#remarks`、`#specs`、`#sprint-new`、`#sprints`、`#support-plan`、`/tasks`
