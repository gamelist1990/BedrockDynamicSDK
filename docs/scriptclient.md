# ScriptClient — TypeScript Mod ガイド

ScriptClient は Minecraft Bedrock クライアント内で JavaScript / TypeScript Mod を動かす Windows DLL Mod です。このガイドでは EffectFake を例に、導入と `@minecraft/server`・`@bedrock/client` の使い方を説明します。各 Mod は専用の QuickJS 実行環境で動きます。

## 配置

`ScriptClient.dll` を通常の DLL Mod と同じ方法で読み込ませます。**`Minecraft.Windows.exe` があるフォルダー**が ScriptClient の保存先です。EXE のフォルダーに書き込めない場合にだけ `ScriptClient.dll` のフォルダーに切り替わります。

| フォルダー | 用途 |
| --- | --- |
| `mods/<ModName>/` | インストール済みのスクリプト Mod |
| `mod-data/<ModName>/` | Mod ごとの永続データ |
| `packages/` | インストール前のパッケージ |

旧版から移行する場合は、DLL 側の `mods/` と `mod-data/` に保存していた内容を、ゲームを終了してから EXE 側の同名フォルダーへ移してください。`BEDROCK_SDK_MODS_DIR` は使用しません。

### Mod Manager でインストールする

1. PEX Mod Studio のインストール後、ScriptClient 用 `.mods` をダブルクリックします。`.zip` は Studio のファイル選択・ドラッグ＆ドロップで開けます。どちらも直接 `packages/` に置くこともできます。
2. Minecraft の **設定 → Mod Menu → Mod Manager** で **Install …** を実行します。または、`.mods` / `.zip` をページ幅に広げたドロップ枠（**Drop a trusted .mods or .zip here**）にドロップします。枠は標準ボタン約 3 個分の高さで、案内を中央に表示します。新規 Mod は検証後すぐ有効になります。枠の外や Manager が閉じているときのドロップは無視されます。ドロップが届かない環境では `packages/` に直接コピーしてください。信頼できるパッケージだけをインストールしてください。
3. 同じ `manifest.json` の `name`（大文字小文字を区別しません）が既にインストールされている場合は、確認画面に現在と新しいバージョンが表示されます。確認すると古いコードを置き換え、`mod-data/<ModName>/` と有効・無効の状態はそのまま維持します。インストール・更新したパッケージは `packages/installed/` に移動します。
4. Mod の **Delete …** を選ぶと確認画面が開きます。既定の **keep mod-data** はコードだけを削除します。保存データも不要な場合に限り **AND its mod-data** を選んでください。
5. 同じページのスイッチで有効・無効を変更できます。変更はゲームの再起動なしで反映され、無効化した Mod は次回起動時にも読み込まれません。

ドロップ枠は BOL 1.26.65.1 の 1920×1080 で検証しています。OreUI とウィンドウの座標系が一致しない場合は受け付けません。既知の 1600×900 へのリサイズでは OreUI が幅 1602 と報告するため、枠内でも拒否されます。

タイトル画面で DLL を後から注入した場合は、一度 **プレイ** を開いてタイトル画面へ戻ってから設定を開いてください。先に設定を開くと、既存の OreUI アダプターが最初の設定画面に間に合わない場合があります。

### ScriptClient パッケージを作る

通常の ZIP（`.mods` または `.zip`）に次の配置でファイルを入れます。

```text
scriptclient-package.json   {"format":"scriptclient-mod","version":1}
mod/manifest.json           ScriptClient の Mod マニフェスト
mod/src/index.ts            例: マニフェストの entry が src/index.ts の場合
```

ZIP の中に余分な親フォルダーを作らないでください。フォルダー名はマニフェストの `name` から決まり、ファイル名には Windows で使用できる ASCII 文字を使います。上限は ZIP が 32 MiB、展開後が 64 MiB、項目数が 4096 です。リンク、DLL などのネイティブバイナリは対象外です。Mod はコードを実行するため、信頼できるパッケージだけをインストールしてください。これは Minecraft の `.mcpack` や PEX Mod Studio の旧 `.mods` ライブラリ形式とは異なります。

```text
<Minecraft.Windows.exe directory>/
├── Minecraft.Windows.exe
├── mods/
│   └── EffectFake/
│       ├── manifest.json
│       └── src/
│           └── index.ts
├── mod-data/
│   └── EffectFake/    # ファイル API の初回利用時に作成
└── packages/
```

ホストは検索先の直下だけを走査します。`.` または `_` で始まるディレクトリと、`manifest.json` がないディレクトリは読み込みません。

