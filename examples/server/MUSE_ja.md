# run.py に Muse を追加する

[English](MUSE.md)

[標準サーバー](run.py)を起動できたら、[muse.py](muse.py) を使って調査依頼・進捗確認・Glass2 の天気表示を追加できます。変更するのは `.env` と `run.py` です。記憶の保存は任意です。

## 1. 接続先を設定する

既存の `.env` に次の2項目を設定します。URL は自分の Muse プロキシの API ルートに置き換えてください。

```dotenv
MUSE_BASE_URL=https://muse.example.com/v1
MUSE_API_KEY=your-muse-key
```

依頼内容は指定した接続先に送られます。モデル名 `muse` と `session_id` を受け取り、Chat Completions のストリームに `muse_proxy.kind`（`progress`、`reply`、`cancel`）を付けて返せる接続先を使います。機体の `USER_ID` と `MUSE_SESSION_LABEL`（既定は `yadokari-session`）の組み合わせごとに同じチャットを再利用します。

## 2. ツールを登録する

`run.py` の import に追加します。

```python
from muse import register_muse
```

手順4の `register_led(app_websocket)` の直後に次の1行を追加します。

```python
close_muse = register_muse(llm, app_websocket)
```

`send_query_to_muse` で非同期に依頼し、`check_running_muse_tasks` で進捗を取得します。完了すると元の接続に結果を返します。天気の回答に含まれる `<display>` は [Glass2 の表示指示](../../docs/display_ja.md#天気予報を読み上げるとき) に変換されます。

**記憶も保存する場合**は、上の1行を `close_muse = register_muse(llm, app_websocket, memory=True)` に置き換えます。MemoryTool がユーザーごとの記憶を読み書きします。既定の保存先は `memories/yadokari` と `memories/shared` です。利用者ごとに別の `USER_ID` を割り当て、記憶ファイルと `.env` は公開しないでください。

## 3. 終了処理を追加する

手順5の `lifespan` を次の関数に置き換えます。終了時はセッションを閉じる前に Muse の処理を停止し、記憶の保存を有効にした場合は最大30秒待ちます。

```python
@asynccontextmanager
async def lifespan(app):
    try:
        yield
    finally:
        try:
            await close_muse()
        finally:
            try:
                for session_id in list(app_websocket.sessions):
                    await app_websocket.sts.finalize(session_id)
            finally:
                await app_websocket.sts.shutdown()
```

## 4. 動作を確認する

`examples/server` でいつもと同じコマンドを実行します。機体側の接続先は `/ws` のままです。

```sh
python -m uvicorn run:app --host 0.0.0.0
```

「明日の東京の天気を調べて」と頼みます。予報の回答に有効な表示タグが入ると、天気アイコンや気温が5秒間表示されます。進捗だけの通知では表示されません。
