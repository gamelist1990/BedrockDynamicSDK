# Top — 安全な上方テレポート

Minecraft **Windows x64 / MSVC Release** の SDK サンプルです。ここではビルド対象を `1.26.70.3` とします。
入力チェック・設定ファイル・結果表示は [top/command.hpp](include/top/command.hpp) にまとめ、公開 SDK の `Result` で失敗理由を返します。補完と移動には従来の型付きコマンド登録と移動アダプターを使います。
実ゲームでの補完・移動・ワールド切替は別途確認が必要です。

## コマンド

| コマンド | 動作 |
|---|---|
| `/top` | 頭上のブロックを越えた、最も近い安全な着地点へ移動 |
| `/top 3` | 現在の足元から正確に3ブロック上だけを判定して移動 |
| `/top N` | 正の整数Nブロック上。0・負数・小数・余分な引数はエラー |

X/Zは維持します。引数付きで移動先が安全でなければ、近くの別座標へずらしません。
失敗するとチャットへ **「テレポートできません！ 理由」** を表示します。

## 安全判定

- 現在のプレイヤーのAABB幅・高さを使い、隣のマスへはみ出す部分も検査。
- 頭・体が入る全マスは空気であることが必要。液体、植物なども保守的に拒否。
- 足元の全幅に、既知の通常の立方体ブロック（石・土・原木・板材など）が必要。安全性未確認の種類や空中への移動は拒否。
- ハーフ・階段・柵など不完全な床、危険な床、独自名前空間の安全性未確認の床は拒否。
- 未読み込み・読み取り失敗・高さ範囲外は拒否。取得失敗を空気として扱いません。
- 実行直前に再検査。探索中の移動・姿勢変化、RuntimeID・ワールド・BlockSource変更は中止。
- 移動時は現在位置・前回位置・AABBを同じだけ動かし、速度と落下距離をリセット。

探索の上限は既定で無制限です。ただしディメンション本来の高さ範囲と、読み込まれたブロックの範囲内で動作します。
スキャンはtickごとに分割。待機中はActor/ECS/ブロックを走査せず、ワーカーはログ保存だけを行います。Hook設置・登録更新もSDKのLevelTick上で実行します。
単一のネイティブ呼び出しが協調時間予算を超える可能性はあります。

## 設定

`Documents/PEXData/Top/config.json`（WindowsのDocuments既知フォルダ）:

```json
{
  "enabled": true,
  "max_rise": 0,
  "scan_levels_per_tick": 8,
  "cooperative_budget_us": 500
}
```

`max_rise=0` は独自の距離上限なし。正数で上限を設定できます。設定変更は再起動後に反映します。

- `enabled` は真偽値、`max_rise` は 0～65535 の整数です。小数や範囲外の値を 0 に丸めて無制限にはしません。
- `scan_levels_per_tick` は 1～32、`cooperative_budget_us` は 100～2000 の範囲に収めます。両方とも整数のみ受け付けます。
- 設定がない場合だけ既定値を書き込みます。壊れている場合は上書きせず、起動を中止して理由をログに残します。

`top_command_test` はゲームを起動せず、入力の境界値、設定の保存と再読込、無効な結果表示を確認します。
ログは同じ場所の `Top.log`。起動後にEscで一度メニューを開いて戻ると、既存SDKのClientInstance取得が有効になります。

## コマンド登録の仕組み

SDKの既存ディスパッチに加え、本体の **CommandRegistry** に次を登録します。

- 名前 `top`、説明、省略可能な整数引数 `blocks`。
- 本体Helpと同じ `SyncLocal` / `NotCheat` フラグ。
- `/t`・`/to` で標準の候補一覧に `top`、Tab補完、`/top [blocks: int]` の引数ガイドを表示するための構文情報。
- ネイティブの実行コールバックは型付きの整数引数をSDKキューへコピーするだけ。安全判定と移動は次のメインtickで行います。

本体の登録・引数作成・オーバーロード登録関数を使い、名前や配列のメモリは本体側で確保します。
独自Commandインスタンスは固定したDLL側で確保し、仮想デストラクタも同じDLLで処理します。
ワールド／レジストリ変更後は再確認し、欠けた場合は再登録します。確認は20tickごとです。
登録に成功するとログへ次の行が出ます。

```text
native CommandRegistry registered [autocomplete + local execution]
```

旧版の送信前パケット処理もフォールバックとして残します。ネイティブ実行とパケットの両方を通る場合は同じ要求を二度実行しません。
未登録のコマンドは本体へ渡し、既存の同名コマンドがある場合はその構文情報を上書きしません。
候補登録がガード不一致などで失敗した場合は、その理由を `Top.log` に記録します。
標準の候補一覧が出るか、レジストリ更新後も維持されるかは実機確認が必要です。

マルチプレイでの最終位置はサーバーにより補正される場合があります。移動制限を解除するパケット処理はありません。
Freecamを停止してから使ってください。DLLのアンロードはサポートせず、差し替えはMinecraft完全終了後に行います。

## ビルド

```powershell
cmake -S exsample/DevClient/Top -B build-top -A x64 -DBEDROCK_GAME_VERSION=1.26.70.3 "-DFETCHCONTENT_SOURCE_DIR_BEDROCK_SDK=$PWD"
cmake --build build-top --config Release --parallel 2
ctest --test-dir build-top -C Release -R ^top_command_test$ --output-on-failure
```

`build-top/Release/BedrockTop.dll` を生成します。
ガード付きECS/BlockSource読み取りと安全な上方移動はSDKが担当します。Topは独自のnativeメモリ読み取りを実装しません。

参考: [Borion TopCommand](https://github.com/Borion-Updated/Borion-OSS/blob/master/Horion/Command/Commands/TopCommand.cpp)、
[LeviLamina CommandRegistrar](https://github.com/LiteLDev/LeviLamina/blob/main/src/ll/api/command/CommandRegistrar.cpp)。

### SDK共通World API

SpeedBuilderの内部ヘッダーへの依存を除去しました。SDK共通ブロック読取と
`native_motion::capture/apply`を使用します。
[World / Block / Camera API](../../../docs/world-block-camera-api.md) を参照してください。

コマンド登録・パケットfallback・二重実行防止はSDKの `bedrock::NativeCommandService` に共通化しました。
[SDK登録API](../../../docs/native-client-commands.md) から他のModでも利用できます。

### コンパクトな登録

```cpp
commands.add(bedrock::CommandBuilder(bedrock::CommandName{"top"}, bedrock::ArgumentName{"blocks"})
    .description(bedrock::CommandDescription{"安全な上方移動"})
    .then([&](std::optional<int> blocks) -> bedrock::CommandDecision {
        return teleport.request(blocks);
    }));
```

Modに残すのは設定、イベント接続、日本語の通知、ログ、DLLエントリーです。
