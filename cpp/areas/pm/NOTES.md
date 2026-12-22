# pm — 決めた違いと残っている点

Node 版 (`modules/pm/`、`src/ws/commands/pm.ts`) の応答をそのまま写している。parity は `cpp/parity/pm.mjs`・`pm_ws.mjs`・`pm_cycle.mjs`。

## 土台との繋ぎ方

- 同期実行・状態照会・削除の 3 経路は、`cpp/src/http/pm_operations.cpp` が先に登録し、Node のポートが無いと 503 を返す。`assembleApp` は変えられないので、`routes.cpp` の `takeOverOperations` が登録後にハンドラを包み、`ACTIO_PM_NODE_PORT` があれば従来の中継、無ければ C++ の実装に回す。
- プロジェクト作成の活動ログも同じ方法で足している (`logCreatedProjects`)。
- 01 が `concordia_routes.cpp` を載せ替えたら、`POST /api/pm/projects` の所有者と活動ログの利用者を `local_owner_id` から本人に変える。
- `/api/pm/{rest:*}` は、Node がプレフィックス全体に掛けている 401 を存在しない経路にも効かせるためにある。ログインの無い要求での照合は、01 の認証が入ってから。`routes.mjs` には「C++ だけにある」と出る。
- 通知の送信箱への書き込みは `notifications.cpp` の `enqueue` に置いた。05 の `task_notifications.cpp` に、チームの無い通知をそのまま積める公開関数がまだ無い。出たら差し替える。

## 同期の持ち主

- `ACTIO_PM_NODE_PORT` があるあいだは、REST も WebSocket の `pm.sync`・`pm.delete_project` も Node に任せる。定期処理は同期だけを止め、リマインダーと LLM マージは動かす。通知は dedupe キーで 1 回に絞られるが、Node の定期処理も動いていると、同じコンフリクトを両方が LLM に送ることがある (先に解決したほうだけが残る)。
- `pm.sync` は同期の完了まで WebSocket の唯一のスレッドを使う。そのあいだ、ほかの WebSocket コマンドは待つ。待ちが 8 秒を超えたコマンドは `Database operation failed` になる。

## Node と違う所

| 場面 | Node | C++ | 理由 |
|---|---|---|---|
| LLM の応答の形が不正 | 503、文に zod のエラー | 503、短い日本語の文 | Z1 |
| 外部の応答が JSON でない・配列でない | V8 の例外の文を `errors` に入れる | `GitHub API error: ...` | 文だけが違う。どちらも同期のエラーとして残る |
| 暗号文の形が壊れている | Node の crypto の文 | `接続トークンの暗号文の形式が不正です` | 同上。鍵違い・改ざんの文は同じ |
| 別のホストへのリダイレクト | 従う (Authorization は落とす) | 従わず `fetch failed` | トークンを付けた要求を決めた相手の外へ出さない。同じホストの中 (改名したリポジトリの 301) は従う |
| 同期中のプロジェクトの削除 | 検査のあとはロックを持たない | 削除が終わるまでロックを持つ | 指示書どおり。応答は同じ |
| 1 件のタスクの更新とスナップショット | 別々に書く | 1 つのトランザクション | 途中で落ちても base がずれない。結果の行は同じ |
| LLM マージ中に利用者が接続を切る | 中断して人間の解決待ちに戻す | 最後まで続ける | 土台に切断の通知が無い |

## 写した動作 (不具合に見えるもの)

- 進捗とゴンペルツは、無いプロジェクトにも 200 で空の結果を返す。レポートだけ 404。
- 外部から消えた Issue は Actio に残る。
- 空の `PUT /api/pm/tasks/:id` でも未送信の編集として扱い、次の同期で書き戻す。

## 設定

- `ACTIO_PM_GITHUB_API_URL`・`ACTIO_PM_NOTION_API_URL` は parity の代役のためだけにある。`http://127.0.0.1:<port>` 以外は拒否し、要求を出さない。Node 版は URL を固定しているので、`parity/node-fetch.mjs` を読み込ませて同じ代役へ向ける。

## 大きいプロジェクト

- 1 回の読み取りは 1,024 行・16 MiB までなので、タスク・スナップショット・コンフリクトの一覧はカーソルで 64 行ずつ読む (`cpp/src/db/pm_rows.hpp`)。移行済みのタスク一覧・critical-path・decomposition・リマインダー確認も同じ読み方に直した。
