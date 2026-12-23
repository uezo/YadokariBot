# YadokariBot

[English](README.md) | **日本語**

![YadokariBot](docs/hero.jpg)

紙コップを殻にしてとことこ歩く、手のひらサイズのヤドカリロボットです。3Dデータもファームウェアも、すべてオープンソースで公開しています。

## ✨ 特徴

- 🐾 **4本脚でとことこ歩く** — 前後移動も左右旋回もOK。脚ごとにサーボが独立しているので、手を振ったり、おすわりしたり、いろんなポーズがとれます。
- 🐚 **紙コップで着せ替え** — 好きな絵を描いた紙コップをかぶせるだけ。土台パーツ（クラウン）を差し替えれば、別サイズのカップにも対応できます。
- 😊 **表情としぐさ** — 目がきょろきょろ動いたり、まばたきしたり。手のひらに乗せると、前脚をもぞもぞ動かします。
- 🛠️ **はんだ付けなしで組み立て** — 3Dプリントしたパーツに市販のモジュールを取り付け、サーボとカバーをねじで固定します。基本構成の配線はケーブルを挿すだけです。
- 🧩 **自分好みに拡張** — 殻を光らせる LED や、話しかけられる音声対話をあとから追加できます。タッチセンサーを足して「なでたら笑う」みたいな改造も自由です。

https://github.com/user-attachments/assets/1924e6c2-6862-48aa-b7c4-1918a3b4880c

## 🚀 Quick Start

まずは基本構成で歩かせるところまで。PC から USB で給電して、ブラウザーから Bluetooth で操縦します。Wi-Fi の設定もコードの編集もいりません。

### 用意するもの

