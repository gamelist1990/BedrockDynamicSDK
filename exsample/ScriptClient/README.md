# ScriptClient — Stage B JS/TS プラグインホスト

`DESIGN.md`（`~/Documents/PEXData/stage-b-design/DESIGN.md`）に従う Stage B の成果物。
C++ 参照実装 `DynamicClient` とは独立した DLL で、AutoMine には依存しない。

## 構成

```
exsample/ScriptClient/
  core/                 ゲーム非依存のホスト本体（Phase 1 テスト可能）
    manifest.*            manifest.json 検証（apiVersion ^1.0.0）
    mod_scanner.*         mods/ 1階層走査
    js_runtime.*          quickjs-ng Runtime/Context・メモリ上限・interrupt
    transpiler.*          Sucrase（別 internal runtime）＋ (path,mtime,size,sha256) キャッシュ
    module_loader.*       CommonJS require（node_modules / 循環 / json / TS）
    sdk_bindings.*        JS SDK が使うネイティブバインディング
    command_model.*       コマンド宣言 → wire 定義・行パース
    plugin_host.*         複数 Mod 統括・ライフサイクル・/mods
    bindings.js           非公開のホスト用バインディング（グローバルには登録しない）
  src/
    main.cpp              DllMain + ワーカー（§8.2 初期化順）
    command_service.*     NativeInjectedCommands への定義適配・キュー
    script_mod.hpp        1 JS Mod = 1 sdk::Mod
  tests/stage_b_test.cpp   Phase 1 ホスト単体テスト
  data/binding-registry.json  公開モジュール名・メンバー一覧（テストで実行時の公開名と照合）
third_party/quickjs-ng/   vendored（commit dce8c0bb…）
third_party/sucrase/      Sucrase 3.35.1 の esbuild IIFE バンドル（MIT）
```

## ビルド

```bash
./build-linux.sh --stage-b
# dist/1.26.70.3/ScriptClient.dll
# dist/1.26.70.3/mods/EffectFake/   （リポジトリ内のサンプルを配置）
```

## Phase 1（ゲーム無し）

```bash
cmake -S exsample/ScriptClient -B /tmp/stageb -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/stageb
ctest --test-dir /tmp/stageb --output-on-failure
```

## TypeScript SDK

[`@minecraft/server`](../../sdk/ts/node_modules/@minecraft/server/index.d.ts) で
`world.afterEvents.playerSpawn.subscribe` や `system.run` 等が使えます。
クライアントから見える範囲だけを扱う内蔵モジュールで、公式サーバーの完全な代替ではありません。
実装は `core/builtins/server.js`、動作例は [OfficialStyle](examples/OfficialStyle/src/index.ts) を参照。
拡張コマンドが必要なら [EffectFake](examples/EffectFake/src/index.ts) のようにクライアント API を併用してください。

[`@bedrock/client`](../../sdk/ts/node_modules/@bedrock/client/index.d.ts) は
`client`、`Setting`、`brightness`、`files` の 4 つを公開します。
旧 `@bedrock/sdk` は廃止し、互換エイリアスはありません。
manifest の `apiVersion` はファイル形式の版であり、旧 import の互換性を表しません。

`tools/generate_ts_sdk.py` はホスト内部の `core/bindings.js` を埋め込み用ヘッダーに変換します。
`@bedrock/vanilla-data` は対象ゲームのカタログから 6 種類の識別子を生成し、
初回 import 時に Mod ごとの実行環境に読み込みます。
実行時に型検査は行わないため、開発時に `tsc --noEmit` を使ってください。

例とクライアント固有の制約は [ScriptClient ガイド](../../docs/scriptclient.md) を参照。
