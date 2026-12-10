#pragma once
#include <nlohmann/json.hpp>
#include <string_view>
#include <string>
#include <stdexcept>
namespace bedrock {
// Schema 1 profiles support Minecraft class names under layouts. Legacy files
// remain readable. Aliases exist only in this adapter view, never in the file.
inline nlohmann::json parseNativeProfile(std::string_view text) {
    auto root = nlohmann::json::parse(text.begin(), text.end());
    if (!root.contains("layouts")) return root;
    auto& layouts = root.at("layouts");
    if (!layouts.is_object()) throw std::invalid_argument("layouts must be an object");
    const auto expand=[&](const auto& self,nlohmann::json& node,unsigned depth)->void {
        if(depth>64)throw std::invalid_argument("layout reference nesting limit");
        if(node.is_object()){
            if(node.size()==1&&node.contains("symbol")&&node.at("symbol").is_string()){
                const auto name=node.at("symbol").get<std::string>();
                const auto definition=root.at("symbols").at(name);
                if(!definition.contains("rva")||!definition.contains("entry_check"))
                    throw std::invalid_argument("layout reference is not a canonical function: "+name);
                node=definition;node["symbol"]=name;return;
            }
            for(auto& child:node.items())self(self,child.value(),depth+1);
        }else if(node.is_array())for(auto& child:node)self(self,child,depth+1);
    };
    expand(expand,layouts,0);
    // Expansion is idempotent: callers may hand back an already-expanded
    // profile (the native adapters do this when they share one parsed root).
    // Re-expanding must not fail, but a conflicting legacy alias is still a
    // malformed profile and keeps failing closed.
    const auto alias=[&](const char* key,const char* layout){
        if(!layouts.contains(layout))return;
        const auto& definition=layouts.at(layout);
        if(root.contains(key)){
            if(root.at(key)!=definition)throw std::invalid_argument(std::string("duplicate layout: ")+layout);
            return;
        }
        root[key]=definition;
    };
    alias("native_keyboard","GameCore");
    alias("native_actors","Actor");
    alias("native_items","ItemStack");
    alias("native_player_identity","LocalPlayer");
    alias("native_world","BlockSource");
    alias("native_motion","StateVectorComponent");
    alias("native_camera","Camera");
    alias("native_packets","PacketSender");
    alias("native_client_commands","CommandRegistry");
    alias("native_gui","GuiData");
    alias("native_world_render","LevelRenderer");
    alias("native_world_events","ClientInstance");
    alias("native_command_requests","CommandRequestPacket");
    return root;
}
// Fill a missing/outdated layout from the bundled definition only when all
// executable fingerprints match. Legacy caches may have no layouts object.
inline nlohmann::json selectNativeLayoutProfile(std::string_view selected,
                                                std::string_view embedded,
                                                const char *layout, int minimumRevision = 0) {
    auto current = parseNativeProfile(selected);
    const auto usable = [&](const nlohmann::json &root) {
        return root.contains("layouts") && root.at("layouts").contains(layout) &&
            root.at("layouts").at(layout).value("revision", 0) >= minimumRevision;
    };
    if (usable(current)) return current;
    auto fallback = parseNativeProfile(embedded);
    for (const auto *field : {"sha256", "text_sha256", "size_of_image", "text_rva", "text_size"})
        if (current.at("target").at(field) != fallback.at("target").at(field))
            throw std::invalid_argument("embedded layout belongs to another executable");
    if (!usable(fallback))
        throw std::invalid_argument(std::string("missing or outdated SDK layout: ") + layout);
    return fallback;
}
} // namespace bedrock