| 役割 | 部品 | 数 |
| --- | --- | ---: |
| 頭脳 | M5Stack の以下のいずれか<br>[AtomS3R](https://shop.m5stack.com/products/atoms3r-dev-kit)（C126 または [C126-V1B](https://shop.m5stack.com/products/atoms3r-dev-kit-with-0-85-inch-screen-8mb-psram-v1b)）<br>[AtomS3R Ext](https://shop.m5stack.com/products/atoms3r-proto-kit-without-screen)（C126-EXT）<br>[AtomS3R Cam](https://shop.m5stack.com/products/atoms3r-camera-kit)（C126-CAM）**実機確認済み** | 1 |
| 目 | [Unit Glass2](https://shop.m5stack.com/products/glass-2-unit-w-1-51inch-transparent-oled)（U158-B） | 1 |
| 脚の制御 | [Unit 8Servos2-I2C](https://shop.m5stack.com/products/8-channel-servo2-i2c-unit-stm32g031)（U222） | 1 |
| 脚 | [FEETECH FS0307](https://www.pololu.com/product/3420) サーボ | 4 |

- Grove ケーブル 2本、データ通信対応の USB-C ケーブル 1本
- FS0307 付属の片腕ホーン 4個
- FS0307 付属のねじ（外径 × 首下長さ）
  - ホーン固定用に短いねじ 4本（おそらく 1.6 × 3 mm）
  - サーボカバー固定用に長いねじ 8本（おそらく 1.6 × 5 mm）
- **別途用意**するクラウン固定ねじ 2本（推奨 **M2.5 × 6 mm**）
- 7オンスの紙コップ 1個（飲み口の内径約 68 mm、高さ約 80 mm）

### 1. ファームウェアを書き込む

はじめに **Code → Download ZIP** でリポジトリをダウンロードして展開し、Atom と PC をデータ通信対応の USB-C ケーブルでつなぎます。

手順は下のとおりですが、よくわからない場合は、お使いの AI エージェントに「`examples/firmware` のファームウェアを書き込んで」と伝えれば代わりにやってくれます。

1. [VS Code](https://code.visualstudio.com/) に [PlatformIO IDE](https://marketplace.visualstudio.com/items?itemName=platformio.platformio-ide) をインストールします。
2. **ファイル → フォルダーを開く** で `examples/firmware` を開き、PlatformIO の準備が終わるのを待ちます。
3. 画面下の **→（PlatformIO: Upload）** をクリックし、**SUCCESS** と表示されたら USB を抜きます。

### 2. 本体を組み立てる

3Dプリンターの印刷用アプリ（スライサー）に[各部品の STL ファイル](hardware/stl/)を読み込み、**ボディー1個・脚4本・クラウン1個・サーボカバー2枚**を配置して印刷します。

Bambu Studio なら、STL ファイルを個別に読み込む代わりに [yadokari-bot.3mf](hardware/yadokari-bot.3mf) を開くと、部品の配置と印刷設定をまとめて読み込めます。プレート1と2の両方を印刷してください。

LED を使う場合は、クラウンを光の通るクリア素材で印刷するのがおすすめです。

[組み立て動画（1分28秒）](hardware/renders/yadokari-bot-assembly.mp4)と下の配線図を見ながら組み立てます。柱の後ろの窓に3Pコネクターを通してから、サーボを入れます。左右それぞれ前後のサーボ2個にカバーを1枚載せ、片側4本のねじで一緒に固定します。配線後に USB-C でサーボを中立位置にそろえ、USB を抜いてからホーンと脚を固定してください。

印刷設定やケーブルの通し方、コネクターの向きは[組み立てガイド](hardware/README_ja.md)で確認できます。

https://github.com/user-attachments/assets/b4c13dff-6dcf-49ce-bb2f-ca24041f28aa

![配線図](hardware/renders/yadokari-bot-wiring.png)

### 3. 歩かせる

ブラウザーで動くリモコン **YadokariDeck** で操縦します。

1. 机の中央に本体を置き、USB ケーブルに少し余裕を持たせてつなぎ直します。
2. PC の Bluetooth をオンにし、展開したフォルダーの `tools/yadokari_deck/index.html` を **Chrome** で開きます（標準ブラウザーが Chrome ならダブルクリックで OK）。
3. **Connect** をクリックして一覧から **YadokariBot** を選びます。**BLE online** と出たら準備完了です。
4. **画面のスティックを上に半分ほど倒したまま数秒キープ。** 4本脚でとことこ歩き出します。指を離すと止まります。

止まってから数秒おいて、そっと手のひらに乗せてみてください。手のわずかな揺れを感じると、前脚をもぞもぞ動かします。

### 4. キャリブレーション

平らな机に置いたときにガタつく場合は、脚の角度を微調整します（日本語表示は YadokariDeck 右上の **歯車 → Language → 日本語** で切り替えられます）。

1. **歯車 → 脚の調整** を開き、**停止・中立** を押して脚が止まるのを待ちます。
2. **開く ＋** / **− 閉じる** で、脚の角度を 1本ずつ調整します（1°刻み、±15°まで）。「開く」で前脚は前へ、後脚は後ろへ動きます。
3. 本体の対角を交互に軽く押してガタつきを確認します。少し歩かせてから **停止・中立** に戻し、**本体に保存** を押せば完了です。

## 🧩 機能拡張ガイド

基本構成だけでも十分遊べますが、パーツを足すと殻が光ったり、話しかけて動いたりするようになります。たとえば LED テープと音声対話を組み合わせると、**「キャンドルにして」** と声をかけるだけで殻の中に明かりが灯ります。

### 構成ごとの予算と部品の価格

| 機能 | 部品と価格 | 目安 |
| --- | --- | ---: |
| 基本構成 | AtomS3R Cam \$19.95、Glass2 \$21.50、U222 \$12.95、サーボ 4個で \$39.80 | \$94 |
| [バッテリー駆動](#-バッテリー駆動) | [DTP673450-2P(PHR)](https://www.sengoku.co.jp/mod/sgk_cart/detail.php?code=EEHD-6APF)（2400 mAh）\$21.81 と [PowerBoost 1000C](https://www.adafruit.com/product/2465) \$19.95 | +\$42 |
| [音声対話](#-音声対話) | [Atomic Echo Base](https://shop.m5stack.com/products/atomic-echo-base-with-microphone-and-speaker)（A149）\$5.95、Wi-Fi、AIAvatarKit サーバー | +\$6 |
| [LEDライトアップ](#-ledライトアップ) | [Unit RGB LED](https://shop.m5stack.com/products/sk6812-rgb-led-flex-strip)（A035、10 cm・15灯）\$4.95 と変換ケーブル | +\$5 |
| [YadokariStick](#-yadokaristick) | M5StickC Plus \$19.95 とジョイスティック HAT \$8.50 | +\$28 |

| 構成 | 本体 | YadokariStick 込み |
| --- | ---: | ---: |
| 基本 | \$94 | \$123 |
| 基本 ＋ LED | \$99 | \$128 |
| 基本 ＋ 音声 | \$100 | \$129 |
| 基本 ＋ 音声 ＋ LED | \$105 | \$134 |
| 基本 ＋ 電池 | \$136 | \$164 |
| 基本 ＋ 音声 ＋ LED ＋ 電池 | \$147 | \$175 |

2026年12月の掲載価格をもとに、電池は 1ドル 160円で換算し、合計を 1ドル単位に丸めています。ケーブル・変換部品、印刷部品、ねじ、紙コップ、送料、サービス利用料は別途かかります。

### 🔋 バッテリー駆動

ケーブルレスで動かしたいときの拡張です。取り付けと配線は[組み立てガイド](hardware/README_ja.md#ledと電池を追加する)の動画（1分16秒）と配線図を参照してください。

購入前に[電源ガイド](docs/power_ja.md)もあわせて確認してください。

### 🎤 音声対話

「こっちおいで」と呼べば前に歩き、「おすわり」でしゃがみます。目の表情やしぐさと一緒に、ピピッと短いモールス音で返事をします。言葉でしゃべらせることもできます。（※「こっちおいで」は正面方向への前進で、声の位置は追跡しません）

1. 電源を切って、Atom の下に Echo Base を重ねます。[下の手順](#サーバー例と接続設定)で [AIAvatarKit](https://github.com/uezo/aiavatarkit) サーバーを起動します。
2. YadokariDeck の歯車から **Wi-Fi**（2.4 GHz）と **WebSocket** の接続先をそれぞれ保存します。同じ LAN 内の PC で動かす場合は、`ws://<server-ip>:8000/ws` の `<server-ip>` を PC の LAN 内の IP アドレスに置き換えます。
3. **初回は本体を再起動**し、YadokariDeck をつなぎ直します。歯車を開いて Wi-Fi と WebSocket が両方「接続済み」になれば準備完了です。
4. **押して話す** を押したまま、「話せます」と出たら本体に向かって話します。離すと送信します。常時入力にする場合は **マイク OFF** を押して **マイク ON** に切り替えます。

> 信頼できるネットワーク環境で使ってください。BLE はペアリング認証なしで操縦・マイクの有効化・接続設定の変更ができます。`ws://` は平文通信で、サンプル実装は WSS でもサーバー証明書を検証しません。`secrets.h` と `.env` は非公開にしてください。

#### サーバー例と接続設定

**初回の準備** — Python 3.11 と Git を用意し、リポジトリのルートから次のコマンドを実行します。AIAvatarKit の `main` ブランチの最新版が入ります。標準のモールス音には VOICEVOX も Piper も不要です。

```sh
cd examples/server
python3.11 -m venv .venv
source .venv/bin/activate
python -m pip install -r requirements.txt
```

Windows の PowerShell では、仮想環境の作成と有効化に `py -3.11 -m venv .venv` と `.\.venv\Scripts\Activate.ps1` を使います。

`.env.example` を `.env` にコピーし、`OPENAI_API_KEY` を設定します。モールス音でも、音声認識と応答の生成には OpenAI API を使います。`run.py` の `OPENAI_MODEL` が利用できることを確認してください。

**起動** — `examples/server` で仮想環境を有効にして、次のコマンドを実行します。

```sh
python -m uvicorn run:app --host 0.0.0.0
```

既定では、管理画面 `http://<server-ip>:8000/admin` にアクセスできる人は誰でも会話ログや設定を閲覧できます。信頼できるネットワーク内で使ってください。Basic 認証を使うには、`.env` に `ADMIN_USERNAME` と `ADMIN_PASSWORD` を設定し、`run.py` 末尾の `authenticator` ブロックのコメントを外してサーバーを再起動します。

**言葉でしゃべらせたい場合** — サーバーを止め、同じ仮想環境で次のコマンドを実行します。日本語だけで使う場合も、起動時に Piper の3言語分の音声モデル（計約190 MB）を読み込みます。

```sh
python -m pip install -r requirements-speech.txt
python -m piper_tts.download_voices --download-dir piper_voices en_GB-cori-medium zh_CN-huayan-medium ko_KR-kss-medium
```

`examples/server/.env` に `VOICE_MODE=speech` を設定します。[VOICEVOX](https://voicevox.hiroshiba.jp/) をインストールしてポート 50021 で起動し、「起動」の手順でサーバーを再起動してください。日本語とタグなしの応答には VOICEVOX、英語・中国語・韓国語には Piper、その他の言語には英語音声を使います。

モールス音に戻すには `VOICE_MODE=morse` に変更して再起動します。未指定でもモールス音になります。Muse の追加は `examples/server/MUSE_ja.md` を参照してください。

[secrets.h.example](examples/firmware/src/secrets.h.example) を同じ場所に `secrets.h` としてコピーし、ビルド時に接続先を埋め込むこともできます。`WIFI_SSID`、`WIFI_PASS`、`WS_HOST`（ホスト名または IP のみ）を記入し、`WS_PORT`（既定 8000）、`WS_USE_SSL`（既定 `false`）、`WS_PATH`（既定 `/ws`）を合わせます。**本体に保存した設定が優先**され、起動時にホストが設定されていれば音声機能を初期化します。

「本体に保存しました」は保存の結果を示す表示です。接続できたかは Wi-Fi と WebSocket の見出しが両方「接続済み」になっているかで確認します。「SSID未検出」ならネットワーク名と周波数帯（2.4 GHz）を、「Wi-Fi待ち」なら Wi-Fi 接続を、Wi-Fi だけ接続済みならサーバーの URL を見直してください。

入力欄の内容は同じ機体への再接続後も残るため、Wi-Fi 設定を再送して接続をやり直せます。別の機体に接続するかページを離れると消え、ブラウザーのストレージには保存されません。

#### 押して話す（PTT）と常時入力の違い、ログの見方

- **PTT** — YadokariDeck での手動操縦は録音前に止まります（声で指示した動作は続くことがあります）。ボタンを離すと音声を `invoke` でまとめて送り、発話区間判定を待たずに認識へ進みます。0.2秒未満の録音や通信切断時の録音は破棄され、30秒で自動送信します。タブ移動や設定画面を開く操作でも送信されます。
- **常時入力** — `data` で逐次送信し、音の再生中は入力を休みます。B を押しても切り替わりません。ミュート時は必要に応じて最大 4秒の無音を送り、直前の発話を区切ります。
- **応答がないとき** — `debugLog` を有効にして USB シリアルを確認します。`[PTT] busy` は前の送信待ち、`offline` はサーバー未接続、`invoke=sent` は送信済みです。YadokariStick で「話せます」の前に「手を離す」と出たら、いったん離してから再度押します。
- **通信の確認** — `[AudioIn]` の `peak` / `rms` は入力レベル、`sent` / `failed` / `silence` は送信成功・失敗・無音のフレーム数です。`[WS] pong` は Ping の送信間隔と往復時間を表示します（初回、送信間隔の変更時、往復時間が送信間隔以上のとき）。

### 💡 LEDライトアップ

殻の内側から光らせる拡張です。取り付けと配線は[組み立てガイド](hardware/README_ja.md#ledと電池を追加する)の動画（1分16秒）と配線図を参照してください。

YadokariDeck で **LED → キャンドルライト** を選ぶと、15灯それぞれが違うリズムでゆらぎます。ほかにも虹色の「ゲーミング」、青い「流れ星」、ゆっくり明滅する「深呼吸」を用意しています。色を選んで番号を押せば、1灯ずつ個別に点けたり消したりもできます。

### 🎮 YadokariStick

**YadokariStick** は片手で操縦できる BLE リモコンです。レバーを押し込んでメニューを開き、操縦画面の **A** で停止。音声対話を使うときは側面の **B** を押したまま話しかけます。

#### Stick とジョイスティックの選び方、脚の調整

[M5StickC Plus](https://shop.m5stack.com/products/m5stickc-plus-esp32-pico-mini-iot-development-kit) に [Mini JoyC HAT](https://shop.m5stack.com/products/m5stickc-mini-joyc-hat-stm32f030) または [Joystick HAT](https://shop.m5stack.com/products/m5stickc-joystick-hat) を取り付けます。[初代 M5StickC](https://shop.m5stack.com/products/stick-c) でも使えます。Plus は生産終了しており、[Plus SE](https://shop.m5stack.com/products/m5stickc-plus-se-mini-iot-dev-kit-esp32-pico) は実機未確認です。[StickS3](https://docs.m5stack.com/ja/core/StickS3) は現行ファームと Mini JoyC HAT に非対応です。

Stick 用のファームウェアは、VS Code で `tools/yadokari_stick` を開いて書き込みます。押して話す機能は 1.12 以降で対応しています。1.14 では A で中立に戻し、「脚の調整」で脚を選んで上下で 1°ずつ調整、レバー押し込みで反映します。左で取り消し、最後に「本体に保存」で確定します。

<a id="architecture"></a>

## 🏗️ アーキテクチャー

[サンプルファームウェア](examples/firmware/src/main.cpp)で使用する機器とふるまいを定義し、[YadokariBot](src/YadokariBot.h) が 4つの機能グループを連携させます。殻を光らせたり、手のひらで眠らせたりといった機能は、ライブラリー本体に手を加えずに追加できます。

```mermaid
flowchart TB
    Defaults("Defaults + secrets.h<br/>初期設定") --> Main
    Store("ConfigStore<br/>保存済みの設定") --> Main
    Main("main.cpp<br/>設定・機器の登録<br/>独自機能の実装")
    Main -->|"bot.begin(config)<br/>bot.update()"| Bot
    Bot("YadokariBot<br/>初期化・更新<br/>機能間の調整・拡張フック")

    Bot --- Input("🎮 操作と姿勢<br/>──────────<br/>InputManager<br/>BleController<br/>PostureMonitor")
    Bot --- Walk("🐾 歩行<br/>──────────<br/>MotionController<br/>CrawlGait<br/>BodyAdapter")
    Bot --- Display("🤖 表情と画面<br/>──────────<br/>FaceController<br/>DisplayController<br/>DisplayAdapter")
    Bot --- Voice("🎙️ 会話と音声<br/>──────────<br/>WebSocketClient<br/>MicrophoneInput<br/>SpeakerOutput")

    style Bot fill:#1e3a5f,stroke:#3b82f6,stroke-width:2px,color:#fff
```

### 起動とメインループ

| コンポーネント | 役割と注意点 |
| --- | --- |
| [main.cpp](examples/firmware/src/main.cpp) | `setup()` で `Config` を準備し、機器とハンドラーを登録して `bot.begin(config)` を 1回呼びます。`loop()` では毎回 USB 入力を処理し、`bot.update()` に続いてサンプル独自の処理を実行します。 |
| [Config](src/Config.h) | 機器・動作・音声・通信の起動時設定をまとめます。`main.cpp` と `YadokariBot` が各モジュールに必要な値だけを渡します。 |
| [Defaults](src/Defaults.h) | 本体と個別のアダプターで共有する初期値を定義します。 |
| [ConfigStore](src/ConfigStore.h) | Wi-Fi、WebSocket、脚の補正を ESP32 の不揮発メモリー（NVS）に別々に保存します。接続先の変更は保存に成功したときだけ反映します。 |
| [YadokariBot](src/YadokariBot.h) | `begin()` で設定をコピーし、共有 I²C バスと登録済みの機器を初期化します。`update()` で入力を処理し、動作・画面・通信・音声を連携させます。ループ内で長くブロックすると歩行や描画も遅れます。 |

サンプルでは既定値に `secrets.h`（または[ひな形](examples/firmware/src/secrets.h.example)）の値を反映したあと、最後に `ConfigStore::load(config)` を呼んで本体に保存済みの項目だけを上書きします。機器を設定する前に読み込むことで、最初のサーボ指令から脚の補正が効きます。

**同時に有効にできる `YadokariBot` インスタンスは 1つです。** `useBody()`、`useDisplay()`、`addInput()` などで渡したオブジェクトは、Bot を破棄するまで保持してください。`begin()` が成功しても個別の機器が初期化できていない場合があるため、`isBodyReady()` や `isDisplayReady()` で確認できます。

### 操作と姿勢

たとえばスティックを真上に半分倒すと、YadokariDeck は `M 0.50 0.00` を繰り返し送ります（前後 0.5、旋回 0 の指示）。手を離すと `N` が届き、4本の脚が中立に戻ります。

| コンポーネント | 役割と注意点 |
| --- | --- |
| [BleController](src/BleController.h) | 本体側の BLE GATT サーバーです。RX で指示を受け、TX で LED 状態や補正結果を通知します。音量・マイク・接続状態には専用のキャラクタリスティックがあります。切断だけでは停止指令を出しません。 |
| [InputAdapter](src/InputAdapter.h) | 入力機器の共通インターフェースです。`pollCommand()` は入力を待たずに指示を 1件ずつ返します。 |
| [InputManager](src/InputManager.h) | 最大 4つの入力機器を登録順に処理し、1回の更新で各機器から最大 8件を受け取ります。初期化に失敗した機器はスキップします。 |
| [PostureMonitor](src/PostureMonitor.h) | IMU から転倒や復帰を検出し、手に乗っているかを推定します。脚が中立に戻るまでと、その後約 500 ms は手の揺れの検出を休みます（転倒判定は継続します）。 |
| [ControlCommand](src/ControlCommand.h) | 移動・ポーズ・表情・設定変更などの指示を共通の形式で表します。 |
| [ControlCommandParser](src/ControlCommandParser.h) | BLE と USB で共通の名前付き `POSE` / `FACE` を解析します。1文字コマンドは入力ごとに異なります。 |
| [BleVolume](src/BleVolume.h) | リモコンの音量と本体の音量値を相互変換します。100% が本体の設定値 200 に対応します。 |

USB からの動作や表情の指示は、`main.cpp` が `bot.handleControlCommand()` に直接渡します。

### 歩行とサーボ

| コンポーネント | 役割と注意点 |
| --- | --- |
| [MotionController](src/MotionController.h) | 優先度に従って動作を選び、標準 20 ms ごとに各関節の目標角を更新します。ポーズやダンスはここで生成し、歩行と旋回は `CrawlGait` に任せます。 |
| [CrawlGait](src/CrawlGait.h) | 前後と旋回の入力から、3本で体を支えて残り 1本を運ぶ順序と角度を計算します。前進は左後 → 左前 → 右後 → 右前。4本が一巡する最短時間の既定値は前後 1,680 ms、旋回 1,720 ms です。 |
| [BodyAdapter](src/BodyAdapter.h) | 関節の角度を指定する共通インターフェースです。`getJointAngle()` は最後に書き込みに成功した補正前の指令角を返します。 |
| [Unit8Servos4LegAdapter](src/Unit8Servos4LegAdapter.h) | 補正・可動域制限・反転・丸めを行い、U222 の CH0〜3 に書き込みます。実際の角度や接地は測定しません。 |
| [LegTrim](src/LegTrim.h) | 左前、右前、左後、右後の順で 4脚の補正角を保持します。各脚の範囲は ±15° で、正の値で脚が開きます。 |

**脚の動きが重なったとき**は、上の行ほど優先されます。

| 優先度 | 割り込みと終了条件 |
| --- | --- |
| 1. `Reflex` | 転倒するともがきます。直前の手動指令を破棄するため、復帰後に動かすには新しい指令が必要です。 |
| 2. `ManualControl` | リモコンや USB からの操作です。標準では最終入力から移動・停止は 3秒、ポーズやダンスは 10秒間有効です。 |
| 3. `Conversation` | 声で指示した移動・旋回は標準で最長 10秒。時間指定のないおすわりや伏せは、次の動作や停止まで保ちます。手動操作・転倒反射・WebSocket 切断で中断した動作は再開しません。 |
| 4. `Autonomous` | 通常は中立で待機します。手のひらでのしぐさはこの優先度で 1回ずつ実行します。`autonomousEnabled` を有効にすると連続で体をくねらせます。 |

### 表情と画面

| コンポーネント | 役割と注意点 |
| --- | --- |
| [FaceController](src/FaceController.h) | 7種類の表情、視線、まばたき、再生音の強さに合わせた目の動きを管理します。手のひらでの自動表情は通常の中立顔のときだけ設定できます。 |
| [DisplayAdapter](src/DisplayAdapter.h) | 図形・文字・ビットマップを描くための共通インターフェースです。 |
| [Glass2DisplayAdapter](src/Glass2DisplayAdapter.h) | Unit Glass2 の透明 OLED に描画します。顔と情報表示が同じ画面を共有します。 |
| [DisplayContentRouter](src/DisplayContentRouter.h) | 受信した画像、`semantic.kind` に対応する描画処理、代替テキストの順に試します。 |
| [DisplayCanvas](src/DisplayCanvas.h) | 画面と同じ論理座標で描ける、一時的な 1ビット描画領域です。 |
| [WeatherRenderer](src/renderers/WeatherRenderer.h) | サンプルでは `bot.onDisplayContent("weather", ...)` で `renderWeather` を登録し、天気アイコンや気温を `DisplayCanvas` に描きます。 |
| [DisplayController](src/DisplayController.h) | 表示データをコピーし、警告 → 通常の情報 → 顔の順に優先します。ほかの表示に隠れている間も表示期限は進みます。 |
| [DisplayPresentation](src/DisplayPresentation.h) | 画像の寸法・フレーム・表示時間・優先度をまとめます。1件につき最大 8フレーム、合計 8 KiB です。 |

### 会話と音声

**「おすわり」** と話しかけると、サーバーは `metadata.motion.name` に `sit` を指定して返します。サンプルでは `bot.mapMotion("sit", "crouch")` でこの名前をしゃがむ動作に対応づけており、音声の再生が終わっても座ったままになります。`YadokariBot` は応答ごとに最初の有効な動作を 1件だけ選び、次の更新で実行を要求します（手動操作があればそちらが優先されます）。

| コンポーネント | 役割と注意点 |
| --- | --- |
| [MicrophoneInput](src/MicrophoneInput.h) | 標準は 16 kHz / 16ビット / モノラル。常時入力では 512サンプルずつキューに入れます。PTT 録音は PSRAM に最大 30秒分をため、Bot 経由で送信します。 |
| [WebSocketClient](src/WebSocketClient.h) | 専用タスクで常時入力を `data`、PTT 録音を 1件の `invoke` として送信します。テキストとPTT 録音は送信待ちの 1枠を共有し、切断時に破棄されます。受信した音声や画像をデコードして本体に渡します。 |
| [NetworkStatus](src/NetworkStatus.h) | Wi-Fi と WebSocket の接続状態、各設定の保存結果を保持します。保存に成功しても接続が完了していない場合があります。 |
| [WsHost](src/WsHost.h) | 接続先の先頭に `ws://` または `wss://` があれば、ホスト名と分離します。 |
| [ResponseStreamReader](src/ResponseStreamReader.h) | `transaction_id` で応答を追跡し、開始と各チャンクから `ResponseChunk` を生成します。 |
| [ResponseChunk](src/ResponseChunk.h) | 表情・動作・制御タグ・音声形式などを保持します。音のない応答にも指示が入ります。独自の受信処理では `staleResponse` を確認してください。 |
| [NameMap](src/NameMap.h) | 表情名と動作名を、`bot.mapFace()` や `bot.mapMotion()` で登録した別名 → 本体の標準名の順に解決します。 |
| [SpeakerOutput](src/SpeakerOutput.h) | PCM をバッファリングして再生し、音の強さを目や脚の動きに渡します。再生中はスピーカーが共有 I²S バスを使います。常時入力でサーバーに接続中なら、再生終了から約 350 ms 後に `YadokariBot` が録音を再開します。 |
| [ControlTagRouter](src/ControlTagRouter.h) | `final` を待たず、応答チャンクの受信時に `control_tags` を名前で振り分けます。`metadata.display` の表示要求は `DisplayContentRouter` が扱います。 |

## 💻 独自ファームウェアの開発

同梱の `examples/firmware` をそのまま使うだけでなく、`YadokariBot` をライブラリーとして組み込んで独自のファームウェアを作ることもできます。

### ライブラリーとして使う（最小構成の例）

本体は PlatformIO の `espressif32@8.0.0` に含まれる Arduino-ESP32 3.3.12（ESP-IDF 5.5.5）を使います。以下は自分のプロジェクトと `YadokariBot/` を同じ親フォルダーに置く場合の `platformio.ini` です。配置に合わせて `lib_deps` を変更してください。

```ini
[env:atoms3r-cam]
platform = espressif32@8.0.0
board = m5stack-atoms3
framework = arduino
board_build.arduino.memory_type = qio_opi
monitor_speed = 115200
build_unflags = -std=gnu++11
build_flags =
    -std=gnu++17
    -DARDUINO_LOOP_STACK_SIZE=16384
    -DARDUINO_USB_MODE=1
    -DARDUINO_USB_CDC_ON_BOOT=1
    -DBOARD_HAS_PSRAM
lib_deps =
    symlink://../YadokariBot
```

次の `src/main.cpp` は脚と BLE リモコンだけを使う最小構成です。登録する機器のオブジェクトは Bot が動いている間、保持してください。

```cpp
#include <M5Unified.h>
#include <YadokariBot.h>

yadokaribot::Unit8Servos4LegAdapter body;
yadokaribot::BleController ble;
yadokaribot::YadokariBot bot;
bool started = false;

void setup() {
    M5.begin();
    yadokaribot::Config config;
    // 保存した脚の補正と接続設定を使う場合は次の行を有効にします。
    // yadokaribot::ConfigStore::load(config);
    body.configureSharedBus(config.servoI2cAddr, config.servoInvert, config.servoNeutralDeg, config.legTrimDeg);
    bot.useBody(&body);
    bot.addInput(&ble);
    started = bot.begin(config);
}

void loop() {
    M5.update();
    if (started) bot.update();
    delay(1);
}
```

[Config](src/Config.h) の `minWalkCycleMs`（前後）と `minTurnCycleMs`（旋回）は脚が一巡する最短時間です。値を大きくすると最高速が下がります。I²C の既定は SDA が G2、SCL が G1、Glass2 が `0x3C`、U222 が `0x25` です。

### 独自のふるまいを追加する

次の 3つは [examples/firmware/src](examples/firmware/src) にある、`main.cpp` と同じ階層の実装例です。

| サンプルのコンポーネント | ライブラリーとの連携 |
| --- | --- |
| [HeldIdleBehavior](examples/firmware/src/HeldIdleBehavior.h) | `bot.update()` の後に `PostureMonitor` の状態を読みます。手に乗っている間は `bot.motion()` と `bot.face()` で、もぞもぞ動いたり、伸びをしたり、眠そうな顔をしたりします。 |
| [LedStrip](examples/firmware/src/LedStrip.cpp) | `ble.onCommand("PIX", ...)` と `bot.onControlTag("led", ...)` の両方から点灯パターンを同じキューに入れ、`loop()` 内の `ledstrip::update()` で最新の指示を反映します。 |
| [LegCalibration](examples/firmware/src/LegCalibration.h) | BLE と USB の `TRIM` 指令を処理します。脚が中立のときに補正を試し、`TRIM SAVE` で `ConfigStore` に保存します。 |

- **タスクと接続状態** — ESP32-S3 では WebSocket の送受信はコア 0、録音と再生はそれぞれコア 1 の専用タスクで動きます。再接続中も通信タスクは動くため、接続確認には `bot.isServerConnected()` を使います。
- **コールバックの実行場所** — BLE の `onCommand()` は BLE タスク、WebSocket の受信処理は通信タスクで動きます。引数の文字列・JSON・PCM は呼び出し中だけ有効です。必要な値をコピーしてキューに渡し、I²C への書き込みは `loop()` で行ってください。
- **登録のタイミング** — 別名、BLE コマンド、制御タグ、専用の描画処理は `bot.begin(config)` の前に登録します。`bot.onResponseChunk()` と `bot.websocket().onResponseChunk()` は同じ通知先を共有し、最後の登録が有効になります。
- **応答の終了と停止** — `final` が届いても、再生待ちの音が残る間は会話用の表情やしぐさが続きます。WebSocket の `type: "stop"` は応答を中断します。声で指示した姿勢も中立に戻すには、動作名 `stop` を送ります。

### 開発用の USB シリアルコマンド（115200 bps）

| 入力 | 動作 |
| --- | --- |
| `i` / `?` | 状態表示 / ヘルプ |
| `w` / `s` / `a` / `d` | 前進 / 後退 / 左旋回 / 右旋回 |
| `n` | 停止して中立に戻る |
| `c` / `x` / `u` | しゃがむ / ダンス / うにうに |
| `POSE wave_hand` / `FACE happy` | 右手を振る / 笑顔にする |
| `TRIM` | 補正値を左前 FL、右前 FR、左後 RL、右後 RR の順に表示 |
| `TRIM RL +1` | 中立時に左後脚の補正値を +1° に設定。正で開き、負で閉じる |
| `TRIM SAVE` / `TRIM UNDO` / `TRIM RESET` | 全脚を保存 / 保存値に戻す / 全て 0° を試す |
| `HELD OFF` / `HELD ON` | 手のひらでの反応を休止 / 再開 |
| `HELD SLEEP 10` | 手のひらで眠くなるまでの時間を60秒から10秒に短縮。`HELD SLEEP 60` または再起動で元に戻る |
| `GESTURE fidget` | 待機中に 1回だけ動かす。`twitch`、`fidget`、`stretch`、`tuck`、`breathe` の 5種類 |
| `m` / `t こんにちは` | マイクのミュート切り替え / サーバーにテキストを送信 |

`HELD OFF` でも `i` の `[Hand]` 行で手持ち判定（`held`）と最近の揺れ（`recent`）を確認できます。`[Hand] busy` が出たら、停止操作から約 3秒待つか、会話・録音・脚の調整を終えてから試してください。

## 📚 もっと詳しく

PlatformIO パッケージにはライブラリー、[サンプル](examples/firmware/src/main.cpp)、[YadokariDeck](tools/yadokari_deck/index.html)、[電源ガイド](docs/power_ja.md)が入っています。リポジトリには次の資料もあります。

- `hardware/README_ja.md` — 印刷データ、組み立て動画、配線図
- [個別の STL](hardware/stl/) — ボディーとクラウンを1個ずつ、脚を4本、左右共通のサーボカバーを2枚
- `hardware/yadokari-bot.blend` — Blender で開ける完成モデル
- [YadoCarry](hardware/carry/README_ja.md) — ストラップホルダー兼スタンド
- `tools/yadokari_stick/README_ja.md` — YadokariStick の作り方と画面例
- `examples/server/` — AIAvatarKit を使った Python サーバー例
- `docs/motion_ja.md` ・ `docs/display_ja.md` — 表情、動作、LED のタグと天気の表示
- `docs/architecture_ja.md` — 更新順序、BLE プロトコル、サーバー応答の処理

## 🤖 ロボットを作ってみたいきみへ

YadokariBot に興味を持ってくれてありがとう！

ロボット作りはとても楽しいけれど、3Dプリンターの熱いところにさわるとやけどをしたり、電気のつなぎ方をまちがえると火事になったりすることもあります。かならず大人といっしょに作ってね。

さて、もしきみも自分だけのオリジナルロボットを作ってみたいと思ったら、まずは頭の中にあるイメージを、言葉や絵にしてみよう。

「しっぽがふりふり動いたらかわいいな」とか、「空き箱で作ったロボットを歩かせたいな」とか、そんな小さな思いつきからでいいんだ。

どうやって実現するかは、今はわからなくても大丈夫。AIに相談しながら、むずかしい技術の問題もひとつずつ解決していけるよ。

きっと、思いどおりにいかないことがたくさん出てくると思う。でも、そのたびに「どうしてだろう？」と考えたり、調べたり、ためしたりすることで、新しい発見があるんだ。そうしているうちに、ロボットを動かすための技術や仕組みが、少しずつわかるようになっていくよ。（実は、わたしも今まさにその途中なんだ！）

**どんなロボットでも、自分で考えて作り上げたら、きみはもう立派なロボットクリエイターだ！**

## 📝 ライセンス

Copyright 2026 uezo

オリジナルのソフトウェア、ハードウェア設計データ（Blender、STL、3MF）、ドキュメントは [Apache License 2.0](LICENSE) で公開しています。再配布の際は第4条と [NOTICE](NOTICE) をご確認ください。依存ライブラリーにはそれぞれのライセンスが適用されます。

製作例やキットにクレジットを添えるときは、こちらをどうぞ。

> YadokariBot by uezo
