# Glass2 に画像を表示する

[English](display.md)

Glass2 を正面から見た向きで画像を作ります。原点は左上、右が +X、下が +Y です。標準の取り付けでは、アダプターが `glass2Rotation = 2` で180度の回転を適用します。顔・静止画・アニメーションは同じ向きで表示されます。

Glass2 の画面は128×64ピクセルです。画像データは1ビットで、上の行から順に並べます。各バイトは上位ビットが左端、1が点灯です。1行のバイト数は幅を8で割って切り上げます。たとえば幅9ピクセルなら1行2バイトで、2バイト目は上位1ビットだけを使います。小さい画像は左上に表示され、余白は消灯します。

## ファームウェアから表示する

[ファームウェア例](../examples/firmware/src/main.cpp) と同様に `glass2.configureSharedBus(...)` でピンや回転を設定し、`bot.useDisplay(&glass2)` と `bot.begin(config)` で初期化します。`loop()` で `bot.update()` を呼びます。以下の例は `using namespace yadokaribot;` を前提とします。

```cpp
// 左上に F の字が正立すれば、取り付け方向もビット順も正しい。
const uint8_t letterF[] = {0xF8, 0x80, 0x80, 0xF0, 0x80, 0x80, 0x80, 0x00};
bot.display().showImage(8, 8, letterF, sizeof(letterF), 3000);
```

```cpp
const uint8_t rainA[] = {0x38, 0x6C, 0xC6, 0xFF, 0x00, 0x44, 0x88, 0x00};
const uint8_t rainB[] = {0x38, 0x6C, 0xC6, 0xFF, 0x00, 0x00, 0x44, 0x88};
const DisplayFrame frames[] = {
    {rainA, sizeof(rainA), 250},
    {rainB, sizeof(rainB), 250},
};
bot.display().showAnimation({8, 8, frames, 2, 5000, DisplayPriority::Normal});
```

`showImage` と `showAnimation` は受理した画像をコピーして `true` を返します。表示器が使えないときや、不正なサイズ・時間、メモリ不足などで受理できないときは `false` を返します。1件につき最大8コマ、画像データの合計は8 KiBまでです。各コマの寸法は共通で、表示時間はミリ秒です。

低バッテリー警告などには `DisplayPriority::Warning` を指定できます。通常表示と警告はそれぞれ最新の1件を保持し、両方が有効な間は警告を表示します。全体の表示時間とコマ送りは受理時点から進みます。警告が終わると、有効な通常表示があればその時点のコマに、なければ現在の表情に戻ります。

アプリ側で電池低下を検知する場合は、警告文を次のように表示できます。標準の配布サンプルには電池低下の自動判定はありません。

```cpp
DisplayRequest notice;
notice.durationMs = 5000;
notice.priority = DisplayPriority::Warning;
notice.semantic.text = "充電してください";
bot.display().show(notice);
```

## AIAvatarKit の会話中に表示する

サーバーが画面にも出すと決めた応答に、一度だけ `metadata.display` を付けます。`structured_content` はツールの生データとして自由に使えます。ロボットは `metadata.display` を表示指示として読み、同じメッセージに含まれる音声、表情、ツール通知や最終テキストも通常どおり処理します。

### アプリでレンダラーを選ぶ

[`src/renderers/`](../src/renderers/) には、受け取った情報を画像に変換する関数を置いています。使いたい関数をアプリで読み込み、`bot.begin(config)` より前に `semantic.kind` の値と対応付けます。[ファームウェア例](../examples/firmware/src/main.cpp) では天気を登録しています。

```cpp
#include <renderers/WeatherRenderer.h>

// setup() 内で登録
bot.onDisplayContent("weather", yadokaribot::renderers::renderWeather);
```

別の種類も同じ方法で追加できます。たとえば `{"kind":"progress","percent":65}` を横棒で表示するには、アプリに次の関数を用意し、`setup()` で `bot.onDisplayContent("progress", renderProgress);` を呼びます。

```cpp
bool renderProgress(JsonObjectConst content, yadokaribot::DisplayCanvas& canvas) {
    const int percent = content["percent"] | -1;
    if (percent < 0 || percent > 100) return false;
    const int y = (canvas.height() - 12) / 2;
    canvas.drawRect(0, y, canvas.width(), 12, TFT_WHITE);
    canvas.fillRect(2, y + 2, (canvas.width() - 4) * percent / 100, 8, TFT_WHITE);
    return true;
}
```

関数には `content.semantic` 全体と、画面と同じ大きさの黒い1ビットキャンバス（`M5Canvas`）が渡されます。左上を原点に描画し、完成したら `true`、表示できないときは `false` を返します。同じ種類を再登録すると最後の関数が使われます。

この関数は WebSocket の受信タスクで動きます。通信や待ち時間の長い処理は避け、JSON とキャンバスは関数内だけで使ってください。画像は関数が戻った直後にコピーされ、メインループが実際の画面を更新します。回転や `flush()` はアダプターが担当します。

### 天気予報を読み上げるとき

[Muse 拡張](../examples/server/muse.py) では、Muse が調べた予報をユーザーに伝えるとき、ヤドカリの応答に次のような制御タグを入れます。

```xml
<answer><display kind="weather" condition="rain" temperature_c="18" />明日の東京は雨で、最高気温は18度だよ。</answer>
```

この拡張は天気の名称と −100〜100°C の気温を個別に検証し、どちらかが有効なら次の本文付き `answer` に `metadata.display` を付けます。応答ごとに最大1回で、既存の表示指示は上書きしません。表示時間は5秒です。

