# collab — グループ・通知管理・外部 API の移植メモ

Node の応答と C++ の応答の関係を、経路のまとまりごとに書く。基準は PostgreSQL で動く Node 版。

## そのまま写した動作

設計書 2.2 と N1 の仮の扱い。直すときは「場所」の 1 か所を変える。

| 経路 | 動作 | 場所 |
|---|---|---|
| `GET /api/groups/:id` | メンバーの `name` は常に `"Unknown"`、`email` は `""` | `groups.cpp` `readMembers` |
| `GET /api/groups/users/search` | `{id}` だけを返す | `groups.cpp` `listInvitableUsers` |
| `POST /api/groups/:id/invite` | 応答は `null をグループに招待しました`、活動ログは `「null」を…` | `group_routes.cpp` `invite` |
| グループの REST の活動ログ | 操作者の名前は `"Unknown"` | `support.hpp` `unknown_name` |
| `GET /api/groups/:id`、`GET /api/groups/:id/modules` | `enabledModules` は常に `[]` | `groups.cpp` `readGroupDetail`、`group_routes.cpp` `readModules` |
| `PUT /api/groups/:id/modules`、WebSocket の `group.update_modules` | 検査を通ると必ず失敗する | `group_routes.cpp`・`group_socket.cpp` `updateModules` |
| `/api/external/clients` の活動ログ | 操作者の名前は `"Unknown"` | `support.hpp` `unknown_name` |
| `GET /api/external/reminders/webhooks` | `platform`・`sendMethod`・`channelId` を出さない。PostgreSQL の宣言に列が無い | `preferences.cpp` `listWebhooks` |
| `/api/m5`・`/api/webhooks` の `/webhooks` | 同じ理由で `platform`・`sendMethod`・`botToken`・`channelId` は受け取っても保存せず、応答にも出さない | `webhooks.cpp` |
| 通知管理の未ログイン | webhook は 401、ほかは 400 で `Authentication required` | `notify_routes.cpp` |
| `/api/m5/test-send`、`/webhooks/:id/test` | 廃止済みで 501 | `notify_routes.cpp` |
| 通知管理の活動ログ | 操作者の名前は `"Unknown"` | `support.hpp` `unknown_name` |
| テンプレートの描画 | 値の `$&` などを JavaScript の `replaceAll` と同じに展開し、置き換えた文を次のキーでもう一度調べる | `templates.cpp` `substituteVars` |
| `GET /api/external/docs` | scope の既定を「全スコープ」と書いているが、実際は 3 つ | `external_docs.cpp` |
| `POST /api/external/tasks` | `ownerId` の存在を確かめない。空文字の `priority` はそのまま保存する | `external_tasks.cpp` `createProjectTask` |

`enabledModules` の 2 行は設計書 2.2 に無い。SQLite の宣言 (`src/db/schema.ts`) には `groups.enabled_modules` があるが、PostgreSQL の宣言
(`src/db/dialects/postgres.ts`) と起動時 migration には無い。読むと `undefined`、書くと列の無い `UPDATE` になって失敗する。
frontend のモジュール切り替えは、PostgreSQL の配備では Node 版でも保存できない。

## 旧列を読まないことで変わりうる所

Node は `users.name` を読む。本番の行に値が残っていると、Node は招待の応答・活動ログにその名前を出し、C++ は上の表の値を出す。
本番に値が残っているかは未確認。

## Node と違う所

- 並び順: Node は `ORDER BY` を付けない一覧が多い。C++ は作成 (所属) の時刻と id の順に固定する。更新した行が末尾へ動く
  PostgreSQL の並びは再現しない。
- 外部タスクの期限: Node の `new Date()` は `Jan 8, 2027` のような書き方も受ける。C++ は年月日と時刻を数字で書く形と
  エポックのミリ秒だけを受け、ほかは 400 `Invalid deadline`。受ける形は Node と同じ時刻になる (`cpp/src/db/js_date.hpp`)。
- 必須の列に null を入れる更新: Node は DB の制約違反で 500。C++ も本文を合わせて 500 `Internal server error`。
- 型の違う入力: `name` に数を渡すような入力は、移行済みの経路と同じく 400 `<key> must be a string`。Node は変換して保存するか 500。
- `GET /api/groups/:id` の 500 の `detail`: Node は SQL を含む例外の文、C++ は値も SQL も含まない Portus の文。
- `PUT /api/groups/:id/modules` の 500: `error` は同じ。Node が開発時に足す `message` (SQL を含む) は付けない。
- 同時の参加・招待: Node は一意制約の違反で 500 になりうる。C++ は 409。
- WebSocket の DB の失敗: Node は SQL を含む例外の文、C++ は `Database operation failed` (移行済みのコマンドと同じ)。

## WebSocket のグループ予定

`group.create_schedule` など移行済みの 4 コマンドは、`Area::command` で登録し直して活動ログを足した。処理は従来の
`runLocalGroupCommand` のまま。これは持ち主として動くので、持ち主以外の接続には `Not a member` を返す。
`WebSocketService` 側の同じ分岐は使われなくなる。

REST のグループ予定 (`POST /api/groups/:id/events`・`schedules`) の活動ログは `concordia_routes.cpp` にあり、未対応。
文は Node の `グループ予定追加` と `グループ個別予定「…」が追加されました`・`グループ予定「…」が追加されました`。01 に頼む。
