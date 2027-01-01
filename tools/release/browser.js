// SPDX-License-Identifier: Apache-2.0
// Embedded by browser.py. No local server or browser file permissions needed.
function startSnapJumpPlayer(context, present, onError) {
  'use strict';
  let game, step, last, accumulator = 0, previous = new Map();
  const startup = [];
  const text = new TextDecoder();
  const image = context.createImageData(480, 480);
  const colors = new Uint8ClampedArray(65536 * 4);
  for (let c = 0; c < 65536; c++) {
    colors[c*4] = Math.floor((c >> 11)*255/31);
    colors[c*4+1] = Math.floor(((c >> 5) & 63)*255/63);
    colors[c*4+2] = Math.floor((c & 31)*255/31);
    colors[c*4+3] = 255;
  }
  const palette = new Uint32Array(colors.buffer);
  const rgba = new Uint32Array(image.data.buffer);

  function input(codes, points) {
    if (!game) {
      startup.push([codes, new Map(points)]);
      return;
    }
    // Match the Host's complete contact list, including the last up position.
    for (const [id, p] of previous) if (!points.has(id)) game.pointer(id, p.x, p.y, 0);
    for (const [id, p] of points) game.pointer(id, p.x, p.y, 1);
    previous = new Map(points);
    for (const code of codes) game.action(code);
  }

  function paint(now) {
    try {
      // Limit catch-up after sleep or a slow tab. Never replay hidden-tab time.
      accumulator += Math.min(100, Math.max(0, now - (last ?? now)));
      last = now;
      if (accumulator >= step) {
        while (accumulator >= step) {
          game.tick();
          accumulator -= step;
        }
        const pixels = game.draw(), state = game.state();
        if (!pixels || !state) throw new Error('Game frame unavailable');
        const memory = game.memory.buffer;
        const rgb565 = new Uint16Array(memory, pixels, rgba.length);
        for (let i = 0; i < rgba.length; i++) rgba[i] = palette[rgb565[i]];
        context.putImageData(image, 0, 0);
        const json = new Uint8Array(memory, state, 4096);
        present(JSON.parse(text.decode(json.subarray(0, json.indexOf(0)))));
      }
      requestAnimationFrame(paint);
    } catch (e) { onError(e); }
  }

  async function load() {
    const bytes = Uint8Array.from(atob('WASM_BASE64'), c => c.charCodeAt(0));
    const {instance} = await WebAssembly.instantiate(bytes, {
      wasi_snapshot_preview1: {
        // WASI errno BADF. The game has no preopened directories.
        fd_prestat_get: () => 8, fd_prestat_dir_name: () => 8,
        proc_exit(code) { throw new Error('Player exited ' + code); },
        random_get(ptr, n) {
          crypto.getRandomValues(new Uint8Array(game.memory.buffer, ptr, n));
          return 0;
        }
      }
    });
    game = instance.exports;
    game._initialize();
    const hz = game.start();
    if (!hz) throw new Error('Cannot initialize the game');
    accumulator = step = 1000/hz;
    for (const args of startup) input(...args);
    startup.length = 0;
    document.addEventListener('visibilitychange', () => { last = undefined; });
    requestAnimationFrame(paint);
  }
  load().catch(onError);
  return {input};
}
