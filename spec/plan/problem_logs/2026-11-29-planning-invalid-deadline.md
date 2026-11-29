# 計画 API の期限変換エラー

- 発生日 2026-11-29
- 対象 `GET /api/teams/:teamId/planning`
- Actio 不具合タスク `actio:8eaa8fae-0285-4514-89db-27699dad6198`
- 対応タスク `actio:ccd996e5-d555-470a-99f5-b693fbb5f3e2`

旧 Clicker-Test の計画 API が HTTP 500 を返した。委託元の調査では、`sprintImpact` が期限を秒とみなして 1,000 倍し、無効な Date に対して `toISOString()` を呼ぶと `RangeError: Invalid time value` が発生していた。保存済み期限が不正でも、計画の返却を継続し期限超過判定からそのタスクを除外する。タスク作成・更新・レーン変更で数値期限の秒単位を検証する。

計画 API と期限処理の回帰テストを追加した。依頼の実行範囲に従い、テストと実環境での再現確認は未実施。
