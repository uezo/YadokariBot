# ヤドカリの表情・動作・カスタムタグを指定する

[English](motion.md)

手に持ったときのしぐさは、サーバーに接続せずに試せます。[手の中での単発モーション](#手の中での単発モーション)を参照してください。

[ファームウェア例](../examples/firmware/src/main.cpp) は、[接続先のサーバー](display_ja.md#サーバーへの接続) から届く `avatar_control_request.face_name` で表情を、`metadata.motion` で動作を指定します。[サーバー例](../examples/server/run.py) では、LLM が返した `<answer>` 内の最初の有効な `<motion>` タグを [motion.py](../examples/server/motion.py) が `metadata.motion` に変換します。本体は会話のテキストや XML タグを解析しません。

```xml
<answer><face name="joy" /><motion name="wave_hands" />やっほー！</answer>
```

## 名前の対応付け

サーバーと本体で名前が異なる場合は、アプリの `setup()` で `bot.begin(config)` の前に別名を登録します。第1引数がサーバーの名前、第2引数が本体の名前です。

```cpp
bot.mapFace("joy", "happy");
bot.mapFace("fun", "happy");
bot.mapFace("sorrow", "struggling");
bot.mapFace("relaxed", "sleepy");
bot.mapMotion("sit", "crouch");
bot.mapMotion("wave_hands", "wave_hand");
```

登録した別名を優先し、登録がなければ本体の同名の表情・動作を使います。どちらも英字の大文字と小文字を区別しません。未知の名前は無視し、現在の表情や動作を維持します。

本体の表情名は `neutral`、`happy`、`surprised`、`struggling`（`><`）、`sleepy`、`walking`、`angry` です。

本体の会話用の表情は発話の終了に合わせて解除します。サーバーの `avatar_control_request.face_duration` は、アプリが `onResponseChunk` で `chunk.faceDurationSec` として参照できます。標準の表情制御では表示時間に使いません。

## 指示の送信例

まず `start` で応答を開始します。応答ごとに新しい `transaction_id`（1〜64バイトの文字列）を指定します。

```json
{ "type": "start", "transaction_id": "example-001" }
```

次に、同じ `transaction_id` の `chunk` に `metadata.motion` を一度だけ付けます。次の例では2秒間前進します。

```json
{
  "type": "chunk",
  "transaction_id": "example-001",
  "metadata": {
    "motion": { "name": "forward", "duration_ms": 2000 }
  }
}
```

`transaction_id` はどちらのメッセージでも最上位に置きます。クライアントは応答ごとに最初の有効な動作だけを受け付けます。未知の名前の後でも、同じ応答の次の `chunk` で有効な動作を指定できます。同じ ID で `start` を再送しても動作は繰り返しません。`voice_text_tag` を付ける場合は `answer` を指定します。`metadata.is_guardrail_triggered` が `true` の場合は動作を無視します。

音声データを含まない `chunk` でも、受信後のメインループで動作を開始します。動作自体は表情を変えません。同じ `chunk` で `avatar_control_request.face_name` を指定すれば、笑顔で手を振るなどの組み合わせもできます。

## 応答をアプリで受け取る

`bot.onResponseChunk()` は起動前後に登録できます。`start` と `chunk` の両方で呼ばれます。新しい有効な応答の開始時だけ `startsResponse` が `true` になります。古い応答は `staleResponse` で除外し、音声の処理前に `pcmSamples` を確認します。

```cpp
bot.onResponseChunk([](const yadokaribot::ResponseChunk& chunk) {
    if (chunk.staleResponse) return;
    if (chunk.startsResponse) Serial.println("Response started");
    if (chunk.faceName) Serial.println(chunk.faceName);
});
```

コールバックは WebSocket の受信タスクで実行されます。後で使う PCM、文字列、JSON 属性は呼び出し中にコピーしてください。特定のタグだけを扱う場合は、下記の `bot.onControlTag()` が使えます。

## カスタムタグ

アプリ固有の指示は `bot.begin(config)` の前に登録します。たとえば [ファームウェア例](../examples/firmware/src/main.cpp) では、[LED のハンドラー](../examples/firmware/src/LedStrip.cpp)を次の1行で登録します。

```cpp
bot.onControlTag("led", ledstrip::handleTag);
```

サーバーでは AIAvatarKit の `register_control_tag` にタグ名を登録し、プロンプトに使い方を追加します。[LED の例](../examples/server/led.py) は、応答ごとに `<answer>` 内の最初の有効な LED 指示だけを通します。表情や動作と併用できます。 `name` に `gaming`、`comet`、`breathe`、`candle`、`off` のいずれかを指定するか、`pixels` に半角数字15桁を指定します。両方は指定できません。

```xml
<answer><face name="joy" /><motion name="wave_hands" /><led name="candle" />ゆらゆら。</answer>
```

AIAvatarKit はタグを解析し、`chunk` の最上位にある `control_tags` 配列に入れます。上の `start` に続く LED 指示の例です。

```json
{
  "type": "chunk",
  "transaction_id": "example-001",
  "control_tags": [{"name": "led", "attributes": {"name": "candle"}}]
}
```

- 受信中の応答と同じ ID の `chunk` が対象です。音声がない場合も `final` を待たずに処理します。`voice_text_tag` は `answer`、未指定、`null` のいずれかを使います。ガードレールが発動したチャンクは対象外です。
- タグ名は大文字と小文字を区別します。同名を再登録すると最後のハンドラーが有効になります。受信したタグを配列順に処理し、未登録の名前や不正な形式は無視します。
- ハンドラーの型は `void handler(JsonObjectConst attributes)` です。WebSocket 受信タスクで呼ばれ、JSON はコールバック内だけ有効です。後で使う値はコピーしてください。LED の例では点灯パターンを BLE と共有するキューに渡し、メインループの `ledstrip::update()` で I²C に書き込みます。

## 動作名と時間

新しい動作が届くと、実行中の動作から切り替わります。発話が終わっても、動作指定のない次の応答が届いても、実行中の動作は続きます。

| 本体の動作名 | 動作 | `duration_ms` 省略時 | `duration_ms` 指定時 |
|---|---|---|---|
| `forward` / `backward` | 前進 / 後退 | タイムアウトまで | 指定時間とタイムアウトの短い方 |
| `turn_left` / `turn_right` | 左旋回 / 右旋回 | タイムアウトまで | 指定時間とタイムアウトの短い方 |
| `crouch` / `prone` | お座り / 伏せ | 次の動作まで維持 | 指定時間だけ維持 |
| `wave_hand` | 右手を振る | 4往復で1回（2.82秒） | 同左 |
| `dance` | ダンス | 1回（3秒） | 同左 |
| `wiggle` | うにうに | 1回（2.4秒） | 同左 |
| `stop` | 停止して直立 | 次の更新で会話動作を停止 | 同左 |

前進・後退・左右旋回は、BLE のスティックを各方向に最大まで倒したときと同じ入力（±1.0）で動きます。音声・BLE・USB・C++ API には共通の[歩行周期の設定](../src/Config.h)が適用されます。`minWalkCycleMs` は前後移動、`minTurnCycleMs` は左右旋回の最短周期です。値を大きくすると最高速が下がります。移動指示の有効時間は従来どおりです。

移動・旋回のタイムアウトは既定で10秒です。`bot.begin(config)` の前に `config.conversationMoveTimeoutMs` をミリ秒単位で設定できます。0 を設定すると既定の10秒を使います。

`duration_ms` は 1〜4,294,967,295 の整数です。単発動作は有効な時間を指定しても1回で終了します。不正な時間の指示は無視します。`stop` は時間に関係なく受け付けます。

## 停止と優先順位

**「止まって」「立って」「元に戻って」には `stop` を使います。** 新しい応答の `start` に続けて、同じ ID の `chunk` で `metadata.motion.name` に `stop` を指定します。移動や手振りを中断したり、お座りや伏せを解除したりして直立に戻り、その返答中は会話の身振りも休みます。WebSocket の `type: "stop"` は応答の中断用で、移動は止まりません。

サーバーに接続した連続入力モードでは、音声の再生中はマイクが止まり、再生終了から約350ミリ秒後に入力が再開します。すぐに止めたいときは [YadokariDeck](../tools/yadokari_deck/index.html) の「停止・中立」か USB シリアル（115200 bps）の `n` を使ってください。

優先順位は、姿勢センサーによる反応、手動操作、会話、待機動作の順です。会話中は `metadata.motion` の動作を発話に合わせた身振りより優先します。手動操作や転倒時の反応、WebSocket の切断で、実行中の会話の動作を取り消します。手動操作の終了後や再接続後に、取り消した動作が再開することはありません。

転倒時の反応が始まると、それまでの手動操作を取り消します。反応中に届いた手動の動作指令も破棄します。復帰後に届いた指令は有効です。BLE のスティックを倒し続けていると、操作画面が指令を繰り返し送るので、復帰後に再び動きます。テスト用の `simulateEvent(PostureEvent::PickedUp)` もこの優先順位で動きます。実際に手に持ったときの判定は手動操作に影響しません。

相づち（`ack`）の音声では、音声再生と表情の更新だけを行い、発話に合わせた傾きや手振りは始めません。通常の本回答（`answer`）では身振りを使います。移動・旋回を指定した返答では、短い移動が発話より先に終わった場合も、その返答中は身振りを休みます。

同じ応答で次の発話を待つ間は、表情と身振りを維持します。最後の音声を送ったら、同じ `transaction_id` で `final` を送ってください。本体は `final` の受信と音声の再生完了がそろうと、会話用の表情と身振りを解除します。`final` が届かない場合も、最後の `start` または `chunk` から10秒以上経ち、音声が残っていなければ解除します。

デバッグログが有効なとき、シリアルに `Motion: forward (accepted)` と出ると、次のモーション更新で前進に切り替わります。`Motion: forward (busy)` は手動操作や姿勢反応が優先されたことを示し、その前進指示は破棄されます。BLE のスティックを離したときの停止指示も、既定では3秒間、手動操作として優先されます。

## 手の中での単発モーション

[ファームウェア例](../examples/firmware/src/main.cpp)では、手に持つと待機中にときどき脚が動きます。USB シリアルで `HELD OFF` を送ると自動反応を休止し、`HELD ON` で再開します。手触りを比べるには、自動反応を休止してから以下のコマンドを1行ずつ送ります。どれも待機中に1回だけ動いて中立に戻ります。

| USB シリアル | C++ の `SmallGesture` | 動き | 時間 |
|---|---|---|---|
| `GESTURE twitch` | `Twitch` | 片方の前脚を12°開く | 0.3秒 |
| `GESTURE fidget` | `Fidget` | 左右の前脚を時間差で16°ずつ開く | 0.8秒 |
| `GESTURE stretch` | `Stretch` | 4本の脚を順に18°ずつ開く | 1.5秒 |
| `GESTURE tuck` | `Tuck` | 両前脚を10°閉じる | 0.7秒 |
| `GESTURE breathe` | `Breathe` | 前脚と後脚を時間差でゆっくり10°開く | 2秒 |

角度は中立からの指令値です。脚ごとの補正はドライバーが適用します。`bot.motion().startSmallGesture(yadokaribot::SmallGesture::Twitch, true)` のように第2引数を `true` にすると左右が入れ替わります。IMU がない機体でも呼び出せます。待機中に受け付けると `true`、ほかの動作や手動停止が優先されている間は `false` を返します。割り込まれたしぐさは再開しません。

### 自分のアプリで手持ち判定と組み合わせる

[`PostureMonitor`](../src/PostureMonitor.h) を `bot.begin(config)` の前に `bot.usePostureMonitor(&posture)` で登録します。常時うにうにする `config.autonomousEnabled` は既定の `false` のままにします。例えば、さっと持ち上げたときにすぐ表情を変え、手持ち状態を確認してから一度だけ前脚を動かすには、`loop()` の `bot.update()` の直後に次の処理を入れます。

```cpp
static bool gestureStarted = false;
if (posture.justLifted() && bot.motion().isIdle()) {
    bot.face().setExpression(yadokaribot::Expression::Surprised, yadokaribot::ExpressionSource::Idle, 500);
}
if (!posture.isHeld()) {
    gestureStarted = false;
} else if (!gestureStarted && posture.hasRecentHandMotion() && body.legTrimApplied()) {
    gestureStarted = bot.motion().startSmallGesture(yadokaribot::SmallGesture::Fidget);
}
```

脚が中立に戻って振動が収まると、手動停止が優先されている間も手持ちを検知できます。その間は `startSmallGesture()` が `false` を返すので、上の例では手の揺れが続いていれば次のループで再試行します。

`justLifted()` は静止状態から急に持ち上げた兆候を、`impactDetected()` は衝撃を検出した更新でだけ `true` になります。次の `update()` でリセットされるため、毎回確認してください。

`isHeld()` は、持ち上げた後に加速度と角速度の小さな変化が3区間（各約200ミリ秒）続くと `true` になります。判定後は、持ち替えなどの大きな動きや1区間の手ぶれでも手持ち状態が続きます。通常は約3秒間静止すると解除されます。脚の動作中と終了後約500ミリ秒は手の揺れを判定から外します。長い動作中も、最後に手の動きを検出してから最大5.5秒で解除されます。

自動反応の条件や種類はアプリ側で決めます。[HeldIdleBehavior.h](../examples/firmware/src/HeldIdleBehavior.h) では最初に `Fidget` で左右の前脚を動かし、次からは `Fidget`、`Stretch`、`Tuck` から選びます。既定では初回の動作開始から約60秒たつと、眠そうな顔で `Breathe` を中心に、ときどき `Twitch` を織り交ぜます。長く持っていても、時間の経過に合わせて待ち時間を延ばすことはありません。

眠り始めた姿勢から約30°以上傾いたり、勢いよく揺れたり、衝撃を受けたりすると、自動のしぐさを中断して目を覚まします。手持ち状態の判定は独立しており、手の中で目を覚ますと、その時点から次に眠くなるまでの時間を数え直します。

USB シリアルで `HELD SLEEP <秒数>`（正の整数）を送ると、眠くなるまでの時間を一時的に変更できます。`HELD SLEEP 10` で10秒に短縮し、`HELD SLEEP 60` または再起動で既定値に戻せます。`i` の `[Hand]` 行では、`sleepy` が現在の眠気の状態、`sleep_s` が設定した秒数です。

脚が止まってから約0.5秒待ち、`hasRecentHandMotion()` で再び3区間（約0.6秒）の小さな揺れを確認してから次のしぐさを始めます。待ち時間は最短で約1.1秒です。揺れが途切れると長くなります。この値は脚の動作中も `false` になるため、実行中のしぐさを止める条件には使いません。

衝撃を検出すると自動のしぐさを中断します。衝撃だけでは手持ち状態を解除しません。机にそっと置くと途中のしぐさが最後まで続く場合もありますが、自分の振動だけで次のしぐさは始めません。

[main.cpp](../examples/firmware/src/main.cpp) では会話中、音声再生中、PTT 録音中、脚の補正を反映している間は自動反応を休ませます。この間に USB で `GESTURE` を送った場合も `[Hand] busy` と表示し、その指示を破棄します。

実機で判定だけを試すときは `HELD OFF` を送ります。標準のログ設定では、持ち上げの兆候を `[Hand] lift=1`、手持ち状態の変化を `[Hand] held=1` と `[Hand] held=0`、衝撃を `[Hand] impact=1` で確認できます。`HELD ON` で自動のしぐさが始まると、`[Hand] start=fidget` のように動作名が出ます。机の上でのタイピング、持ち上げて手のひらで支えたとき、静かに置き直したときのログを比べてください。判定のしきい値は [PostureMonitor.cpp](../src/PostureMonitor.cpp) 冒頭の仮設定です。
