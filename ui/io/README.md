# シーンごとの IN/OUT

<!-- node ui/tools/build.mjs が作る。手で直さない -->

シーンが、どの操作に何を渡し、答えのどの欄を使うか。宣言と操作の形から作る。同じ名前の `.json` は機械が読む物、`.md` は人が読む物で、中身は同じ。

| シーン | 題 | 読む | 行う | まだ口が無い物 |
|---|---|---|---|---|
| [`activity`](activity.md) | 操作の記録 | 1 | 0 |  |
| [`ai-members`](ai-members.md) | AI のメンバー | 2 | 2 |  |
| [`api-guide`](api-guide.md) | 外のアプリから使える口 | 1 | 0 |  |
| [`api-keys`](api-keys.md) | 外のアプリに出した鍵 | 1 | 2 |  |
| [`backlog`](backlog.md) | バックログ | 2 | 1 | 1 |
| [`backlog-groups`](backlog-groups.md) | 同じ系統のタスク | 2 | 2 |  |
| [`backlog-new`](backlog-new.md) | バックログに足す | 3 | 1 |  |
| [`chat-deliveries`](chat-deliveries.md) | 送る物の様子 | 2 | 1 |  |
| [`chat-log`](chat-log.md) | 会話の記録 | 1 | 0 |  |
| [`chat-logs`](chat-logs.md) | 会話を読むチャンネル | 2 | 1 |  |
| [`chat-settings`](chat-settings.md) | チャットのつなぎ先 | 2 | 4 |  |
| [`database`](database.md) | データベースの表 | 1 | 0 | 1 |
| [`database-table`](database-table.md) | 表 1 つの中身 | 1 | 0 | 1 |
| [`group`](group.md) | グループ 1 つ | 2 | 5 |  |
| [`group-invite`](group-invite.md) | グループに人を入れる | 2 | 1 |  |
| [`groups`](groups.md) | グループ | 1 | 2 |  |
| [`hand-over`](hand-over.md) | AI に実装を任せる | 6 | 1 |  |
| [`help`](help.md) | ヘルプ | 0 | 0 |  |
| [`home`](home.md) | ホーム | 3 | 0 | 1 |
| [`hub-admin`](hub-admin.md) | 管理 | 0 | 0 |  |
| [`hub-plan`](hub-plan.md) | バックログとスプリント | 1 | 0 |  |
| [`implementations`](implementations.md) | 作った物を確かめる | 5 | 3 |  |
| [`intake`](intake.md) | 受付 1 件 | 1 | 1 |  |
| [`intakes`](intakes.md) | チャットの受付 | 2 | 0 |  |
| [`modules`](modules.md) | メニューに出す画面 | 1 | 1 | 2 |
| [`notice-template`](notice-template.md) | ひな型 1 つ | 1 | 2 |  |
| [`notice-templates`](notice-templates.md) | 通知の文のひな型 | 1 | 1 |  |
| [`notices`](notices.md) | 通知 | 1 | 2 |  |
| [`pm-bugs`](pm-bugs.md) | 不具合の見込み | 1 | 0 |  |
| [`pm-conflicts`](pm-conflicts.md) | ぶつかりを決める | 1 | 2 |  |
| [`pm-critical-path`](pm-critical-path.md) | 遅れると全体が遅れるタスク | 1 | 0 |  |
| [`pm-progress`](pm-progress.md) | 進み具合 | 1 | 0 |  |
| [`pm-project`](pm-project.md) | プロジェクト 1 つ | 5 | 4 |  |
| [`pm-projects`](pm-projects.md) | プロジェクト管理 | 1 | 0 |  |
| [`pm-split`](pm-split.md) | 分けた方がよいタスク | 1 | 0 |  |
| [`pm-task`](pm-task.md) | 取り込んだタスク 1 つ | 4 | 1 |  |
| [`profile`](profile.md) | プロフィール | 3 | 3 |  |
| [`public-issues`](public-issues.md) | パブリックイシュー | 1 | 0 |  |
| [`remark`](remark.md) | 指摘 1 件 | 2 | 1 |  |
| [`remarks`](remarks.md) | 仕様を直す指摘 | 3 | 0 |  |
| [`secrets`](secrets.md) | 鍵の名前 | 2 | 1 |  |
| [`settings`](settings.md) | 設定 | 1 | 2 | 2 |
| [`spec-review`](spec-review.md) | 仕様を読み合わせる | 2 | 1 |  |
| [`specs`](specs.md) | 仕様の一覧 | 3 | 0 |  |
| [`sprint`](sprint.md) | スプリント 1 つ | 2 | 5 |  |
| [`sprint-new`](sprint-new.md) | スプリントを計画する | 1 | 1 |  |
| [`sprint-phase`](sprint-phase.md) | スプリントの進行と承認 | 4 | 12 |  |
| [`sprints`](sprints.md) | スプリント | 2 | 0 |  |
| [`support-plan`](support-plan.md) | 支援計画 | 4 | 1 |  |
| [`support-plan-edit`](support-plan-edit.md) | 支援計画を直す | 4 | 7 | 8 |
| [`user-teams`](user-teams.md) | 1 人が入るチーム | 3 | 2 |  |
| [`users`](users.md) | 登録している人 | 2 | 0 |  |
| [`webhooks`](webhooks.md) | 通知を送る先 | 1 | 1 |  |