### サーバーへの接続

サーバーを使う場合は [secrets.h.example](../examples/firmware/src/secrets.h.example) を同じディレクトリの `secrets.h` にコピーし、Wi-Fi の設定と、`WS_HOST` にホスト名か IP アドレス、`WS_PATH` に `/ws` を指定します。BLE で保存した接続先があれば、そちらが優先されます。

`secrets.h` がなくてもビルドできます。保存済みの設定を読み込んだ時点で接続先が空なら、サンプルはマイクとスピーカーの初期化を省きます。**この状態で BLE から初めて接続先を保存した場合は、音声を使う前に本体を再起動してください。** サーバーへの接続自体は保存後すぐに始まります。

BLE の `WS` コマンドではホスト名の先頭に `wss://` または `ws://` を付けて接続方式を指定できます。たとえば `WS wss://example.com|8443|/ws` はポート8443で SSL を有効にします。接頭辞を省略すると、ポートが同じなら現在の設定を維持し、ポートを変更した場合は443でのみ SSL を有効にします。`secrets.h` の `WS_HOST` には接頭辞を付けず、TLS の有無を `WS_USE_SSL` で設定してください。

| 接続先の例 | `WS_HOST` | `WS_PORT` | `WS_USE_SSL` |
|---|---|---|---|
| 同じ LAN 内の開発用 PC | `my-pc.local` | `8000` | `false` |
| HTTPS で公開したサーバー | `example.com` | `443` | `true` |

[サーバーのセットアップ手順](../README_ja.md#サーバー例と接続設定)に沿って [run.py](../examples/server/run.py) を起動します。標準ではモールス音で返事をします。言葉でしゃべらせる手順も同じページにあります。表情、動作、LED はどちらのモードでも使えます。天気を表示する場合は [Muse の組み込み手順](../examples/server/MUSE_ja.md) を参照してください。

接続先は `ws://<server-ip>:8000/ws` です。`<server-ip>` は PC の LAN 内の IP アドレスに置き換えます。機体には `0.0.0.0` を指定しません。信頼できるネットワーク内で使ってください。`ws://` は平文通信で、サンプルは `wss://` でもサーバー証明書を検証しません。`.env`、`secrets.h`、記憶ファイルは非公開にします。

### 表示データの形式

たとえば「東京は雨で18度です」と話すタイミングで、該当する応答に次のデータを添えます。

```json
{
  "type": "chunk",
  "metadata": {
    "display": {
      "duration_ms": 5000,
      "content": {
        "semantic": {
          "kind": "weather",
          "condition": "rain",
          "temperature_c": 18,
          "text": "東京は雨、18°C"
        }
      }
    }
  }
}
```

AIAvatarKit のサーバー側では、送信する `AIAvatarResponse` のほかのメタデータを保ったまま追加できます。文字のお知らせだけなら、次の Python の例で送れます。

```python
def attach_display_text(response, text, duration_ms=5000):
    response.metadata = {
        **(response.metadata or {}),
        "display": {
            "duration_ms": duration_ms,
            "content": {"semantic": {"text": text}},
        },
    }
```

`content` に同時に複数の表現を入れると、ロボットは次の順で最初に使えるものを表示します。

1. **`bitmap`** はサーバーで描いた画像・アニメーションです。`width`、`height`、`frames` の形式は下の例と共通です。画像が画面をはみ出す場合や、デコードできない場合は次の表現を試します。
2. **`semantic.kind`** に対応するレンダラーをアプリが登録していれば、その関数で画像を作ります。[`renderWeather`](../src/renderers/WeatherRenderer.cpp) は晴れ（`sunny` / `clear`）、曇り（`cloudy` / `overcast`）、雨（`rain` / `rainy`）、雪（`snow` / `snowy`）のアイコンと、数値の `temperature_c` を表示します。アイコンと気温は片方だけでも使えます。
3. **`semantic.text`** はそのまま表示する文字列です。種類が未登録のときや、登録された関数が `false` を返したときにも使われます。Glass2 は日本語に対応し、画面幅で折り返します。文字列は最大255バイトまでUTF-8の文字単位で取り込み、画面に収まる行を表示します。

`duration_ms` は表示全体の有効期間で、正の整数を指定します。`priority` は同じ階層に `"normal"`（既定）または `"warning"` を指定できます。有効な表示内容がなければ現在の画面が続きます。

サンプルのビルドで使用した ESP32 版 WebSockets の受信上限は 15 KiB です。Base64 化した音声、画像、JSON 全体をこの枠に収めます。大きな画像は音声を含まないメッセージに分けてください。

## WebSocket で画像を単独送信する

ロボットとの既存の接続に、次の JSON を1つのテキストメッセージとして送ります。`data` は各コマの画像バイト列を Base64 にしたものです。この例では8×8の雨雲が250msごとに切り替わり、5秒間動きます。温度の数字や単位もサーバー側で同じ画像に描き込めます。

```json
{
  "type": "display",
  "width": 8,
  "height": 8,
  "duration_ms": 5000,
  "priority": "normal",
  "frames": [
    {"data": "OGzG/wBEiAA=", "duration_ms": 250},
    {"data": "OGzG/wAARIg=", "duration_ms": 250}
  ]
}
```

静止画は `frames` に1件だけ入れます。その場合はコマごとの `duration_ms` を省略できます。全体の `duration_ms` は必須です。`priority` は `normal`（既定）または `warning` です。
