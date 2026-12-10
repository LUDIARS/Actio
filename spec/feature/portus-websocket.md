# C++ 候補の WebSocket

関連タスク `actio:9b16eec4-19bc-4011-9aaf-d420a8f06895`、`actio:8b646403-c200-4f6e-8ec7-009040c3b9c0`

Portus `a3cf046` 以降の共有 HTTP リスナーで `GET /ws` を Upgrade する。直接接続候補では REST と同じ持ち主判定を Upgrade ごとに適用する。ローカルモード、ソケットの peer、Host、Origin、転送ヘッダーを確認する。公開経路の認証と PM・グループ管理・管理者・プラグインのコマンドは、段階 5 の残りの経路として Node が担当する。

持ち主の DB アンカーを確保できた接続は、サーバー発行の `session_id` と `user.id/name/role` を含む `connected` を受け取る。クライアントの購読は認証されたユーザー ID に結び付け、再接続時は Upgrade の認証からやり直す。切断時は接続だけを登録から除き、同じユーザーの別タブへの配信は継続する。30 秒間隔で JSON の `ping` を送り、最終 `pong` から 40 秒を過ぎた接続を次の確認で閉じる。通知の再接続後の再送や変更コマンドの自動再試行は行わない。

| `group` のコマンド | `module_response.payload` | 対象メンバーへの `notification.event` |
| --- | --- | --- |
| `create_schedule` | `{schedule}` | `group.schedule_created` |
| `create_event` | `{event}` | `group.event_created` |
| `update_event` | `{event}` | `group.event_updated` |
| `delete_event` | `{deleted}` | `group.event_deleted` |

予定の検証・既定値・DB 書き込みは REST と共通。操作には当該グループへの所属を要求し、個別予定の更新と削除は対象グループ内に限定する。配信先は `group_members` のユーザーから操作者を除いて選び、対象者の各接続へ送る。作成通知は `groupId`・予定・`createdBy`、更新通知は `groupId`・予定、削除通知は `groupId`・`eventId`・削除した行の `title` を含む。直接接続候補が認証するのは持ち主一人のため、別ユーザーへの実配信は公開認証の移行後に確認する。

DB 操作と配信先照会は上限付きキューからワーカーへ渡す。所属を確認し、書き込みと配信先照会を同一トランザクションで行う。配信先照会には接続層の 1,024 行上限が適用され、取得に失敗した場合は書き込みをロールバックする。確定後にイベントループへ戻り、通知と呼び出し元への応答を送る。

回帰条件は `actio_websocket_boundary` と `actio_group_events_boundary` で確認する。前者は共有 Upgrade の設定、再認証、切断・再接続、同一ユーザーの複数接続、配信対象の分離を扱う。後者は予定コマンドの入出力と所属確認を扱う。

```text
C-56 authorizeWebSocket(localMode, request, peer): 直接ループバックの持ち主だけを Upgrade ごとに認証する
C-57 connectedMessage(session, user): 接続ごとに発行したセッション ID と認証済みの公開プロフィールを返す
C-58 groupPushRecipients(members, actor): グループ所属者のうち操作者を除いたユーザーに一度ずつ配信する
```
