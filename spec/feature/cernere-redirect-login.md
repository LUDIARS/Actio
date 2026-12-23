---
title: "同じ窓で Cernere へ移るログイン"
status: implemented
owner: Actio
related:
  - spec/feature/tunnel-cernere-login.md
  - spec/feature/node-removal.md
decided_by: K.M. (2026-12-23「5つとも進めてよい」の 4 番)
---

# 同じ窓で Cernere へ移るログイン

C++ の画面 (`cpp/areas/screens/`) のログイン。前の画面は popup を開いて `postMessage` で authCode を受け取っていた。C++ の画面は同じ窓のまま Cernere へ移り、303 で戻る。ログインのための JavaScript は無い。

## 1. 流れ

1. `/login` のボタンが `GET /login/start` を開く。
2. `/login/start` は `verifier`・`state`・ブラウザを見分ける値を乱数で作り、303 で Cernere の `/composite/login` へ送る。付けるのは `client_id`・`redirect_uri`・`code_challenge` (S256)・`state`。
3. Cernere が本人を確かめ、`redirect_uri` に `code` と `state` を付けて戻す。
4. `/login/callback` は `state` を照合し、サービスのトークンと `verifier` を添えて `POST /api/auth/exchange` で利用者を受け取る。`actio_token` の Cookie を出し、303 で `/` へ移る。

`/logout` (POST) は `/api/auth/logout` を呼び、Cookie を消して `/login` へ戻す。

## 2. 守ること

| こと | 仕組み |
|---|---|
| 戻り先を外から変えられない | `redirect_uri` は設定だけから作る。トンネルのログイン (`ACTIO_TUNNEL_AUTH=cernere`) では `ACTIO_CF_PUBLIC_ORIGIN`、ほかは `ACTIO_PUBLIC_URL` |
| `state` は 1 度だけ、10 分だけ | プロセスの中に持ち、照合に来たら合っていてもいなくても消す。同時に持つのは 1 万件まで |
| 始めたブラウザだけが終えられる | `actio_login` の Cookie (HttpOnly、SameSite=Lax、`/login` だけ) と照合する。他人のログインを踏ませる攻撃を防ぐ |
| code だけ盗まれても使えない | `verifier` はサーバの外に出ない |
| 理由を漏らさない | 画面には決まった 5 つの文だけを出す。Cernere の答えは、番号だけをログに書く |

フォームの送り先を制限する CSP (`form-action 'self'`) は転送先にも効くので、始まりは POST のフォームではなくリンクにしている。

## 3. 使えるようにするための登録

どれも人が行う。Cernere の登録は管理者だけができる。`<公開 origin>` は `https://` から始まり、パスも末尾の `/` も付かない、利用者が開く Actio のアドレス。

Cernere の管理画面の、Actio のサービスの詳細:

| 項目 | 値 |
|---|---|
| ログインの戻り先 (`composite_origins`) | `<公開 origin>` を 1 行足す。すでにある行は残す |
| `hub_url` | 空なら `<公開 origin>`。値があるときは変えない (一度入れると空には戻せない) |

Actio の設定:

| キー | 値 |
|---|---|
| `CERNERE_URL` | Actio のサーバから届く Cernere のアドレス |
| `CERNERE_FRONTEND_URL` | 利用者のブラウザから届く Cernere のアドレス |
| `CERNERE_PROJECT_CLIENT_ID`、`CERNERE_PROJECT_CLIENT_SECRET` | Actio のサービスの資格情報 (Vault) |
| `JWT_SECRET` | Actio の署名鍵 (Vault) |
| `ACTIO_TUNNEL_AUTH` | `cernere`。最後に入れる |

`ACTIO_TUNNEL_AUTH=cernere` にすると、トンネル経由の利用者は持ち主ではなくなり、Cernere のログインが要る。C++ 版では、タスクなど多くの API がまだ Cernere の利用者を受けない (`cpp/areas/access/NOTES.md` の「残っていること」) ので、その対応が済むまで切り替えない。

使う Cernere は、`redirect_uri`・`state`・`code_challenge` を受ける版 (LUDIARS/Cernere の #3627・#3629 より後) であること。

## 4. 実装とテスト

- 流れ: `cpp/areas/access/login.cpp`。画面: `cpp/areas/screens/login.cpp`。
- `cpp/areas/access/tests/login.cpp`: 戻り先の差し替え、`state` の使い回し、別のブラウザ、期限、Cernere の拒否と停止、DB の失敗。
- `cpp/areas/screens/tests/login.cpp`: 失敗の文、アドレスの値が画面に出ないこと、ほかのサイトからのログアウト。
- 本物の Cernere とはつないでいない。Cernere のソースが確かめる項目を同じように確かめる代役で確かめた。
