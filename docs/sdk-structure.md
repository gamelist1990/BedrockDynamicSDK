# SDKと定義ファイルの構造

## C++ 公開 SDK

外部 Mod は `bedrock::sdk` をリンクし、`<bedrock/sdk.hpp>`
（`sdk/include/bedrock/sdk.hpp`）を使用します。[Stage A の最小例](stage-a-sdk-design.md)を参照してください。

### 目的別の入口

| やりたいこと | 公開ヘッダー（`sdk/include/bedrock/sdk/`） | 例 |
| --- | --- | --- |
| Mod の開始、停止、初回 tick | `mod.hpp`、`system.hpp` | [DynamicClient](../exsample/DynamicClient/src/client.cpp) |
| 設定の登録と復元 | `settings.hpp`、`mod.hpp` | [Diet](../exsample/Diet/src/diet.cpp) |
| 機能単位で購読を解除 | `events.hpp`、`scope.hpp` | [AutoSprint](../exsample/DynamicClient/src/sprint/auto_sprint.cpp) |
| 設定の変更だけを通知 | `events.hpp`、`scope.hpp` | [SpeedBuilder](../exsample/SpeedBuilder/include/speed_builder/config_updates.hpp) |
| ワーカーを逆順で停止 | `scope.hpp` | [HitBox](../exsample/HitBox/src/hitbox.cpp) |
| 引数付きコマンドを宣言 | `commands.hpp` | [AutoMine](../exsample/AutoMine/src/runtime.cpp) |

## TypeScript 公開 API

[ScriptClient](scriptclient.md) は Mod 内の import を解決する。
`sdk/ts/tsconfig.base.json` から参照する型定義と、実行時の実装は別のもの。
`@minecraft/server` はクライアントから扱える共通 API のみ、`@bedrock/client` は
クライアント固有の機能を含む。内部のバインディングは公開 import ではない。
型定義を追加するだけでは実行時 API は増えない。

## SDK と第一者 Mod の内部ヘッダー（`internal/include/bedrock/`）

| フォルダ | 内容 |
| --- | --- |
| `detail/` | 内部値型、フック通知、OreUI バックエンド |
| `enums/` | PacketId、コマンドOrigin、入力、Actor、機能、更新方針等のEnum |
| `packets/` | PacketAPI、wire読書き、protocol codec、PlayerList名簿 |
| `native/` | MinecraftのABI、ゲームスレッドでの読取・書込、構造体検査 |
| `profiles/` | 定義の選択・取得・分割ファイルの結合・Resolver |
| `runtime/` | 共有Hook、クライアント観測、ロード済みDLL識別 |
| `commands/` | コマンド登録・キュー・要求と応答 |
| `render/` | GUI、オーバーレイ、描画用アダプター |
| `analysis/` | CheckSig auto-devの探索と実行管理 |
| `logging/` | ログ・コンソール |

旧公開パスの転送ヘッダーはありません。SDK と第一者 Mod の実装は上表の内部パスを使用します。
クラス内部だけで使う状態Enumは、そのクラス内部に置きます。

## data

```text
data/
  manifest.json                        # 対応EXE、版別manifestのパス・SHA、既定版
  <game-version>/windows-x64/
    manifest.json                      # target、protocol参照、partsのパス・SHA
    classes/
      Actor.json
      Camera.json
      LevelRenderer.json
      PacketRead.json
      RuntimeActorList.json
      ...
    analysis/                          # 過去の調査・観測。通常のSDK起動では取得しない
    metadata/                          # 更新方針等
  protocols/<protocol-version>/
    protocol.json                      # upstreamの完全なJSONをそのまま保存
    version.json
  policies/movement.json               # SDKが抑制する入力の名前。bit番号はprotocol由来
  policies/packet_names.json           # 公開Enum名とprotocolの名前の対応
```

クラスファイルの`symbols`はMinecraft関数名、`layouts`はそのクラスの配置・ABIです。
別クラスの関数を使用する際は`{"symbol":"Class::function"}`で参照します。
同じ関数やlayoutを複数ファイルに重複定義すると結合時に失敗します。
ModにRVA・オフセット・vtable位置を追加しません。

### 更新手順

1. 対象クラスのJSONを編集する。
2. `python tools/profile_parts.py refresh data/<game-version>/windows-x64/manifest.json`
3. `bedrock-symbols index data --output data/manifest.json`で全体indexを更新する。
4. GitHub Runnerで対象版をビルドする。

`tools/profile_parts.py assemble <manifest> --output profile.json`で、CheckSigへ明示的に渡す調査用JSONを出力できます。通常の配布とビルドはmanifestとクラス別JSONを直接使い、旧windows-x64.jsonを生成しません。
SDKキャッシュ・CheckSigの結果JSONも単一JSONを使用できます。

## ビルド時の埋め込み

CMakeの`BEDROCK_GAME_VERSION`で版を選択します。空の場合は`data/manifest.json`の`default_version`を使います。
`tools/configure_sdk_data.py`が版別manifestを読み、選択したクラス定義とプロトコルをビルドディレクトリへ生成します。
生成ヘッダーは`bedrock/generated/symbols.hpp`、`protocol.hpp`、`packet_ids.inc`、`profile_sources.hpp`です。
版名付きのC++プロトコルファイルを追加する必要はありません。
プロトコルの取得元commitとSHAは版別manifestの`protocol`へ記録します。

## 内部アダプターの分割

- `detail/spatial_types.hpp`：Vec3・ActorBounds・ActorRotation。
- `detail/item_snapshot.hpp` / `detail/server_endpoint.hpp`：所有する値スナップショット。
- `detail/client_access.hpp`：ゲーム固有アダプターのインターフェース。
- `detail/hook_dispatch.hpp`：第一者向けの型付きフック通知。
- `detail/actor_tracking_types.hpp`：ワーカーへ渡せる追跡AABBフレーム。
- `native/actor_components.hpp`：版別hash/offsetを使うゲームtickのコンポーネント取得。
- `native/player_bounds_tracker.hpp`：Actorの世代・runtime IDを確認し、時間上限付きでPlayerのAABBを追跡。
- `packets/title_packets.hpp`：wire/旧native両方を覆うタイトル購読。

コピー済み座標だけの処理は `detail/spatial_types.hpp` を直接インクルードできます。
