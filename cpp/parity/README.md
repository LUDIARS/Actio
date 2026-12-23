# cpp/parity — Node 版との応答照合

同じ初期状態の DB を 2 つ作り、Node 版と C++ 候補に同じ要求を送って、応答・書き込んだ行・外部への要求・
WebSocket の通知を比べる。DB は実行のたびに 127.0.0.1 に立てる使い捨てで、本番には接続しない。

```sh
scripts/cpp-cloud.sh                       # C++ 候補
node scripts/cpp-parity/node-ref.mjs       # Node 版の写し (src/・modules/ を変えたら作り直す)
node scripts/cpp-parity/run.mjs            # すべての suite
node scripts/cpp-parity/run.mjs tasks -v   # 1 つだけ。-v で Node 版の応答も出る
node scripts/cpp-parity/routes.mjs --missing   # 未移行の経路
```

`-v` は必ず 1 度見る。両方が同じ誤りを返しても「差 0」になる。

suite は `<area>*.mjs` の `export default`:

| 項目 | 意味 |
|---|---|
| `env` | 両方に渡す環境変数。既定は `ACTIO_LOCAL_MODE=1`、`TZ=UTC` |
| `mocks` | `{ 環境変数名: call => ({ status, json / text, headers }) }`。代役の URL がその変数に入り、受けた要求も比べる |
| `seed` | 両方の DB に入れる SQL。表定義は 1 度実行すると `~/.cache/actio-cpp/schema.sql` に出る |
| `steps` | `{ name, method, path, headers, body, save, volatile, compareHeaders, ignoreBody, differs, fails }` か `{ ws, payload, path }` |
| `tables` | 終了後に比べる表名か SELECT、または `{ query, volatile }` |
| `calls` | `(要求, 代役の名前) => 要求か null`。比べる送信を選ぶ。ほかの担当の定期処理が同じ宛先へ送る分を除くときに使う |
| `settleMs` | 定期処理や後追いの書き込みを待つ時間 |

- `save: { id: "task.id" }` で応答の値を取り、以後の `{{id}}` に入れる。
- `ACTIO_PARITY_TZ=Asia/Tokyo` を付けると、両方の TZ を変えて流す (suite の `env.TZ` があればそちらが勝つ)。時刻を扱う経路は UTC 以外でも確かめる。
- UUID は出た順の番号、実行中の時刻は `<now>` に置き換わる。指紋やカーソルは `volatile: ["tasks.*.fingerprint"]`。
- 両方が 500 番台を返した要求は、応答が同じでも失敗に数える。Node がそう答えるのが正しいと確かめた経路だけ `fails: "理由"` を付ける。
- `differs: "理由"` は、設計書 7.3 の決めた違いにだけ付ける。

## 記録 (`cpp/golden`)

Node 版を消したあとは、消す前に記録した Node 版の応答と比べる。

```sh
node scripts/cpp-parity/run.mjs --record   # 差が無かった suite を記録する。Node 版があるうちだけ
scripts/cpp-cloud.sh golden                # 記録と C++ 版を比べる。Node.js は要らない
scripts/cpp-cloud.sh golden tasks          # 1 つだけ
scripts/cpp-cloud.sh golden --update tasks # わざと変えた応答を記録に入れる。差分を読んでから commit する
```

- 中身は `cpp/replay` の `actio_golden`。流すのは `scripts/cpp-cloud.sh golden`。使い捨ての PostgreSQL を立てるので、CTest の中では skip になる。
- 記録は、記録した日 (2026-12-23) の答え。期限切れ、日ごとの要約、日付から作る ID は、日が変わると変わる。そこで `golden` は、PostgreSQL、`actio_backend`、`actio_golden` の時計を、記録した時刻に合わせてから流す (`cpp/replay/clock.cpp`、Linux だけ)。時計が合っていなければ、比べずに止まる。
- 1 つの記録は、初期の行、要求、応答、終わったあとの行、外部への要求、代役が返した応答を持つ。伏せ方は照合と同じ。
- 今の時刻から作る値は `<<now+60000 iso>>` のように、記録した時からの差で書く。流すときに埋める。
- `differs` の付いた要求は、C++ 版の応答を記録する。
- `signed` の付いた要求 (Discord の署名) は、流すときに署名を作り直す。
- 60,000 文字を超える応答と行は、SHA-256 だけを持つ。
- `base.sql` は、起動した直後の Node 版が DB に入れた行。
