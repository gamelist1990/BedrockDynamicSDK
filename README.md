# BedrockDynamicSDK

Minecraft Bedrock（Windows x64）用モッディング SDK。C++ ネイティブ Mod と、TypeScript で書ける ScriptClient Mod の両方に対応する。

## 対象バージョン

ビルド対象は最新版のみ: **1.26.70.3**

過去版のプロファイルデータは `data/` に残っている（各版の情報は `data/<version>/README.md`）。

## できること

- **C++ SDK**（`bedrock::sdk`）: ワールド / プレイヤー / パケット / レンダリングなどの公開 API。入口は `<bedrock/sdk.hpp>`
- **ScriptClient**: TypeScript Mod を `mods/` フォルダから自動ロード。`/mods list|reload`、Mod Manager、ドラッグ&ドロップ導入対応
- **クライアント診断 API**: `player.fps / ping / cps / device`（C++ / TS 両対応）

## 最初の Mod

### C++：Mod の有効化とスポーンを受け取る

```cpp
#include <bedrock/sdk.hpp>

class Hello final : public bedrock::sdk::Mod {
public:
    Hello() : Mod("hello") {}
private:
    void onEnable() override {
        system().run([this] { log_.info("First tick"); });
    }
    void onPlayerSpawn(bedrock::sdk::Player& player) override {
        log_.info("Hello, ", player.name().value_or("player"));
    }
    bedrock::sdk::Logger log_{"Hello"};
};
```

`listen` で登録した購読、`registerSettings` で登録した設定ページ、`system()` の予約は
Mod の停止や初期化失敗時に SDK が解除処理を行います。ホストでは停止時の `Result` も確認してください。[設定・イベント・コマンドの例と移行手順](docs/client-api-quickstart.md)

### TypeScript：ScriptClient で同じイベントを使う

```ts
import { system, world } from "@minecraft/server";

world.afterEvents.playerSpawn.subscribe(({ player }) => {
  system.run(() => {
    if (player.isValid) player.sendMessage("Welcome!");
  });
});
```

`@minecraft/server` は ScriptClient が提供するクライアント向けのサブセットです。
サーバー全体を操作する API ではありません。独自の設定やキーバインドには
`@bedrock/client` を使います。旧 `@bedrock/sdk` を直接 import するスクリプトは移行が必要です。
[動くサンプル](exsample/ScriptClient/examples/OfficialStyle) と [対応範囲・移行方法](docs/scriptclient.md) を参照してください。

## ビルド

Linux から Windows x64 DLL をクロスビルドできます。Mod DLL は `dist/<version>/`、共通 SDK と `--stage-b` の型定義は `dist/sdk/` に出力します。

```bash
./build-linux.sh            # C++ クライアント Mod 5 種 + 開発用 Mod
./build-linux.sh --stage-a  # SDK + DynamicClient + CheckSig のみ
./build-linux.sh --stage-b  # SDK + ScriptClient + CheckSig、TS 型定義とサンプル
```

## リポジトリ構成

| パス | 内容 |
|---|---|
| `sdk/` | 公開 C++ SDK と ScriptClient 用の TS 型定義 |
| `internal/include/bedrock/` | 内部基盤（SDK と同梱 Mod 用） |
| `exsample/` | 同梱 Mod とサンプル（DynamicClient、ScriptClient など） |
| `data/` | 版別プロファイル・vanilla データ |
| `docs/` | 設計メモ・API ガイド |

## ドキュメント

- C++ API と最小例: [docs/stage-a-sdk-design.md](docs/stage-a-sdk-design.md)
- ScriptClient（TS Mod）: [docs/scriptclient.md](docs/scriptclient.md)
- SDK 構造: [docs/sdk-structure.md](docs/sdk-structure.md)
- プロファイル保守: [docs/profile-maintenance.md](docs/profile-maintenance.md)
- API リファレンス: https://gamelist1990.github.io/BedrockDynamicSDK/
