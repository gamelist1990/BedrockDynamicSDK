// Client-observable subset, not a second world or scheduler. One instance per mod.
(function (sdk) {
  "use strict";
  const { world, system, Entity, Player, Dimension, Block, Effect, ItemStack,
          EquipmentSlot, TicksPerSecond } = sdk;

  // Share event objects, class identities, and timers with @bedrock/sdk. Explicit
  // allowlists prevent client-only registries from leaking through this facade.
  const serverWorld = Object.freeze({
    afterEvents: world.afterEvents,
    getAllPlayers: world.getAllPlayers,
    getPlayers: world.getPlayers,
    getDimension: world.getDimension,
    sendMessage: world.sendMessage,
    getDynamicProperty: world.getDynamicProperty,
    setDynamicProperty: world.setDynamicProperty,
  });

  function waitTicks(ticks) {
    if (!Number.isInteger(ticks) || ticks < 1 || ticks > 0x7fffffff)
      throw new RangeError("waitTicks expects a positive integer up to 2147483647");
    return new Promise(resolve => system.runTimeout(resolve, ticks));
  }

  // Give each live generator one step per local pulse. Never call return() on
  // a running generator: a job can cancel itself before its next yield.
  const jobs = new Map();
  function clearJob(id) {
    const job = jobs.get(id);
    if (!job) return;
    jobs.delete(id);
    system.clearRun(id);
    if (!job.running) job.iterator.return?.();
  }
  function runJob(iterator) {
    if (!iterator || typeof iterator.next !== "function" ||
        typeof iterator[Symbol.iterator] !== "function")
      throw new TypeError("runJob expects a synchronous generator");
    const job = { iterator, running: false };
    const id = system.runInterval(() => {
      job.running = true;
      let done = true;
      try {
        done = iterator.next().done;
      } catch (error) {
        console.error("system.runJob:", error);
      } finally {
        job.running = false;
        if (done) {
          jobs.delete(id);
          system.clearRun(id);
        } else if (!jobs.has(id)) {
          iterator.return?.();
        }
      }
    }, 1);
    jobs.set(id, job);
    return id;
  }

  const serverSystem = Object.freeze({
    get currentTick() { return system.currentTick; },
    run: system.run,
    runInterval: system.runInterval,
    runTimeout: system.runTimeout,
    clearRun(id) { if (!jobs.has(id)) system.clearRun(id); },
    waitTicks, runJob, clearJob,
  });
  return Object.freeze({
    world: serverWorld, system: serverSystem, Entity, Player, Dimension, Block,
    Effect, ItemStack, EquipmentSlot, TicksPerSecond,
  });
})
