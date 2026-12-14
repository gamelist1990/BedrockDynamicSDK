# 4 つの Probe の共通処理

BlockProbe・CraftProbe・InputProbe・StackProbe の起動状態、停止通知、ログの出力を
`session.hpp` にまとめています。これは一般の Mod に配る公開 API ではありません。
各ツールの収集処理・ネイティブ依存・DLL エクスポートは各プロジェクトに残っています。

- ログは従来どおり `Documents/PEXData/<名前>/<名前>.log`。保留できる行数は
  BlockProbe が 1,024、ほかは 512。上限を超えた新しい行はキューに入れません。
- 起動前は 0、起動中は 1、正常な停止は 3、失敗は 4。InputProbe のみ初期化後に 2 を返します。
  出力ファイルを開けない場合や最後の書き込みが失敗した場合も 4 です。
- 停止時は SDK の `Scope` で終了処理を先に呼び、そこで追加した行まで書き出します。
  レポートを開けない場合は `Result` で失敗を返します。

各プロジェクトの CMake は隣の `ProbeSupport`、次に指定した SDK の
`exsample/DevClient/ProbeSupport` を参照します。サンプルを単体でコピーする際は
このフォルダーも隣に置くか、同じ変更を含む SDK を指定してください。

## ホストだけでテストする

リポジトリのルートで次を実行します。テストは一時ディレクトリと仮のホストを使い、
ゲーム、Windows API、個別の Probe の収集処理は呼び出しません。

```sh
cmake -S exsample/DevClient/ProbeSupport/tests -B build-probe-tests
cmake --build build-probe-tests --config Release
ctest --test-dir build-probe-tests -C Release --output-on-failure
```
