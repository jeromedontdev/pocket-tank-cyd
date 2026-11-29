/* Test the local-only Web Serial diagnostics page: node tools/test_serial_logger.cjs [--edge]. */
const assert = require("node:assert/strict");
const fs = require("node:fs");
const http = require("node:http");
const path = require("node:path");
const { chromium } = require("../.browser-tools/node_modules/playwright");
const root = path.resolve(process.env.POCKET_TANK_WEB_ROOT || path.join(__dirname, "..", "web"));

async function main() {
  const html = fs.readFileSync(path.join(root, "serial-log.html"));
  const server = http.createServer((req, res) => {
    if (req.url === "/serial-log.html") res.writeHead(200, { "Content-Type": "text/html" }).end(html);
    else res.writeHead(404).end();
  });
  await new Promise(resolve => server.listen(0, "127.0.0.1", resolve));
  let browser;
  try {
    browser = await chromium.launch({ headless: true,
      ...(process.argv.includes("--edge") ? { channel: "msedge" } : {}) });
    const url = `http://127.0.0.1:${server.address().port}/serial-log.html`;
    for (const width of [1100, 375]) {
      const context = await browser.newContext({ viewport: { width, height: 900 }, acceptDownloads: true });
      const page = await context.newPage();
      const errors = [];
      page.on("pageerror", error => errors.push(error.message));
      await page.addInitScript(() => {
        window.test = { requests: 0, opens: 0, closes: 0, signals: 0, writes: 0, mode: "ok" };
        Object.defineProperty(navigator, "clipboard", { value: { writeText: async text => { window.test.copied = text; } } });
        Object.defineProperty(navigator, "serial", { value: {
          requestPort: async () => {
            window.test.requests++;
            if (window.test.mode === "cancel") throw new DOMException("Cancelled", "NotFoundError");
            return {
              async open(options) {
                window.test.opens++;
                window.test.options = options;
                if (window.test.mode === "busy") throw new Error("Port already in use");
                this.readable = new ReadableStream({ start(controller) { window.test.controller = controller; } });
              },
              get readable() { return this._stream || window.test.stream; },
              set readable(value) { this._stream = value; },
              setSignals: async () => { window.test.signals++; },
              close: async () => {
                window.test.closes++;
                if (window.test.mode === "close-fail") throw new Error("Synthetic close failure");
              },
              writable: { getWriter: () => { window.test.writes++; } },
            };
          },
        } });
      });
      await page.goto(url);
      assert.equal(await page.evaluate(() => window.test.requests), 0);
      assert.equal(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), true);
      await page.evaluate(() => { window.test.mode = "cancel"; });
      await page.locator("#connect").click();
      await page.waitForFunction(() => document.querySelector("#status").textContent.includes("No port selected"));
      await page.evaluate(() => { window.test.mode = "busy"; });
      await page.locator("#connect").click();
      await page.waitForFunction(() => document.querySelector("#status").textContent.includes("Port already in use"));
      await page.evaluate(() => { window.test.mode = "ok"; });
      await page.locator("#connect").click();
      await page.waitForFunction(() => document.querySelector("#status").textContent.startsWith("Connected"));
      assert.deepEqual(await page.evaluate(() => window.test.options), { baudRate: 115200 });
      await page.evaluate(() => {
        window.test.controller.enqueue(new Uint8Array([0x41, 0xe2, 0x82]));
        window.test.controller.enqueue(new Uint8Array([0xac, 0x42]));
      });
      await page.waitForFunction(() => document.querySelector("#log").value === "A€B");
      await page.locator("#log").fill("redacted");
      await page.locator("#copy").click();
      assert.equal(await page.evaluate(() => window.test.copied), "redacted");
      const download = page.waitForEvent("download");
      await page.locator("#download").click();
      const saved = await download;
      assert.equal(saved.suggestedFilename(), "pocket-tank-serial-log.txt");
      assert.equal(fs.readFileSync(await saved.path(), "utf8"), "redacted");
      await page.evaluate(() => window.test.controller.enqueue(new TextEncoder().encode("x".repeat(300000))));
      await page.waitForFunction(() => document.querySelector("#log").value.length === 256 * 1024);
      assert.equal(await page.locator("#log").inputValue(), "x".repeat(256 * 1024));
      await page.locator("#disconnect").click();
      await page.waitForFunction(() => window.test.closes === 1 && !document.querySelector("#connect").disabled);
      assert.match(await page.locator("#status").textContent(), /Disconnected/);
      await page.locator("#clear").click();
      assert.equal(await page.locator("#copy").isDisabled(), true);
      await page.locator("#connect").click();
      await page.waitForFunction(() => document.querySelector("#status").textContent.startsWith("Connected"));
      await page.evaluate(() => window.test.controller.error(new Error("Cable disconnected")));
      await page.waitForFunction(() => window.test.closes === 2 && !document.querySelector("#connect").disabled);
      assert.match(await page.locator("#status").textContent(), /Cable disconnected/);
      await page.evaluate(() => { window.test.mode = "close-fail"; });
      await page.locator("#connect").click();
      await page.waitForFunction(() => document.querySelector("#status").textContent.startsWith("Connected"));
      await page.locator("#disconnect").click();
      await page.waitForFunction(() => document.querySelector("#status").textContent.includes("Synthetic close failure"));
      assert.equal(await page.locator("#connect").isDisabled(), true);
      assert.deepEqual(await page.evaluate(() => [window.test.signals, window.test.writes]), [0, 0]);
      assert.deepEqual(errors, []);
      await context.close();
    }
    const unsupported = await browser.newContext();
    const page = await unsupported.newPage();
    await page.addInitScript(() => { delete Navigator.prototype.serial; });
    await page.goto(url);
    assert.equal(await page.locator("#connect").isDisabled(), true);
    assert.match(await page.locator("#status").textContent(), /Web Serial is unavailable/);
    await unsupported.close();
    console.log("PASS: serial logger desktop/mobile, cancellation, busy port, UTF-8, redaction, bounded output, download and disconnect");
  } finally {
    if (browser) await browser.close();
    await new Promise(resolve => server.close(resolve));
  }
}
main().catch(error => { console.error(error); process.exitCode = 1; });
