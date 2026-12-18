# EffectFake

ScriptClient のローカルコマンドです。サーバーや他のプレイヤーには適用されません。

- `/effectfake give speed`：30 秒間付与
- `/effectfake give night_vision Infinity 2 false`：最大時間、増幅値 2、パーティクルなし
- `/effectfake clear speed`：指定した効果だけ削除
- `/effectfake clear`：すべての効果を削除

コマンドの入力は秒、`duration` の既定値とハンドラー内の値はティックです。
開発時はリポジトリ内のこのディレクトリで `tsc --noEmit` を実行します。
