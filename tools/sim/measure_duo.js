// SPDX-License-Identifier: Apache-2.0
// playwright-cli run-code --filename=tools/sim/measure_duo.js on a fresh 1-3 page.
async page => {
  const button = name => page.getByRole('button', { name, exact: true });
  const guest = page.getByRole('region', { name: '2 号队友' });
  const results = {};
  await guest.getByText('待命', { exact: true }).waitFor({ timeout: 5000 });
  if (!await button('正常').isVisible()) await button('网络测试').click();

  // show() updates the status immediately after drawImage(). Do not time the
  // Playwright transport, the OS keyboard driver or physical screen refresh.
  await page.evaluate(() => {
    const item = document.querySelectorAll('section .action')[1];
    window.jumpTimes = [];
    let key = 0;
    window.addEventListener('keydown', event => {
      if (event.code === 'ArrowUp') key = performance.now();
    });
    new MutationObserver(() => {
      if (key && item.innerText === '起跳') {
        window.jumpTimes.push(Math.round((performance.now() - key) * 10) / 10);
        key = 0;
      }
    }).observe(item, { childList: true, subtree: true });
  });

  for (const profile of ['正常', '延迟', '丢包', '混合弱网']) {
    const preset = button(profile);
    await preset.click();
    await page.waitForTimeout(400);
    if (await preset.getAttribute('aria-pressed') !== 'true') throw Error('Preset failed: ' + profile);
    for (let i = 0; i < 20; i++) {
      await page.keyboard.press('ArrowUp', { delay: 30 });
      await guest.getByText('起跳', { exact: true }).waitFor({ timeout: 3000 });
      await page.keyboard.press('r');
      await guest.getByText('待命', { exact: true }).waitFor({ timeout: 3000 });
      await page.waitForTimeout(20 + i * 7 % 93);
    }
    const ms = await page.evaluate(() => window.jumpTimes.splice(0));
    if (ms.length !== 20) throw Error(profile + ': ' + ms.length + '/20 jumps');
    const sorted = [...ms].sort((a, b) => a - b);
    results[profile] = {
      ms, count: ms.length, p50: sorted[9], p95: sorted[18], max: sorted[19],
      rate: await page.locator('#rate').innerText()
    };
  }
  return results;
}
