# 記録 (`cpp/golden`)

消す前に記録した Node 版の応答。C++ 版がいまも同じ答えを返すことを、これと比べて確かめる。

```sh
scripts/cpp-cloud.sh golden                # 記録と C++ 版を比べる
scripts/cpp-cloud.sh golden tasks          # 1 つだけ
scripts/cpp-cloud.sh golden --update tasks # わざと変えた応答を記録に入れる。差分を読んでから commit する
```

- 中身は `cpp/replay` の `actio_golden`。流すのは `scripts/cpp-cloud.sh golden`。使い捨ての PostgreSQL を立てるので、CTest の中では skip になる。
- 記録は、記録した日 (2026-12-23) の答え。期限切れ、日ごとの要約、日付から作る ID は、日が変わると変わる。そこで `golden` は、PostgreSQL、`actio_backend`、`actio_golden` の時計を、記録した時刻に合わせてから流す (`cpp/replay/clock.cpp`、Linux だけ)。時計が合っていなければ、比べずに止まる。
- 1 つの記録は、初期の行、要求、応答、終わったあとの行、外部への要求、代役が返した応答を持つ。実行ごとに変わる値は `<uuid 1>`、`<now>` のように伏せる。
- 今の時刻から作る値は `<<now+60000 iso>>` のように、記録した時からの差で書く。流すときに埋める。
- `differs` の付いた要求は、Node 版とわざと変えたもので、C++ 版の応答を記録する。
- `signed` の付いた要求 (Discord の署名) は、流すときに署名を作り直す。
- 60,000 文字を超える応答と行は、SHA-256 だけを持つ。
- `base.sql` は、起動した直後の Node 版が DB に入れた行。
