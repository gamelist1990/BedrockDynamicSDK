# DevClient

開発・検証用の独立したサンプルです。各行は別々の DLL で、ひとつの Mod としてまとめて動かす構成ではありません。

## 公開 SDK を使うサンプル

| サンプル | この変更で扱う範囲 |
| --- | --- |
| [ClientInfoProbe](ClientInfoProbe/README.md) | `Mod::onEnable` で `system().runInterval` を登録。60 tick ごとにローカルプレイヤーの FPS / ping / CPS / device を記録し、無効化時にタイマーを破棄します。 |
| [ContentLogProbe](ContentLogProbe/README.md) | `Mod::onPlayerSpawn` で初回の有効なプレイヤーだけを処理。再有効化時は完了通知と書き込み済み状態をリセットします。 |
| [ModSettingsDemo](ModSettingsDemo/README.md) | `SettingsPage` と `Setting` を使う7種類の設定例。文字列入力と PNG プレビューを含め、サンプルから非公開の設定ヘッダーへの依存をなくしました。 |

SDK ルートの `./build-linux.sh` はこのうち ClientInfoProbe と ModSettingsDemo をビルドします。ContentLogProbe は個別ビルドです。各サンプルの CMake ソースディレクトリは `exsample/DevClient/<名前>` です。

## 専用ツールのアプリ層

以下のツールも、状態管理・入力の検証・ログや結果の表示を新しい構成に移行しています。ゲームとの接続を担う既存アダプター、対象バージョン、専用コマンドの権限は変更していません。

| ツール | 移行した部分 |
| --- | --- |
| [CheckSig](CheckSig/README_ja.md) | 結果表示とJSONL履歴を独立させ、ログを退避できなかった場合は元のログを保持。 |
| [BlockProbe](BlockProbe/) | [共通ヘルパー](ProbeSupport/README.md)で、起動・停止と結果の保存を管理。 |
| [CraftProbe](CraftProbe/) | 同じヘルパーでジョブの状態とレポートを管理。 |
| [InputProbe](InputProbe/) | 同じヘルパーで停止時に最後の記録を保存。 |
| [StackProbe](StackProbe/) | 同じヘルパーで開始・停止・エラーの扱いを統一。 |
| [Fake](Fake/README_ja.md) | 診断のライフサイクルと通常メッセージの入力検証を分離。 |
| [Top](Top/README.md) | 設定の読み込み、入力の検証、結果表示を SDK の `Result` で統一。 |
| [GlobalResourcePack](GlobalResourcePack/README_ja.md) | 状態表示を単一の項目定義から生成し、変化をイベントで通知。 |
