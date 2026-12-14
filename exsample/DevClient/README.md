# DevClient

開発・検証用の独立したサンプルです。各行は別々の DLL で、ひとつの Mod としてまとめて動かす構成ではありません。

## 公開 SDK を使うサンプル

| サンプル | この変更で扱う範囲 |
| --- | --- |
| [ClientInfoProbe](ClientInfoProbe/README.md) | `Mod::onEnable` で `system().runInterval` を登録。60 tick ごとにローカルプレイヤーの FPS / ping / CPS / device を記録し、無効化時にタイマーを破棄します。 |
| [ContentLogProbe](ContentLogProbe/README.md) | `Mod::onPlayerSpawn` で初回の有効なプレイヤーだけを処理。再有効化時は完了通知と書き込み済み状態をリセットします。 |
| [ModSettingsDemo](ModSettingsDemo/README.md) | `SettingsPage` と `Setting` を使う7種類の設定例。文字列入力と PNG プレビューを含め、サンプルから非公開の設定ヘッダーへの依存をなくしました。 |

SDK ルートの `./build-linux.sh` はこのうち ClientInfoProbe と ModSettingsDemo をビルドします。ContentLogProbe は個別ビルドです。各サンプルの CMake ソースディレクトリは `exsample/DevClient/<名前>` です。

## 従来の専用ツール（今回は未移行）

以下は汎用 Mod のテンプレートではありません。専用の観測・操作やコマンドの意味を失わないよう、既存の実装を残しています。

| ツール | 汎用サンプルとは異なる点 |
| --- | --- |
| [CheckSig](CheckSig/README_ja.md) | プロファイル・シグネチャの診断 |
| [BlockProbe](BlockProbe/) | ブロックの内部表現の観測 |
| [CraftProbe](CraftProbe/) | レシピとクラフト時のスタック処理の観測 |
| [InputProbe](InputProbe/) | 入力状態の内部診断 |
| [StackProbe](StackProbe/) | アイテムスタックの内部診断 |
| [Fake](Fake/README_ja.md) | 専用の実行元情報と応答を扱うコマンド |
| [Top](Top/README.md) | 型付きのコマンド補完と専用の安全判定を伴う移動処理 |
| [GlobalResourcePack](GlobalResourcePack/README_ja.md) | プロセスの存続期間に結びついたリソース再読込アダプター |
