"""A task, a runnable ScriptClient example and the corresponding SDK declarations."""

FIRST = """\
import { world } from "@minecraft/server";

world.afterEvents.playerSpawn.subscribe(({ player }) => {
  player.sendMessage("Hello!");
});
"""

# title, introduction, declaration selectors, example, practical note
PAGES = {
    "events": (
        "イベントを購読する",
        "一度だけ挨拶するには、スポーンの通知を受け取った時点で購読を解除します。"
        "解除に渡すのは、新しい関数ではなく <code>subscribe</code> が返した関数です。",
        "World:afterEvents WorldAfterEvents PlayerSpawnAfterEvent EventSignal Client:afterEvents ClientAfterEvents KeybindEvent",
        """\
import { world } from "@minecraft/server";

const spawn = world.afterEvents.playerSpawn;
const greet = spawn.subscribe(({ player }) => {
  spawn.unsubscribe(greet);
  player.sendMessage("このセッションで最初の挨拶です。");
});
""",
        "<code>initialSpawn</code> はこの Mod への初回通知を表します。"
        "キーの変化を受け取る場合は <a href=\"keybinds.html\">client.afterEvents</a> を使います。",
    ),
    "system": (
        "ティックで処理を予約する",
        "1 回だけなら <code>runTimeout</code>、繰り返すなら <code>runInterval</code> を使います。"
        "この例は 20 ティックごとに 3 回通知して、タイマーを止めます。",
        "system System:currentTick,run,runTimeout,runInterval,clearRun,waitTicks,runJob,clearJob TaskId TicksPerSecond",
        """\
import { system, TicksPerSecond, world } from "@minecraft/server";

let remaining = 3;
const timer = system.runInterval(() => {
  world.sendMessage(String(remaining));
  if (--remaining === 0) system.clearRun(timer);
}, TicksPerSecond);
""",
        "ティックは実時間ではありません。<code>waitTicks</code> は正の整数を受け取り、"
        "<code>runJob</code> は同期ジェネレーターを 1 ティックずつ進めます。"
        "ジョブの中断は <code>clearJob</code>、タイマーの中断は <code>clearRun</code> です。",
    ),
    "world": (
        "ワールドとプレイヤー一覧",
        "読み込まれたプレイヤーの人数を、スポーン時に自分だけに表示します。"
        "操作中のプレイヤーを明示的に取得するときは <code>client.getLocalPlayer()</code> を使います。",
        "world World:getAllPlayers,getPlayers,getDimension,sendMessage,getDynamicProperty,setDynamicProperty "
        "client Client:getLocalPlayer,currentDimension PlayerQueryOptions RawMessage DynamicProperty Vector3",
        """\
import { world } from "@minecraft/server";
import { client } from "@bedrock/client";

world.afterEvents.playerSpawn.subscribe(() => {
  const count = world.getAllPlayers().length;
  client.getLocalPlayer()?.sendMessage("表示中: " + count + " 人");
});
""",
        "一覧はサーバー全員の名簿ではありません。先頭が自分とは限りません。"
        "動的プロパティは Mod ごとのワールドセッション内だけ有効です。",
    ),
    "player": (
        "プレイヤーに通知する",
        "スポーンしたプレイヤーの名前と、現在の効果の数を表示します。"
        "名前がまだ取得できないときは代わりに「ゲスト」を使います。",
        "Player:name,sendMessage,addEffect,getEffect,getEffects,removeEffect RawMessage EntityEffectOptions Effect TicksPerSecond",
        """\
import { world } from "@minecraft/server";

world.afterEvents.playerSpawn.subscribe(({ player }) => {
  const name = player.name ?? "ゲスト";
  player.sendMessage("ようこそ、" + name + " さん！");
  player.sendMessage("現在の効果: " + player.getEffects().length);
});
""",
        "この画面の表示や効果はクライアント側のものです。"
        "効果の時間は正の整数ティック、無期限の指定は <code>Infinity</code> です。",
    ),
    "entity": (
        "体力・装備・コンポーネント",
        "体力や装備は <code>getComponent</code> で取得します。"
        "この例では現在の体力と、観測できた場合だけ最大体力を表示します。",
        "Entity EntityComponentMap EntityComponent Vector3 Rotation DynamicProperty HealthComponent FoodComponent "
        "MovementComponent InventoryComponent InventoryContainer EquippableComponent ItemEntityComponent ItemStack EquipmentSlot",
        """\
import { world } from "@minecraft/server";

world.afterEvents.playerSpawn.subscribe(({ player }) => {
  const hp = player.getComponent("minecraft:health");
  if (!hp) return;
  const max = hp.maxValue ?? "?";
  player.sendMessage("HP: " + hp.currentValue + " / " + max);
});
""",
        "取得できなければ <code>undefined</code> です。最大体力を 20 と決めつけず、"
        "値が 0 の場合も残すために <code>??</code> を使います。装備とインベントリは読み取り専用です。",
    ),
    "dimension": (
        "足元のブロックを調べる",
        "プレイヤーの位置から Y 座標を 1 引いて、現在のディメンションのブロックを読み取ります。",
        "Dimension Block BlockPosition Vector3",
        """\
import { world } from "@minecraft/server";

world.afterEvents.playerSpawn.subscribe(({ player }) => {
  const { location, dimension } = player;
  if (!location || !dimension) return;
  const { x, y, z } = location;
  const block = dimension.getBlock({ x, y: y - 1, z });
  if (block) player.sendMessage(block.typeId);
});
""",
        "<code>getBlock</code> は座標を切り下げます。未読込の場所ではブロックが得られないことがあります。"
        "別のディメンションをサーバーから読み込む機能ではありません。",
    ),
    "commands": (
        "コマンドに応答する",
        "エントリで <code>hello</code> を登録し、ワールド内で <code>/hello</code> を実行すると、"
        "ローカルに「こんにちは！」と表示します。入力値と既定値はハンドラーで区別できます。",
        "Client:commands CommandRegistry CommandParameter CommandBranch CommandContext",
        """\
import { client } from "@bedrock/client";

client.commands.register("hello", [{
  execute(ctx) {
    ctx.respond("こんにちは！");
  },
}]);
""",
        "登録名にスラッシュは不要です。<code>get</code> は既定値を含み、<code>getOptional</code> は"
        "省略時に <code>undefined</code> を返します。<code>duration</code> の入力は秒、既定値と戻り値はティックです。",
    ),
    "keybinds": (
        "キーを割り当てる",
        "C キーを押したときだけ挨拶します。キーを離した通知と、別の操作 ID の通知は無視します。",
        "Client:keybinds,afterEvents KeyBindings LocaleEntries ClientAfterEvents KeybindEvent",
        """\
import { client } from "@bedrock/client";

client.keybinds.add("greet", "key.greet", "C")
  .locale("ja_JP", { "key.greet": "あいさつ" });

client.afterEvents.keybindChanged.subscribe(({ id, pressed }) => {
  if (id !== "greet" || !pressed) return;
  client.getLocalPlayer()?.sendMessage("こんにちは！");
});
""",
        "既定キーには英字、数字、Tab、Space、F1〜F12 を指定できます。"
        "割り当て後はキーの文字そのものではなく操作 ID で判定します。",
    ),
    "settings": (
        "設定を追加する",
        "Mod Menu にスイッチを追加し、スポーン時に設定を読みます。"
        "表示用の日本語と、コードから参照する ID は分けておきます。",
        "Client:settings Setting SettingsPage SettingDescriptor SettingValue LocaleEntries ChoiceEntry",
        """\
import { world } from "@minecraft/server";
import { client, Setting } from "@bedrock/client";

const page = client.settings("title")
  .add(Setting.toggle("active", "greet", true))
  .locale("ja_JP", { title: "挨拶", greet: "参加時に表示" })
  .registerPage();

world.afterEvents.playerSpawn.subscribe(({ player }) => {
  if (page.value<boolean>("active")) player.sendMessage("Hello!");
});
""",
        "表示には Mod Menu 対応のクライアントが必要です。"
        "毎ティック読み続けず、必要なイベントの中で取得するか <code>onChange</code> を購読します。",
    ),
    "files": (
        "Mod の設定を保存する",
        "初回だけ JSON ファイルに既定値を書き、2 回目からは既存の値を読みます。"
        "パスの基準は Mod 専用の <code>mod-data</code> フォルダーです。",
        "files Files FileStat FileEntry RemoveOptions CopyOptions",
        """\
import { files } from "@bedrock/client";

const path = "options.json";
if (!files.exists(path)) files.writeJson(path, { enabled: true });
const options = files.readJson(path);
console.log(JSON.stringify(options));
""",
        "ファイル操作は同期処理です。毎ティックの読み書きは避けてください。"
        "<code>readJson</code> の結果は <code>unknown</code> なので、利用する前に型を確認します。",
    ),
    "client-info": (
        "表示の状態を確認する",
        "参加時にローカルのフレームレートを 1 回だけ取得します。"
        "ゲーム外ではスナップショット自体が得られないため、先に存在を確認します。",
        "Client:getDiagnostics ClientDiagnostics Cps DeviceInfo",
        """\
import { world } from "@minecraft/server";
import { client } from "@bedrock/client";

world.afterEvents.playerSpawn.subscribe(({ player }) => {
  const status = client.getDiagnostics();
  if (status?.fps) player.sendMessage(status.fps + " FPS");
});
""",
        "FPS は直近 1 秒の値です。未取得時の FPS や未接続時の ping は 0 のため、"
        "0 を測定結果と決めつけないでください。",
    ),
    "brightness": (
        "明るさを一時変更する",
        "スポーン後の 40 ティックだけガンマ値を指定し、最後にこの Mod の指定を解除します。"
        "プレイヤーが保存した設定は上書きしません。",
        "brightness BrightnessOverride",
        """\
import { system, world } from "@minecraft/server";
import { brightness } from "@bedrock/client";

world.afterEvents.playerSpawn.subscribe(() => {
  brightness.setGamma(1);
  system.runTimeout(() => brightness.setGamma(), 40);
});
""",
        "範囲は 0〜25 です。<code>setGamma(0)</code> は 0 の指定で、"
        "解除するには引数を省いた <code>setGamma()</code> を呼びます。",
    ),
}