## 最初の Mod: EffectFake

[リポジトリ内の EffectFake](https://github.com/gamelist1990/BedrockDynamicSDK/tree/main/exsample/ScriptClient/examples/EffectFake) は、ローカルプレイヤーにだけポーション効果を適用するサンプルです。上の構成に `manifest.json` と `src/index.ts` をコピーすれば、サンプルの `.ts` をそのまま読み込めます。以下は同じ仕組みを使った最小版です。完全版には持続時間や強さの指定と `clear` 分岐もあります。

### manifest.json

```json
{
  "name": "EffectFake",
  "version": "1.0.0",
  "apiVersion": "1.0.0",
  "gameVersions": ["1.26.65.1", "1.26.70.3"],
  "entry": "src/index.ts"
}
```

- `name`: フォルダ名と完全一致。先頭は英数字、以降は英数字・`.`・`_`・`-`、全体で最大 64 文字です。
- `version`: Mod のバージョンを示す空でない文字列です。`apiVersion` はホストの manifest 形式（メジャー `1`）です。型パッケージのバージョンとは別で、古い import の互換性は保証しません。
- `gameVersions`: 対応ゲームバージョンの空でない文字列配列です。実行中のバージョンに完全一致する値か `*` が必要です。`*` は manifest の照合を通すだけで、DLL のビルド互換性を保証しません。
- `entry`: Mod フォルダ内にある `.ts`、`.js`、`.mjs` のファイルを指定します。
- 省略可: `description`、`displayName`（既定は `name`）、`memoryMiB`（既定は 64）。

### src/index.ts

```ts
import { TicksPerSecond } from "@minecraft/server";
import { client } from "@bedrock/client";

client.commands.register("effectfake", [{
  literals: ["give"],
  parameters: [{ name: "effect", kind: "effect" }],
  execute(ctx) {
    const player = client.getLocalPlayer();
    if (!player) return;
    player.addEffect(ctx.get<string>("effect"), 30 * TicksPerSecond);
    player.sendMessage("[EffectFake] Effect applied for 30 seconds.");
  },
}]);
```

ワールドに入って `/effectfake give night_vision` を実行します。効果はサーバーに送られません。完全版では `/effectfake give night_vision 30 0 true`、`/effectfake clear night_vision`、`/effectfake clear` も使えます。最小版と完全版は同じ Mod 名なので、どちらか一方を配置してください。

エントリのトップレベルでコマンドやイベントを登録できます。必要なら名前付き関数 `onEnable` / `onDisable` を公開できます。`.ts` はロード時に変換されますが型検査は行われません。開発時は [TS SDK パッケージ](https://github.com/gamelist1990/BedrockDynamicSDK/tree/main/sdk/ts) を使って型検査できます。実行時のモジュールは ScriptClient が提供します。

## /mods コマンド

- `/mods list`: 認識した Mod 名、バージョン、状態、API バージョン、エラーがあればその内容を出力します。
- `/mods reload EffectFake`: 認識済みの `EffectFake` をアンロードして読み直します。JS の状態は作り直されますが、データディレクトリは残ります。差し替えに失敗しても旧インスタンスへは戻りません。新規 Mod の初回読み込みにはゲームを起動し直してください。
- `/mods path`: 現在の Mod 検索先を出力します。

これらの応答と `ctx.respond()` はホストのログに出力されます。ゲーム内のプレイヤーチャットへ明示的に表示するには `player.sendMessage()` を使います。

## TypeScript API

### どちらを import する？

- **`@minecraft/server`** は ScriptClient が内蔵する、[Bedrock Script API](https://learn.microsoft.com/en-us/minecraft/creator/scriptapi/minecraft/server/system?view=minecraft-bedrock-stable) 風のサブセットです。通常のイベント購読、プレイヤー検索、メッセージ、タイマーにはこちらを使います。公式パッケージのインストールやサーバーへの接続は不要です。クライアントで観測できないイベントやサーバー権限が必要な処理を再現するものではありません。
- **`@bedrock/client`** はクライアント専用機能です。実行時の公開名は `client`、`Setting`、`brightness`、`files` の 4 つに限定しています。`client.getLocalPlayer()` が返すプレイヤーは同じ Mod 内の `@minecraft/server` の `Player` です。

例: [OfficialStyle](https://github.com/gamelist1990/BedrockDynamicSDK/tree/main/exsample/ScriptClient/examples/OfficialStyle) と [配布用の型宣言](https://github.com/gamelist1990/BedrockDynamicSDK/blob/main/sdk/ts/node_modules/%40minecraft/server/index.d.ts)。リポジトリのルートで `tsc --noEmit -p exsample/ScriptClient/examples/OfficialStyle` を実行すると、そのまま型検査できます。独自 Mod では `tsconfig.json` の `extends` を配布 SDK の `sdk/ts/tsconfig.base.json` への相対パスにしてください。

### 旧 Mod の移行（破壊的変更）

旧パッケージ `@bedrock/sdk` は廃止しました。互換エイリアスはなく、古い import はホストで `NotFound` になります。以前の型定義を混ぜずに配布 SDK を入れ替え、エントリのトップレベルでイベントやコマンドを登録してください。

| やりたいこと | 新しい書き方 |
| --- | --- |
| 共通のゲーム操作・タイマー | `import { world, system } from "@minecraft/server"` |
| 自分のプレイヤーと現在のディメンション | `client.getLocalPlayer()`、`client.currentDimension` |
| 設定・キー・コマンド | `client.settings(...)`、`client.keybinds`、`client.commands` |
| 体力を読む | `player.getComponent("minecraft:health")?.currentValue` |
| ローカルの診断値・全効果解除 | `client.getDiagnostics()`、`client.clearEffects()` |
| ファイル・明るさ | `import { files, brightness } from "@bedrock/client"` |

`client` は `import { client } from "@bedrock/client"` で取得します。効果の秒数は `TicksPerSecond` を掛けてティックに変換してください。タイマー解除の `system.clearRun(id)` に戻り値はありません。旧 `dev` は公開していません。

### イベントとスケジューラー

```ts
import { system, TicksPerSecond, world } from "@minecraft/server";

const spawn = world.afterEvents.playerSpawn;
const greet = spawn.subscribe(({ player, initialSpawn }) => {
  if (!initialSpawn) return;
  spawn.unsubscribe(greet);
  system.run(() => {
    if (player.isValid) player.sendMessage(`Hello at tick ${system.currentTick}`);
  });
});

const runId = system.runInterval(() => {
  if (world.getAllPlayers().length > 0) system.clearRun(runId);
}, TicksPerSecond);
```

- `subscribe(callback)` はコールバック自身を返し、`unsubscribe(callback)` が以後の配信を解除します。同じ関数の二重登録は行いません。`playerSpawn` はこのクライアントで検知したローカルのスポーンで、`initialSpawn` はその Mod の初回通知を示します。クライアント拡張（`@bedrock/client`）の `client.afterEvents.keybindChanged` は `{ id, pressed }` を配信します。
- `system.run()`、`runTimeout()`、`runInterval()`、`clearRun()` が使えます。遅延・間隔は整数ティックです。`run()` と遅延 `0` は同期実行ではなく次のスケジューラー処理が対象です。`currentTick` は Mod ごとのスケジューラーのカウントで、最初は `0`、リロードでリセットされます。ワールド全体のティックではありません。
- `@minecraft/server` の `await system.waitTicks(n)` は 1 以上の整数ティック待ちます。非同期関数で使い、待機後は `player.isValid` を再確認してください。`system.runJob(generator)` は同期ジェネレーターを各ティックに 1 回だけ進め、`system.clearJob(id)` で取り消せます。公式サーバーの時間配分と同じではありません。リロードで未完了の処理も破棄されます。
- `console.log()`、`info()`、`warn()`、`error()` は DLL 隣の `<ModName>.log` と、接続・表示設定に応じてゲームの Creator Content Log に出力されます。

### World、Player、Entity、Dimension

- `client.getLocalPlayer()` はクライアント拡張です。プレイヤーがまだ使えなければ `undefined` を返します。`getPlayers({ name, excludeNames })` / `getAllPlayers()` はクライアントから見えるプレイヤーが対象です。`world.getDimension(id)` / `client.currentDimension` は現在のクライアントディメンションのみアクセスできます。
- `Player` は `Entity` を継承します。`location` はブロック単位、`getRotation()` は度です。`getComponent()` で体力・空腹値・速度・インベントリ・装備・ドロップアイテムを読み取れます。`ItemStack` は `typeId` と `amount` のみ、`EquipmentSlot` は装備部位の定数です。`Dimension.getBlock()` は小数座標を切り下げます。`Block.setType()` はクライアントの地形操作が利用できる場合のみで、既存のスナップショットは更新されません。
- `player.addEffect()` / `Effect.duration` は **ティック** 単位です。`TicksPerSecond` は `20` です。`Infinity` を指定できますが、ネイティブが有限の最大値として保存する場合は読み取りにもその値が返ります。効果の操作はローカルプレイヤーのティック内に限られます。`sendMessage()` は文字列、`text` / `rawtext`、それらの配列をローカル表示します。翻訳やスコア展開には対応しません。
- `client.getDiagnostics()` はローカルプレイヤーの診断値を返します。ワールド外では `undefined` です。`fps` は直近 1 秒のフレーム数、`ping` は往復時間の中央値（ミリ秒）、`cps` は `{ left, right }`、`device` は `{ available, platform, clientVersion, screenWidth, screenHeight }` です。ローカル情報をほかのプレイヤーのプロパティとして扱うことはできません。
- 動的プロパティは Mod ごと・ワールドセッション内のメモリにのみ保存されます。永続データには `files` を使います。サーバー操作、`beforeEvents`、スポーン以外のワールドイベント、汎用のテレポート・タグ付け・エンティティ生成、アイテムメタデータ、インベントリ/装備の書き換え、翻訳/スコアメッセージは公開していません。
- `client.keybinds` は `add()`、`locale()`、`key()`。`client.settings(titleKey)` と `Setting` はクライアント設定ページの宣言用です。実際の表示はネイティブ設定バックエンドの利用可否に依存します。`brightness.setGamma()` は 0〜25 の上書きで、引数なしで解除します。

### バニラの識別子

`@bedrock/vanilla-data` は対象ゲーム向けに生成したパッケージを使います。Block、Item、Entity、Biome、Effect、Dimension の 6 種類について、`Minecraft…Types` と `all…Ids()` を公開します。`dataVersion` はカタログの版で、ゲームのビルド番号とは異なる場合があります。

```ts
import { MinecraftItemTypes, MinecraftEffectTypes, allBlockIds } from "@bedrock/vanilla-data";

console.log(MinecraftItemTypes.Diamond, MinecraftEffectTypes.Speed, allBlockIds().length);
```

### クライアントコマンド

エントリの読み込み時に `client.commands.register(name, branches)` を使います。`name` に `/` を付けず、各分岐に `literals`、順番付きの `parameters`、`execute(ctx)` を指定します。解除は `client.commands.unregister(name)` です。

- `kind` は `effect`、`duration`、`int`、`bool`、`string`、`message`、`float`。`duration` の **チャット入力・補完候補は秒** ですが、**コード内の `default` とコマンドハンドラー内の値はティック** です。`infinity: true` で `Infinity` を許可します。`int` のみ `min` / `max` を強制できます。`message` は現在のパーサーでは一つのトークンです。
- `optional: true` で省略可能にします。`ctx.get<T>(name)` は既定値を含み、`ctx.getOptional<T>(name)` は入力がないと `undefined` です。`ctx.rawLine()` と `ctx.respond()` もハンドラーの呼び出し中だけ使います。
- シングルプレイではローカルレジストリを使います。Boolean を除く `CustomEnum` の引数は UI で値候補を保証しません。

## ファイル API とサンドボックス

`import { files } from "@bedrock/client"` を使います。`files.dataDir` は遅延作成されるデータルートの絶対パスを返しますが、他のメソッドに渡すパスは、このルートからの相対パスです。空文字列、絶対パス、ドライブやルートの指定は不可です。`..` は使わないでください。実装は正規化後にルート外へ出るパスを拒否する方式で、ルート内に収まる `..` まで一律に拒否するわけではありません。

```ts
import { files } from "@bedrock/client";

files.writeJson("config/options.json", { enabled: true });
const options = files.readJson("config/options.json");
console.info(JSON.stringify(options));
```

- テキスト: `readText()`、`writeText()`、`appendText()`。バイト列: `readBytes()`、`writeBytes()`、`appendBytes()`（書き込み入力は `Uint8Array`）。書き込みは必要に応じて親ディレクトリを作ります。
- JSON: `readJson()`、`writeJson()`。JSON の構文エラーなどは JavaScript の例外で、SDK の `code` が付くとは限りません。
- パス操作: `exists()`、`stat()`、`list()`（既定は `.`）、`mkdir()`、`rename()`、`copy()`、`remove()`。ディレクトリの削除には `{ recursive: true }` が必要です。
- ファイル API の `error.code`: `Invalid` は無効なパスや削除オプション、`NotFound` は読み取れないファイルや目的のパスがない場合など、`WrongType` は `writeBytes()` の入力型が不正な場合、`Storage` はディレクトリ作成・書き込み・名前変更などの I/O 失敗です。`exists()` は存在確認エラーでも `false` を返す場合があります。

## 実行環境の制限

ScriptClient は Node.js ではありませんが、`require("fs")`、`require("path")`、`require("events")`、最小限の `require("os")` が使えます。`node:` 接頭辞も使えます。生ソケットの `net`、プロセスを起動する `child_process`、`worker_threads` は `Unavailable` です。Node ストリーム互換の `http` / `https` は内蔵していません。HTTP 通信には下記の API を使ってください。

- `fs` は `files` と同じ Mod データディレクトリ `mod-data/<ModName>/` に限定されます。`readFileSync`、`writeFileSync`、`appendFileSync`、`existsSync`、`readdirSync`、`mkdirSync`、`rmSync`、`renameSync`、`statSync`、`copyFileSync` に対応します。既定の読み取り結果は `Uint8Array`、`"utf8"` を指定すると文字列です。`statSync` は `size`、`mtime`、`isFile()`、`isDirectory()` を返します。エラーは `Error` で、`code` は上記のファイル API と共通です。
- `fs.promises` / `fs/promises` とコールバック形式は同じ同期処理を JS ジョブキューに遅延するだけです。ディスク I/O をゲームスレッドから分離するものではありません。大きなファイルの処理には注意してください。ファイルディスクリプタ、ストリーム、`Buffer`、UTF-8 以外のエンコーディング、カスタムの open フラグはありません。
- `path` は `posix` / `win32` の純粋な文字列操作です。`resolve` は実際の作業ディレクトリではなく仮想ルート（Windows は `C:\`、Linux ホストは `/`）を使います。`fs` には `resolve` の絶対パスではなく `join` などで作った相対パスを渡してください。
- `events` は `EventEmitter` の `on`、`once`、`off`、`emit`、リスナーの列挙・削除などを提供します。`os` は `platform()`、`arch()`、`EOL` のみです。

ファイルのパス制限や QuickJS の制限は、信用できないコードを安全に実行するための **OS レベルの隔離ではありません**。Mod は信頼できるものだけを読み込んでください。

`memoryMiB` は各 Mod の QuickJS ランタイムに適用されるメモリ上限です。8〜1024 の整数を設定でき、範囲外や不正な型は警告のうえ 64 MiB に戻ります。上限に達すると QuickJS の割り当てが失敗します。DLL 全体やネイティブ側のメモリをこの値で制限するものではありません。別に JS 呼び出しのウォッチドッグがあり、長い実行は中断されます。更新処理で異常終了した Mod は `faulted` となり、`/mods reload <name>` で読み直せます。

## HTTP / HTTPS リクエスト

外部ネットワークには内蔵モジュール `@minecraft/server-net` の `http.request()` / `http.get()` とグローバルの `fetch()` でアクセスできます。公式の `@minecraft/server-net` は権限の設定が必要な Bedrock Dedicated Server 専用モジュールですが、ScriptClient ではクライアント Mod の内蔵機能です。BDS の権限ゲートはなく、読み込んだ Mod は直接ネットワークにアクセスできます。`SecretString` と BDS のテスト用フックはありません。

```ts
import { http, HttpRequest, HttpRequestMethod } from "@minecraft/server-net";

async function showStatus() {
  const request = new HttpRequest("https://example.com/")
    .setMethod(HttpRequestMethod.GET)
    .setTimeout(5); // 秒
  const response = await http.request(request);
  console.log(response.status, response.body);
}
showStatus().catch(error => console.error(error.code, error.message));
```

CommonJS 変換のためエントリでトップレベル `await` は使えません。`fetch(url, { method, headers, body, timeoutMs, maxResponseBytes })` のレスポンスは `status`、`ok`、`headers.get()`、`text()`、`json()`、`arrayBuffer()` を提供します。ブラウザの完全な Fetch API ではなく、ストリーム、Cookie ストア、CORS、`AbortSignal` はありません。

通信は非同期のみで、Windows では WinHTTP をワーカースレッドで実行し、Promise はゲームのティックで完了します。タイムアウトの既定は 10 秒、上限は 30 秒です。レスポンス本文は既定 2 MiB、設定上限 8 MiB（`HttpRequest.maxResponseBytes`、または `fetch` の同名オプション）です。独自ヘッダーのないリクエストだけ最大 5 回リダイレクトし、HTTPS から HTTP へは遷移しません。`http.cancelAll(reason)` はその Mod のリクエストを中止します。通信・制限エラーは `code`（例: `ETIMEDOUT`、`EMSGSIZE`）と `message` を持つエラーで reject され、404 などの HTTP ステータスは通常レスポンスとして返ります。
