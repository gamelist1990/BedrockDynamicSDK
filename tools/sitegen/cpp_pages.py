"""C++ pages: task, public signatures, working example and verification note."""

from pathlib import Path

SITE = Path(__file__).resolve().parents[2] / "docs/site"


def source(relative):
    return (SITE / relative).read_text(encoding="utf-8")


PAGES = {
    "index": (
        "C++ SDK とホスト",
        "クライアントの <code>Mod</code> をひとつ定義し、<code>ClientHost</code> に渡します。独自のループは不要です。<a href=\"../index.html#cpp-build\">ビルド方法</a>の例と同じファイルです。",
        """\
// bedrock::sdk::Mod
explicit Mod(std::string id);
virtual void onEnable();
virtual void onDisable();
virtual void onUpdate();
virtual void onPlayerSpawn(Player&);
virtual void onKeybind(std::string_view, bool);

// bedrock::sdk::ClientHost
using ErrorHandler = std::function<void(const Error&)>;
Result<void> start(Mod& mod, ErrorHandler onError = {});
Result<void> stop();
Result<void> attach(Mod& mod);
Result<void> detach(Mod& mod);
Result<void> synchronize(const std::function<void()>& operation);
""",
        source("quickstart/hello.cpp"),
        "Mod を先に作り、ホストより長く保持します。開始・停止はホスト側で直列に実行し、Mod のコールバックから直接呼び出しません。どちらも <code>Result&lt;void&gt;</code> を確認します。",
    ),
    "events": (
        "イベントの登録と解除",
        "<code>onEnable</code> で <code>listen</code> にハンドラーを渡すと、Mod が購読を保持します。ここでは独自のカウンターを 1 回通知します。",
        """\
// Mod · protected
template<class... Args>
void listen(EventSignal<Args...>& signal, typename EventSignal<Args...>::Handler callback);
void own(Subscription subscription);
void onCleanup(std::function<void()> callback);

// EventSignal<Args...>
using Handler = std::function<void(Args...)>;
Subscription operator+=(Handler handler);
Subscription subscribe(Handler handler);
void publish(Args... args);

template<class Event>
using Events = EventSignal<const Event&>;

// Subscription
Subscription() = default;
Subscription(Subscription&& other) noexcept;
Subscription& operator=(Subscription&& other) noexcept;
void reset() noexcept;
""",
        source("examples/events.cpp"),
        "<code>listen</code> の通知は <code>onDisable</code> の前に止まります。既存の購読を渡す <code>own</code> は元の配信規則を維持します。終了処理は <code>onCleanup</code> に登録し、登録と逆順で解放します。",
    ),
    "system": (
        "ティックで処理を予約する",
        "有効化から 20 ティック後に一度だけログを出します。反復する場合は <code>runInterval</code> が返す ID を保持して、必要な時点で <code>clearRun</code> に渡します。",
        """\
// Mod
System& system() noexcept;

// System
using Task = std::function<void()>;
using TaskId = std::uint64_t;
TaskId run(Task task);
TaskId runTimeout(Task task, unsigned ticks);
TaskId runInterval(Task task, unsigned ticks);
bool clearRun(TaskId id);
""",
        source("examples/scheduler.cpp"),
        "数えるのは Mod が受け取ったティックです。描画フレーム数や実時間ではありません。無効化した Mod のタイマーを次の有効化に使い回さないでください。",
    ),
    "world": (
        "ワールドとディメンション",
        "スポーンのタイミングで、クライアントに読み込まれたプレイヤーの人数をログに残します。ブロックを読む場合は、現在の <code>Dimension</code> の有無を先に確認します。",
        """\
// Mod
World& world() noexcept;

// World
std::optional<Player> localPlayer() const;
std::vector<Player> getAllPlayers() const;
std::vector<Player> getPlayers() const;
std::optional<Dimension> currentDimension() const;
std::optional<Dimension> getDimension(std::string_view typeId) const;
Result<void> sendMessage(std::string_view text) const;
std::optional<DynamicProperty> getDynamicProperty(std::string_view key) const;
Result<void> setDynamicProperty(std::string_view key, std::optional<DynamicProperty> value) const;

// Dimension, Block
std::optional<Block> getBlock(BlockPosition position) const; // Dimension
std::vector<Entity> getEntities() const;                     // Dimension
const std::string& typeId() const noexcept;                 // Block
BlockPosition location() const noexcept;                    // Block

struct BlockPosition { int x{}, y{}, z{}; };
using DynamicProperty = std::variant<bool, double, std::string, Vector3>;
""",
        """\
// Mod のメンバーとして追加
void onPlayerSpawn(bedrock::sdk::Player&) override {
    bedrock::sdk::Logger log("World");
    log.info("Players: ", world().getAllPlayers().size());
}
""",
        "ワールドはゲームのコールバック内で読みます。動的プロパティを削除するには <code>std::nullopt</code> を渡します。ワールドを越えて残したい値には設定ページを使います。",
    ),
    "entity": (
        "プレイヤーとエンティティ",
        "スポーンしたプレイヤーに短い挨拶を表示し、送れなかった場合は理由を記録します。<code>Player</code> は位置や体力を扱う <code>Entity</code> を継承しています。",
        """\
// Entity
bool isValid() const;
std::optional<std::string> typeId() const;
std::optional<Vector3> location() const;
std::optional<Rotation> getRotation() const;
std::optional<Dimension> dimension() const;
std::optional<ItemStack> getItemStack() const;
std::optional<DynamicProperty> getDynamicProperty(std::string_view key) const;
Result<void> setDynamicProperty(std::string_view key, std::optional<DynamicProperty> value) const;
std::optional<HealthComponent> health() const;
template<class T> std::optional<T> getComponent() const;

// Player : Entity
std::optional<std::string> name() const;
Result<void> sendMessage(std::string_view text) const;
Result<void> addEffect(std::string_view typeId, double duration, EffectOptions options = {}) const;
Result<bool> removeEffect(std::string_view typeId) const;
Result<std::vector<Effect>> getEffects() const;
Result<void> clearEffects() const;

struct Vector3 { float x{}, y{}, z{}; };
struct Rotation { float x{}, y{}; };
struct EffectOptions { std::uint8_t amplifier{}; bool showParticles{true}; };
struct Effect { std::string typeId; double duration{}; EffectOptions options; };

// MovementComponent, InventoryComponent, EquippableComponent
Vector3 velocity() const noexcept;                           // MovementComponent
std::size_t size() const noexcept;                          // InventoryComponent
std::optional<ItemStack> getItem(std::size_t slot) const;    // InventoryComponent
std::optional<ItemStack> getEquipment(EquipmentSlot slot) const; // EquippableComponent
enum class EquipmentSlot { MainHand, Offhand, Head, Chest, Legs, Feet };

// HealthComponent
float currentValue() const noexcept;
std::optional<float> maxValue() const;

// ItemStack
explicit ItemStack(std::string typeId, unsigned amount = 1);
const std::string& typeId() const noexcept;
unsigned amount() const noexcept;
""",
        source("examples/welcome.cpp"),
        "取得できなかった位置や最大体力は <code>std::nullopt</code> です。通知などの操作が返す <a href=\"result.html\">Result</a> とは区別します。",
    ),
    "result": (
        "エラーを処理する",
        "<code>Result&lt;T&gt;</code> は、操作が成功したかどうかと、成功時の値または失敗理由を返します。まず真偽を確かめてから対応する側だけを読みます。",
        """\
// Result<T>
bool hasValue() const noexcept;
explicit operator bool() const noexcept;
const T& value() const&;
const Error& error() const;

enum class ErrorCode { Invalid, AlreadyRegistered, NotFound, WrongType,
                       Storage, Unavailable, BufferTooSmall, Internal };
struct Error { ErrorCode code; std::string message; };
""",
        """\
// Mod のメンバーとして追加
void onPlayerSpawn(bedrock::sdk::Player& player) override {
    const auto effects = player.getEffects();
    bedrock::sdk::Logger log("Effects");
    if (!effects) {
        log.warn(effects.error().message);
        return;
    }
    log.info("Effects: ", effects.value().size());
}
""",
        "<code>Result&lt;void&gt;</code> に <code>value()</code> はありません。失敗理由には <code>error().code</code> と <code>error().message</code> を使えます。",
    ),
    "settings": (
        "設定を登録する",
        "<code>settings</code> でページを定義し、<code>registerSettings</code> に渡します。表示名には翻訳キーを使い、コードと日本語を分離します。",
        """\
// Mod
SettingsPage settings(std::string titleKey) const;
Result<void> registerSettings(const SettingsPage& page);

// Setting
static Setting toggle(std::string id, std::string labelKey, bool initial);
static Setting sessionToggle(std::string id, std::string labelKey, bool initial);
static Setting action(std::string id, std::string labelKey, std::string descriptionKey = {});
static Setting slider(std::string id, std::string labelKey, double initial,
                      double minimum, double maximum, double step);
static Setting choice(std::string id, std::string labelKey, std::string initial,
                      std::vector<std::pair<std::string, std::string>> choices);
static Setting text(std::string id, std::string labelKey, std::string descriptionKey = {});

static Setting input(std::string id, std::string labelKey, std::string initial = {},
                     std::string descriptionKey = {});
static Setting image(std::string id, std::string labelKey, std::span<const unsigned char> png,
                     std::string descriptionKey = {});

// SettingsPage
SettingsPage& add(Setting setting);
SettingsPage& locale(std::string id, std::vector<Translation> entries);
SettingsPage& onChange(SettingChanged callback);
SettingsPage& modName(std::string key);
Result<Subscription> registerScoped() const noexcept;
Result<void> registerPage(const Profile& profile) const noexcept;
Result<void> unregisterPage() const noexcept;
Result<SettingValue> value(std::string_view settingId) const noexcept;
using SettingValue = std::variant<bool, double, std::string>;
using SettingChanged = std::function<void(std::string_view, const SettingValue&)>;
struct Translation { std::string key; std::string value; };
""",
        source("examples/settings.cpp"),
        "設定画面が有効なビルドが必要です。無効化時に SDK がこの登録だけを解除します。自分でライフタイムを管理する場合は <code>registerScoped</code> の購読を保持します。",
    ),
    "keybinds": (
        "キーを割り当てる",
        "<code>keybinds()</code> で操作 ID と既定キーを登録します。キーが変更されても、ハンドラーは同じ操作 ID を受け取れます。",
        """\
// Mod
KeyBindings& keybinds() noexcept;
virtual void onKeybind(std::string_view, bool);

// KeyBindings
Result<void> add(std::string id, std::string labelKey, Key defaultKey);
void locale(std::string id, std::vector<Translation> entries);
std::optional<Key> key(std::string_view id) const;
Events<KeybindEvent> changed;
struct KeybindEvent { std::string_view id; bool pressed; };
struct Translation { std::string key; std::string value; };
""",
        """\
// Mod のメンバーとして追加（<stdexcept> もインクルード）
void onEnable() override {
    auto& keys = keybinds();
    const auto added = keys.add("greet", "key.greet", bedrock::sdk::Key::C);
    if (!added) throw std::runtime_error(added.error().message);
    keys.locale("ja_JP", {{"key.greet", "あいさつ"}});
}

void onKeybind(std::string_view id, bool pressed) override {
    if (id == "greet" && pressed) bedrock::sdk::Logger("Hello").info("Hello!");
}
""",
        "英字、数字、Tab、Space、F1〜F12 が使えます。コールバックを抜けた後も <code>id</code> が必要なら <code>std::string</code> にコピーします。",
    ),
    "commands": (
        "コマンドを定義する",
        "<code>CommandBuilder</code> に名前と説明を渡し、引数の並びとハンドラーを設定します。下の関数は定義を返すだけで、登録や実行は行いません。",
        """\
// CommandBuilder
explicit CommandBuilder(std::string name, std::string description = {});
CommandBuilder& overload(std::vector<CommandParameter> parameters);
CommandDefinition executes(std::function<void(const std::string&)> handler) const;

// CommandParam
static CommandParameter string(std::string name, bool optional = false);
static CommandParameter integer(std::string name, bool optional = false);
static CommandParameter message(std::string name, bool optional = false);
static CommandParameter choice(std::string name, std::string enumName, bool optional = false);

enum class CommandParameterType { Integer, Message, CustomEnum, PacketEnum, String };
struct CommandParameter {
    std::string name;
    CommandParameterType type{CommandParameterType::Message};
    std::string enumName;
    bool optional{};
};
struct CommandDefinition {
    std::string name;
    std::string description;
    std::vector<std::vector<CommandParameter>> overloads;
    std::function<void(const std::string&)> handler;
};
struct CommandEnum {
    std::string name;
    std::vector<std::string> values;
    std::string mergedFrom;
    bool merged{};
};
""",
        """\
#include <bedrock/sdk.hpp>
namespace sdk = bedrock::sdk;

sdk::CommandDefinition hello() {
    return sdk::CommandBuilder("hello", "Say hello")
        .overload({sdk::CommandParam::string("name", true)})
        .executes([](const std::string&) {
            sdk::Logger("Hello").info("Hello!");
        });
}
""",
        "コマンド名にはスラッシュを付けません。省略可能な引数は必須引数の後、残りの文章を受け取る <code>message</code> は最後に置きます。不正な定義は <code>std::invalid_argument</code> になります。",
    ),
    "packets": (
        "タイトルの通知を読む",
        "ホストから受け取った <code>TitleEvent</code> の種類を見て、通常のタイトルだけを表示用の文字列に変換します。サブタイトルや JSON 形式には別の処理が必要です。",
        """\
enum class TitleType { Clear, Reset, SetTitle, SetSubtitle, ActionBar, Times,
                       SetTitleJson, SetSubtitleJson, Unknown };
struct TitleEvent { TitleType type{TitleType::Unknown}; std::string text; };
""",
        """\
#include <bedrock/sdk.hpp>
namespace sdk = bedrock::sdk;

std::string titleText(const sdk::TitleEvent& event) {
    if (event.type != sdk::TitleType::SetTitle) return {};
    return event.text;
}
""",
        "ここで扱うのは通知後の値です。参照をコールバックの外に持ち出す代わりに、必要な文字列だけをコピーします。",
    ),
    "world-render": (
        "ワールドに線を描く",
        "描画コールバックで受け取った <code>WorldRenderer</code> に線分を渡します。下の例では描画原点から見て、X 軸方向に 1 ブロックの線を描きます。",
        """\
// WorldRenderer
Vector3 origin() const noexcept;
bool drawLines(std::span<const WorldLineSegment> segments,
               std::array<float, 4> rgba, float thickness = 1.0f) noexcept;
bool drawNameQuad(std::array<WorldNameVertex, 4> vertices,
                  std::array<float, 4> rgba = {1.0f, 1.0f, 1.0f, 1.0f}) noexcept;

struct WorldLineSegment { Vector3 from{}; Vector3 to{}; };
struct WorldNameVertex { Vector3 position{}; };
""",
        """\
#include <bedrock/sdk.hpp>
namespace sdk = bedrock::sdk;

bool drawAxis(sdk::WorldRenderer& renderer) {
    const sdk::WorldLineSegment axis{{0.f, 0.f, 0.f}, {1.f, 0.f, 0.f}};
    return renderer.drawLines(std::span{&axis, 1}, {0.f, 0.f, 1.f, 1.f});
}
""",
        "描画はコールバック内に限ります。絶対座標から描くときは、各頂点から <code>origin()</code> を引いてください。",
    ),
    "overlay": (
        "オーバーレイの表示設定",
        "表示専用の画面を用意するときは、最初から表示するか、キー入力を受け付けるかを分けて決めます。例は入力を受け取らない設定です。",
        """\
struct OverlayOptions {
    unsigned toggleVirtualKey = 0x79;
    bool initiallyVisible = true;
    bool captureInput = true;
    bool nativeCursor = true;
};
""",
        """\
#include <bedrock/sdk.hpp>

bedrock::sdk::OverlayOptions readOnlyPanel() {
    bedrock::sdk::OverlayOptions options;
    options.initiallyVisible = true;
    options.captureInput = false;
    return options;
}
""",
        "既定の表示切替は F10 です。設定を作るだけでは画面は表示されません。オーバーレイ対応のクライアントが必要です。",
    ),
    "profiles": (
        "ビルドの一致を確認する",
        "ホストから受け取ったプロファイルのバージョンを、対象にしたゲームのビルド番号と比較します。異なる場合は処理を続けません。",
        """\
// Profile
std::string version() const noexcept;
""",
        """\
#include <bedrock/sdk.hpp>

bool matchesBuild(const bedrock::sdk::Profile& profile) {
    return profile.version() == "1.26.70.3";
}
""",
        "同じゲーム名でもビルド番号が違えば互換とは限りません。配布物と対象バージョンが一致するか <a href=\"../migration.html#verify\">移行チェック</a> で確認してください。",
    ),
    "client-info": (
        "フレームレートを読む",
        "ローカルのフレームレートを、値が得られたときだけ記録します。全フレームにログを出す代わりに、必要なタイミングで読みます。",
        """\
// Player
double fps() const;
""",
        """\
// Mod のメンバーとして追加
void onPlayerSpawn(bedrock::sdk::Player& player) override {
    const auto fps = player.fps();
    if (fps > 0) bedrock::sdk::Logger("Display").info("FPS: ", fps);
}
""",
        "FPS は直近 1 秒の値です。取得できないときの 0 は実際のフレームレートを表しません。",
    ),
    "content_log": (
        "Creator Content Log に出力する",
        "有効化されたことをゲーム内の Creator Content Log に残します。ファイルにも記録したい場合は <a href=\"logging.html\">Logger</a> を使います。",
        """\
enum class LogLevel : unsigned char { Debug=0, Info=1, Warn=2, Error=3, Off=4 };

// ContentLog
static bool available() noexcept;
static void write(LogLevel level, std::string_view tag, std::string_view message) noexcept;
""",
        """\
// Mod のメンバーとして追加
void onEnable() override {
    bedrock::sdk::ContentLog::write(bedrock::sdk::LogLevel::Info, "Hello", "Ready");
}
""",
        "<code>available()</code> は SDK 側の出力先の有無を示します。メッセージが見えなければゲーム側の Creator Content Log の表示設定を確認してください。",
    ),
    "logging": (
        "ログをファイルに残す",
        "Mod 名をタグにして、レベル付きのログを記録します。ファイルを開けた場合だけ <code>FileLogSink</code> を接続します。",
        """\
enum class LogLevel : unsigned char { Debug=0, Info=1, Warn=2, Error=3, Off=4 };

// Logger
explicit Logger(std::string tag = "Bedrock", LogLevel minimum = LogLevel::Info);
void setLevel(LogLevel level) noexcept;
LogLevel level() const noexcept;
void debug(std::string_view message);
void info(std::string_view message);
void warn(std::string_view message);
void error(std::string_view message);
template<class... Parts> void debug(Parts&&... parts);
template<class... Parts> void info(Parts&&... parts);
template<class... Parts> void warn(Parts&&... parts);
template<class... Parts> void error(Parts&&... parts);

// FileLogSink
enum class OpenMode { ClearOnOpen, Append };
bool open(const std::filesystem::path& path, OpenMode mode = OpenMode::ClearOnOpen);
void attach(Logger& logger) noexcept;
void close() noexcept;
bool isOpen() const noexcept;
""",
        """\
#include <bedrock/sdk.hpp>

void writeLog() {
    bedrock::sdk::FileLogSink file;
    bedrock::sdk::Logger log("Hello");
    if (file.open("hello.log")) file.attach(log);
    log.info("Ready");
}
""",
        "出力先を先に作り、<code>Logger</code> より長く保持します。連続する通知は条件や頻度を絞ってください。",
    ),
}
