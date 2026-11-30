# †Vibe-Jamming†：Polyend Tracker で TOMOE のローカル LLM と話す

†Vibe-Jamming† は、†mimizu のライブシステム TOMOE で Tusq が使う「Terminal」のファームです。Tracker のパッドを文字キーボードにして英文を打ち、Mac の `tomoe-bridge` に送ります。bridge はローカル LLM（Gemma 4 E4B）の返答を Tracker に返し、同時に CV（volca modular）とエフェクト（Web Audio）を動かします。

- **ファーム側**（このリポジトリの `core/interface/vibeJam/`）：†mimizu のアート、入力欄、48 パッドのキーボード（左）と会話（右）、QUIT。
- **Mac 側**：別リポジトリ `tomoe`（非公開）の `bridge/`。LLM・UNO Q・ブラウザとのやり取りはそちらの `README.md` に書いています。

DAW Control（ch16）・Q.T.R.L.（ch15）・Q-4（ch14）・SOTI（ch13）と同じ作りです。チャンネル（既定 ch12）と SysEx の ID（`7D 56 4A`）が違うので、同時に入れても混ざりません。

> 対象は初代 Tracker（MK66）です。
> 実機での表示・パッド入力・USB MIDI の往復は**未確認**です。画面の見え方はホスト上のプレビュー（下の「テスト」）でしか確かめていません。

## 開き方

Config > MIDI > **Vibe-Jamming** を選ぶと画面が開きます。閉じるときは QUIT（画面下 8 番目のボタン）を 2 回押すか、Shift + Config です。

画面を閉じても、会話と打ちかけの文は残ります（Tracker の電源を切るまで）。

## 操作（既定の割り当て）

| Tracker の操作 | 動作 |
|---|---|
| パッド（48 個） | キーボード（モックアップの配列。Backspace・Caps Lock・Space は 2 パッド分） |
| Shift（押している間） | 2 段目の文字（記号・大文字） |
| Caps Lock（パッド） | 2 段目に固定（黄色で表示）。固定中に Shift を押すと 1 段目 |
| Play | 打った文を送る（全体を SysEx 1 個で 1 回だけ） |
| ジョグ／上下の矢印 | 会話のスクロール |
| 画面下 8 ／ Delete | QUIT（もう一度押すと閉じる。ほかのボタンかパッドで取り消し） |
| Shift + Delete | 画面の会話を消す |
| Config | Tracker の Config を開く（Shift + Config は画面を閉じる） |

- 送った文はすぐ右に `you:` として出ます。返答は `m!m!z:` として出ます。生成中は最後の行に「m!m!z is listening...」。
- bridge とつながる前は、右上に「Waiting for tomoe-bridge...」が出て、送信しません（打った文は残ります）。
- 入力は 120 文字まで（SysEx 1 個に収まる長さ）。ASCII だけです。
- パッドの LED：キーは暗く、f・j（ホームポジション）と Caps Lock（オンのとき）は明るく、押しているキーは最も明るく光ります。

文言・色・キー配列・ボタン割り当て・アートの有無は、SD カードの `/VibeJamControl.json` で変えられます（見本：`sd-card/VibeJamControl.json`）。画面を開くたびに読み直します。

## 入れ方

1. `PolyendTracker_VJ_x.y.z.ptf` を通常のファームと同じ手順で書き込む。
2. SD カードの直下に `VibeJam.ptfont` と `VibeJamControl.json` を置く。フォントが無いときは本体のフォントで描くので、`†` が `+` になり、文字がはみ出すことがあります。
3. Mac で `tomoe` の `start.command` を起動し、Tracker を USB でつなぐ（ポート名に "Tracker" を含むものを自動で探します）。

このブランチ（`vibe-jamming`）は `soti` から分けたので、Live Tracker・Q.T.R.L.・Q-4・SOTI の画面も入っています。

## 通信の取り決め

すべて `controlChannel`（既定 ch12）で送ります。番号は Mac 側の `bridge/tomoe_bridge/protocol.py` と揃えています。

- **CC119（hello）**：127 ＝画面を開いた／bridge が起動した、0 ＝閉じた。127 を受け取った bridge は hello と busy を送り直す。
- **SysEx**：`F0 7D 56 4A <種類> <ASCII> F7`。Tracker は 1 個 128 バイトまで、32 個まで溜めて受け取る。

| 向き | 種類 | 文字列 |
|---|---|---|
| Tracker → | `0x01` prompt | 打った文の全体（120 文字まで） |
| → Tracker | `0x02` reply | LLM の返答（会話に `m!m!z:` で足す） |
| → Tracker | `0x03` busy | `1` ＝生成中、`0` ＝終わり |
| → Tracker | `0x04` notice | タイトルバーに 6 秒出す文言 |
| → Tracker | `0x05` hello | bridge の名前（届くと接続中の表示になる） |
| → Tracker | `0x06` clear | 会話を消す |

定義の本体は `core/interface/vibeJam/vjConfig.h`（`VjSysEx`）です。

## 画面

- 配置はモックアップ（Q.T.R.L. のチャット画面と同じ格子）を 800 × 480 に合わせたものです。
- 左上のアートは、Tusq（†）・Scott（z）・Nakamura（m / nt）の花びら 4 枚ずつと、入力欄の上の生き物です。花びらはコードで組み立てています（`vjScreen.cpp` の `kPetals`）。位置はモックアップから測りました。
- `†` はフォントの 127 番に入れています（`tools/fonts/make_ptfont.py --layout vj`）。JSON の文言に UTF-8 の `†` を書くとその字で描きます。

## テスト

```bash
sh tests/vibeJam/run.sh
```

```bash
sh tests/vibeJam/preview.sh /tmp/vj_preview
```

- `run.sh`：`VibeJamControl.json` の読み込みと、見本の JSON ＝組み込みの既定値（構造体がバイト単位で同じ）であることを確かめる。
- `preview.sh`：本物の描画コードをホストで動かし、6 つの状態（idle / chat / caps / busy / quit / scrolled）の PNG を作る。2 つ目の引数にモックアップを渡すと下に並べる。1 フレームの上限（2043 語）を超える状態があると失敗する（0.1.0 では最大 1209 語）。会話の折り返しと、Caps Lock と Shift の組み合わせも確かめる。

## ビルド

```bash
make original NPROC=$(sysctl -n hw.ncpu) ORIGINAL_POSTFIX=VJ_0.1.0
```

フォントの作り直し：

```bash
uv run --with pillow tools/fonts/make_ptfont.py --layout vj tools/fonts/AnonymousPro/AnonymousPro-Regular.ttf tools/fonts/AnonymousPro/AnonymousPro-Bold.ttf sd-card/VibeJam.ptfont
```

`vibeJam/` の 4 つの `.cpp` はすべて `-Os`（ファイル先頭の `#pragma GCC optimize("Os")`）です。0.1.0 の時点で FLASH は 98.68%（残り約 14 KB、SOTI のときより約 11 KB 増）です。
