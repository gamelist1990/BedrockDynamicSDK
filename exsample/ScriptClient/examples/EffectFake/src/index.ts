import { TicksPerSecond, type Player } from "@minecraft/server";
import { system, world, type CommandContext } from "@bedrock/sdk";

// Commands and local-player lookup are client extensions. Never guess the
// local player from the first entry in world.getPlayers().
function local(action: (player: Player, ctx: CommandContext) => void) {
  return (ctx: CommandContext) => {
    const player = world.getLocalPlayer();
    if (!player?.isValid) {
      ctx.respond("[EffectFake] ワールドに入ってから実行してください");
      return;
    }
    action(player, ctx);
  };
}

system.commands.register("effectfake", [
  {
    literals: ["give"],
    parameters: [
      { name: "effect", kind: "effect" },
      { name: "duration", kind: "duration", optional: true, default: 30 * TicksPerSecond, infinity: true },
      { name: "amplifier", kind: "int", optional: true, default: 0, min: 0, max: 255, suggestions: [0, 1, 2, 3, 4, 9] },
      { name: "visible", kind: "bool", optional: true, default: true },
    ],
    execute: local((player, ctx) => {
      const id = ctx.get<string>("effect");
      const ticks = ctx.get<number>("duration");
      const amplifier = ctx.get<number>("amplifier");
      player.addEffect(id, ticks, { amplifier, showParticles: ctx.get<boolean>("visible") });
      const duration = ticks === Infinity ? "∞" : `${ticks / TicksPerSecond}秒`;
      player.sendMessage(`§a[EffectFake] ${id} を付けた（${duration} / 強さ ${amplifier}）`);
    }),
  },
  {
    literals: ["clear"],
    parameters: [{ name: "effect", kind: "effect", optional: true }],
    execute: local((player, ctx) => {
      const id = ctx.getOptional<string>("effect");
      if (!id) {
        player.clearEffects();
        player.sendMessage("§a[EffectFake] 全ての効果を消した");
      } else if (player.removeEffect(id)) {
        player.sendMessage(`§a[EffectFake] ${id} を消した`);
      } else {
        player.sendMessage(`[EffectFake] ${id} は付いていません`);
      }
    }),
  },
]);
