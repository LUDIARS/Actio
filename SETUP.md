# Actio のセットアップ

## 要るもの

- CMake 4.2 以上
- C++23 のコンパイラ (Windows は Visual Studio 2026、Linux は GCC 13 以上と Ninja)
- PostgreSQL (libpq を含む)、OpenSSL 3。Linux は ICU も要る
- [Portus](https://github.com/LUDIARS/Portus) と [Lorica](https://github.com/LUDIARS/Lorica) の clone
- `ui.js` のテストを流すなら、Chromium、Chrome、Edge のどれか

Portus と Lorica は、`LUDIARS_WORKSPACE` の下から探す。既定は、Windows が `E:/Document/Ars`、ほかはこのリポジトリの隣。
別の場所なら `PORTUS_SOURCE_DIR` (`Portus/cpp`) と `LORICA_SOURCE_DIR` で渡す。

## 1. 取得

```bash
git clone https://github.com/LUDIARS/Actio.git
cd Actio
git submodule update --init   # 非公開の部品。権限が無ければ飛ばしてよい
```

## 2. ビルドとテスト

```bash
cmake -P scripts/check.cmake
```

## 3. 設定

`DATABASE_URL` などを環境変数で渡すか、暗号化した config に保存する。

```bash
# ACTIO_CONFIG_KEY (32 バイト以上) を環境に入れてから、JSON を標準入力で渡す
bin/actio_admin seal < local-settings.json
```

| 名前 | 中身 |
|---|---|
| `DATABASE_URL` | PostgreSQL の接続先 |
| `ACTIO_PORT` | `actio_backend` のポート |
| `ACTIO_WEB_PORT` | `actio_web` のポート |
| `ACTIO_URL` | `actio_web` から見た `actio_backend` の場所 |
| `FRONTEND_URL` | 画面を開くアドレス。通知のリンクなどに使う。無いと起動しない |
| `ACTIO_LOCAL_MODE` | `1` で、この PC からの接続を持ち主として扱う |
| `ACTIO_BACKGROUND_JOBS` | `1` で定期処理を動かす。1 つの DB に対して 1 つのプロセスだけで `1` にする |
| `JWT_SECRET` | ログインの確認の鍵。ローカルモードでは無くてよい |
| `VESTIGIUM_LOGS_DIR` | ログのファイルを置く場所。無ければ `./logs` |

## 4. 配置と起動

```bash
cmake -P scripts/deploy.cmake   # ビルドし、DB の表を最新にし、bin/ に置く
bin/actio_backend
bin/actio_web
```

ブラウザで `http://127.0.0.1:<ACTIO_WEB_PORT>/` を開く。
常用の PC では、Excubitor が `excubitor.catalog.yaml` のとおりに配置と起動を行う。

## 5. AWS 向けの Linux 配布候補を確かめる

- 配置先と同じ CPU・OS の隔離環境で、正規の `lib/terpsichore` を含む checkout を使う。
  `git submodule update --init -- lib/terpsichore`、`scripts/cpp-cloud.sh deps` の順に準備する。
  PostgreSQL のサーバ用ツール、Python 3 と、サンドボックスを利用できる一般ユーザー用の Chromium または Chrome も必要。
- `scripts/cpp-cloud.sh package` は固定した部品と作業ツリー、実サーバのヘルス応答、通信、画面、CTest、使い捨て DB での記録照合を検査する。
  成功すると作業場所にコミットと CPU 名を付けた tar.gz を作る。展開後に `sha256sum -c SHA256SUMS` で照合する。
  公開 CI は非公開部品を含まない。ARM64 のクロスビルドとエミュレーションだけでは実機検査は完了しない。
- 共有ライブラリは配布先で `ldd` などを使い、各実行ファイルの libpq、ICU、OpenSSL、C++ ランタイム、Lorica の解決先を確かめる。
  3 つの実行ファイルと public、同梱ライブラリは相対位置を維持する。DB の更新は別途承認された手順で行う。
- バックエンドは 127.0.0.1 で待ち受ける。Web と同じネットワーク名前空間に置く。
  `ACTIO_LOCAL_MODE=0`、`SECRETS_PROVIDER=env` とし、実行環境で秘密を渡す。SSM 直読みには対応しない。
  `ACTIO_BACKGROUND_JOBS=1` は同じ DB につき 1 プロセスだけに設定する。
- [サービス間接続](spec/interface/service-link.md)は同じホストなら同じ利用者の IPC、離れた Cernere と Concordia へは WSS を使う。
  Actio の受け口はローカル専用。別ホストから Actio に直接 WSS でつなぐ設定はない。
  公開構成では、`actio-task:read` のサービスはサービス自身としてタスクを読む。チームのタスクを見せるには、管理者が
  `service:<名前>` をチームに足す。書き込みとチームの一覧は、scope が正しくても `ACTIO_FORBIDDEN` になる。
  Cc の定期処理で書き込みや持ち主の権限が必要なら公開前に認可経路を決め、公開ホストでローカルモードを有効にしない。
  Cernere の鍵指紋、15 分のサービス資格、呼び出し元ごとの scope と、委託の受付・照会を隔離環境で別に確認する。
- バックエンドで `GET /api/health/live` は生存、`GET /api/ready` は DB の準備を確認する。
  DB 不通でも `ok` は真のため、準備完了には HTTP 200 と `db_status=connected` を要求する。
  DB 準備は Cernere や Concordia との接続を保証しない。

## 困ったとき

- **`Actio startup failed`:** 続く文に、足りない設定の名前が出る。
- **DB の表が足りない:** `bin/actio_admin db-check cpp/sql` が、足りないものを 1 行ずつ出す。
- **`Terpsichore C++ not found`:** 非公開の部品が無い。スプリントの段階の判断など、それを使う経路だけが外れる。
