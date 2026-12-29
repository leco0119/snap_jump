// SPDX-License-Identifier: Apache-2.0
// Run via playwright-cli on a fresh Six.cmd page. All six local views are visible.
async page => {
  const button = name => page.getByRole('button', { name, exact: true });
  const reset = async () => page.waitForFunction(() => {
    const status = [...document.querySelectorAll('section .action')];
    return status.length === 6 && status.every(el => el.innerText === '待命');
  }, null, { timeout: 5000 });
  await reset();
  if (!await button('正常').isVisible()) await button('网络测试').click();
  const stats = () => page.evaluate(async () => (await fetch('/api/v1/network')).json());

  // Observe only the status written immediately after each native drawImage.
  await page.evaluate(() => {
    const codes = ['KeyW', 'ArrowUp', 'KeyI', 'KeyT', 'KeyX', 'KeyB'];
    window.jumps = codes.map(() => []);
    const down = codes.map(() => null);
    window.addEventListener('keydown', event => {
      const i = codes.indexOf(event.code);
      if (i >= 0 && !event.repeat) down[i] = performance.now();
    });
    document.querySelectorAll('section .action').forEach((label, i) => {
      new MutationObserver(() => {
        if (down[i] !== null && label.innerText === '起跳') {
          window.jumps[i].push(Math.round((performance.now() - down[i]) * 10) / 10);
          down[i] = null;
        }
      }).observe(label, { childList: true, subtree: true });
    });
  });
  const results = {};
  const keys = ['w', 'ArrowUp', 'i', 't', 'x', 'b'];
  for (const profile of ['正常', '延迟', '丢包', '混合弱网']) {
    const preset = button(profile);
    await preset.click();
    await page.waitForTimeout(500);
    if (await preset.getAttribute('aria-pressed') !== 'true') throw Error('Preset failed: ' + profile);
    const a = await stats();
    for (let n = 0; n < 20; n++) {
      // Rotate which seat goes first in the burst so one seat has no systematic lead.
      const burst = keys.slice(n % 6).concat(keys.slice(0, n % 6));
      for (const key of burst) await page.keyboard.down(key);
      await page.waitForTimeout(30);
      for (const key of burst) await page.keyboard.up(key);
      await page.waitForFunction(n => window.jumps.every(list => list.length === n + 1), n, { timeout: 3000 });
      await page.keyboard.press('r');
      await reset();
      await page.waitForTimeout(20 + n * 7 % 93);
    }
    const b = await stats();
    const duration = b.wall_s - a.wall_s;
    const samples = await page.evaluate(() => window.jumps.map(list => list.splice(0)));
    const round = value => Math.round(value * 10) / 10;
    const summary = ms => {
      const sorted = [...ms].sort((a, b) => a - b);
      return { n: ms.length, p50: sorted[Math.ceil(ms.length / 2) - 1],
        p95: sorted[Math.ceil(ms.length * 0.95) - 1], max: sorted.at(-1) };
    };
    results[profile] = {
      profile: b.profile, seconds: round(duration), cpu_pct: round((b.cpu_s - a.cpu_s) * 100 / duration),
      tx_kib_s: round((b.tx_bytes - a.tx_bytes) / 1024 / duration),
      dropped: b.dropped - a.dropped, reconnects: b.reconnects - a.reconnects,
      hz: b.hz, owner: summary(samples[0]), guests: summary(samples.slice(1).flat()),
      seats: samples.map(summary), samples
    };
  }
  return results;
}
