# はじめての C++ Mod

使うのは C++20、CMake ターゲット `bedrock::sdk` とヘッダー `<bedrock/sdk.hpp>`。
TypeScript なら [ScriptClient](scriptclient.md) へ。

## スポーン時にメッセージを出す

`onEnable()` で設定を登録しておけば、無効化時の登録解除は SDK が行います。
次は設定を毎フレーム読まず、ローカルプレイヤーが現れたときだけ読む例です。

```cpp
#include <bedrock/sdk.hpp>
#include <stdexcept>
#include <variant>

class Welcome final : public bedrock::sdk::Mod {
public:
    Welcome() : Mod("welcome") {}

private:
    void onEnable() override {
        auto page = settings("title");
        page.add(bedrock::sdk::Setting::toggle("enabled", "greet", true))
            .locale("en_US", {{"title", "Welcome"}, {"greet", "Greet on spawn"}})
            .locale("ja_JP", {{"title", "あいさつ"}, {"greet", "参加時に表示"}});
        if (auto result = registerSettings(page); !result)
            throw std::runtime_error(result.error().message);
    }

    void onPlayerSpawn(bedrock::sdk::Player& player) override {
        const auto enabled = settings("title").value("enabled");
        if (!enabled) throw std::runtime_error(enabled.error().message);
        if (!std::get<bool>(enabled.value())) return;
        if (auto sent = player.sendMessage("Welcome!"); !sent)
            throw std::runtime_error(sent.error().message);
    }
};
```

ホスト側は `Welcome` を先に生成し、次に `bedrock::sdk::ClientHost` を生成します。
ローダースレッドで `host.start(mod)`、終了時に `host.stop()` を呼び、両方の
`Result<void>` を確認してください。`DllMain` や Mod のコールバックでは開始・停止しません。
`onPlayerSpawn` はローカルプレイヤーの初回取得・識別子の変更を通知します。
サーバー全員の参加イベントではありません。

## 購読を解除し忘れないために

次は、アプリ側の通知を購読し、メッセージをログに残す Mod です。
購読用のメンバー変数や解除だけの `onDisable` は不要です。

```cpp
#include <bedrock/sdk.hpp>
#include <string>

struct Notice { std::string text; };

class Notices final : public bedrock::sdk::Mod {
public:
    explicit Notices(bedrock::sdk::Events<Notice>& source)
        : Mod("notices"), source_(source) {}

private:
    void onEnable() override {
        listen(source_, [this](const Notice& event) { log_.info(event.text); });
        system().run([this] { log_.info("First tick"); });
    }
    bedrock::sdk::Events<Notice>& source_;
    bedrock::sdk::Logger log_{"Notices"};
};
```

`source` は Mod より長く保持し、有効化後に同じスレッドで
`source.publish(Notice{"Ready"});` を呼びます。通知は同期的です。
スレッドをまたぐ仕事は共有データを保護し、ゲーム専用の処理は所有 tick で行ってください。

## 既存コードからの移行

| 目的 | 従来 | 新しい書き方 |
| --- | --- | --- |
| 設定ページ | `page.registerPage()` と手動解除 | `registerSettings(page)` の結果を確認 |
| イベント | `signal.subscribe(fn)` の戻り値を保持 | `listen(signal, fn)` |
| ほかの購読 | `Subscription` をメンバーに保存 | `own(std::move(subscription))` |
| 後処理 | 終了経路ごとに解放 | 取得時に `onCleanup(fn)` を登録 |
| 初回 tick | 毎回フラグ判定 | `system().run(fn)` |

Mod の登録関数は `onEnable` または有効化中の処理から使います。
初期化の途中で失敗しても、登録済みの後処理は逆順に実行されます。
独立した機能なら `bedrock::sdk::Scope` の `listen` / `own` / `onCleanup` が使えます。
`clear()` は全件を解放して最初の例外を `std::exception_ptr` で返し、成功時は空です。
参照するリソースを先に宣言し、`Scope` を最後に宣言すれば破棄順が逆になります。

## コマンドを組み立てる

```cpp
#include <bedrock/sdk.hpp>

auto echoCommand(bedrock::sdk::Logger& log) {
    using namespace bedrock::sdk;
    return CommandBuilder("echo", "Log the command line")
        .overload({CommandParam::message("text")})
        .overload({})
        .executes([&log](const std::string& line) { log.info(line); });
}
```

`executes` の戻り値は従来と同じ `CommandDefinition` です。
ビルダーは定義を検査するだけで自動登録はしません。既存の `Commands` に渡し、
ロガーはコマンドより長く保持します。ハンドラーには解析済み引数ではなく従来どおり行全体が届きます。
任意引数は `CommandParam::integer("count", true)` のように末尾に置き、
残りの行を扱う `message` の後には引数を置かないでください。

詳しい制約は [SDK のライフサイクル](stage-a-sdk-design.md)、
実際の採用例は [DynamicClient](../exsample/DynamicClient/src/client.cpp) と
[設定の復元処理](../exsample/DynamicClient/src/settings.cpp) を参照してください。
