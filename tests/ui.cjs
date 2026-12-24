// Run from the repo root with playwright-core and Chrome installed.
const { chromium } = require("playwright-core");
const assert = require("node:assert/strict"),
  fs = require("node:fs");
const path = require("node:path");
const port = {
  mode: 1,
  port: 4001,
  baud: 9600,
  parity: 0,
  bits: 8,
  stop: 1,
  idle: 120,
  response: 1000,
  readonly: 0,
  first: 1,
  last: 247,
  rx: 152120,
  tx: 24101,
  errors: 0,
  rejected: 0,
  timeouts: 0,
  ready: true,
  active: true,
  peer: "192.168.1.25",
};
const status = {
  ip: "192.168.1.101",
  ssid: "Factory 2.4G",
  device: "DBI.Gateway",
  hostname: "RSC3-BA58CE",
  ap: false,
  mask: "255.255.255.0",
  gateway: "192.168.1.1",
  mac: "02:00:00:BA:58:CE",
  channel: 6,
  rssi: -54,
  uptime: 76340,
  cpuModel: "ESP32-C3",
  cpuMHz: 160,
  cpuCores: 1,
  cpuLoad: 12.4,
  heap: 112640,
  network: { mode: 0, keepAp: 0, address: "", mask: "", gateway: "", dns: "", backup: "" },
  ports: [port, { ...port, mode: 2, port: 502, peer: "", active: false, readonly: 1 }],
};
async function test(browser) {
  const page = await browser.newPage({ viewport: { width: 1366, height: 960 } });
  page.setDefaultTimeout(4000);
  const errors = [];
  page.on("pageerror", (e) => {
    console.error(e);
    errors.push(e);
  });
  page.on("dialog", (d) => d.accept());
  const scans = [], webSaves = [];
  let uploads = 0, newVersion = "";
  status.firmware = {version:"1.9.0",project:"rsc3_gateway",slot:"ota_0",maxSize:0x1f0000};
  let saved,
    login = true;
  await page.route("http://gateway.test/**", (route) => {
    const req = route.request(),
      url = new URL(req.url()).pathname;
    switch (url) {
      case "/firmware":
        assert.equal(req.headers()["x-rsc3"], "1");
        assert.equal(req.headers()["content-type"], "application/octet-stream");
        assert.equal(req.postDataBuffer().length, 8192);
        if (++uploads === 1) return route.fulfill({status:400,body:"verify"});
        newVersion = "1.10.0";
        return route.fulfill({body:"REBOOT"});
      case "/":
        if (newVersion) return route.fulfill({headers:{"X-Gateway-Version":newVersion},body:"Login"});
        return route.fulfill({ path: login ? "main/login.html" : "main/index.html" });
      case "/logo.svg":
        return route.fulfill({ path: "main/logo.svg" });
      case "/login":
        login = false;
        return route.fulfill({ body: "OK" });
      case "/status":
        return route.fulfill({ json: status });
      case "/scan":
        return route.fulfill({
          json: [{ hex: Buffer.from("Xưởng").toString("hex"), rssi: -50, channel: 6, supported: true }],
        });
      case "/http-output": {
        const {secret, key, ...options} = req.postDataJSON();
        webSaves.push(options);
        status.httpOutput = {...options, hasKey: !!key, hasSecret: !!secret, code: 202, sent: 3, failed: 1, skipped: 0};
        return route.fulfill({json:status.httpOutput});
      }
      case "/modbus": {
        const scan = req.postDataJSON();
        assert.deepEqual(Object.keys(scan).sort(), ["devices","enabled","interval","points","revision","timeout"]);
        assert.equal(scan.revision, status.scanRevision ?? 0);
        scans.push(scan);
        const points = scan.points.map(p => typeof p === "string" ?
          Object.fromEntries(["key","owner","fc","offset","type","order","scale","bias","size"]
            .map((k,i) => [k,JSON.parse(p)[i]])) : p);
        status.plc = {...status.plc, ...scan, points};
        status.scanRevision = scan.revision + 1;
        status.reading = {requests: 0, message: {cycle: 0, data: {}}};
        return route.fulfill({body:"APPLIED"});
      }
      case "/save":
        saved = req.postDataJSON();
        return route.fulfill({ body: "OK" });
      default:
        return route.abort();
    }
  });
  const go = (k) => page.click("nav [data-go=" + k + "]");
  const shot = async (name) => {
    if (process.env.SCREEN_DIR)
      await page.screenshot({ path: path.join(process.env.SCREEN_DIR, name + ".png"), fullPage: true });
  };
  const visible = async (id) => assert(await page.isVisible("#" + id), id);
  await page.goto("http://gateway.test/");
  await page.fill("#username", "admin");
  await page.fill("#password", "test");
  await page.click("#submit");
  await page.waitForSelector('#host:text("RSC3-BA58CE")');
  const emptyPlc = await page.evaluate(() => defaults);
  status.plc = emptyPlc;
  // Feed a minute of deterministic counters without waiting a minute in CI.
  await page.evaluate(() => {
    const d = structuredClone(current);
    for (let t = 0; t <= 20; t++) {
      previousTime = performance.now() - 3000;
      for (const series of samples) for (const point of series) point.now -= 3000;
      const next = structuredClone(d);
      next.ports[0].rx += t * 810 + (t % 3) * 280;
      next.ports[0].tx += t * 430 + (t % 4) * 90;
      next.ports[1].rx += t * 520 + (t % 5) * 100;
      next.ports[1].tx += t * 180 + (t % 3) * 70;
      render(next);
    }
  });
  assert.match(await page.innerText("#rate0"), /B\/s/);
  assert((await page.getAttribute("#linerx0", "points")).split(" ").length >= 19);
  assert.equal(await page.innerText("#cpuLoad"), "12,4%");
  assert.equal(await page.innerText("#cpuMHz"), "160 MHz");
  assert.equal(await page.innerText("#heap"), "110 KiB");
  await page.evaluate(() => render({ ...current, cpuLoad: null }));
  assert(await page.isHidden("#cpuBar"));
  await page.evaluate(() => render({ ...current, cpuLoad: 0 }));
  assert.equal(await page.innerText("#cpuLoad"), "0,0%");
  await page.evaluate(() => render({ ...current, cpuLoad: 12.4 }));
  await shot("dashboard");
  assert(!(await page.isVisible("#bar")));
  for (const width of [320, 390, 768, 1024, 1366]) {
    await page.setViewportSize({ width, height: 860 });
    for (const tab of ["overview", "plc", "outputs", "serial", "wifi", "profiles", "firmware"]) {
      await go(tab);
      assert(
        await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth),
        width + " " + tab,
      );
      if (width === 390 && tab === "overview") await shot("mobile");
    }
  }
  await go("outputs");
  await page.selectOption("#httpPush", "1");
  await page.fill("#httpUrl", "ftp://bad/path");
  await page.click("#save");
  assert.equal(webSaves.length, 0);
  await page.click("#notice");
  await page.fill("#httpUrl", "https://example.com/hook");
  await page.selectOption("#httpMethod", "2");
  await page.selectOption("#httpAuth", "1");
  await page.fill("#httpSecret", "test-token");
  await page.fill("#httpPeriod", "5000");
  await page.click("#newApiKey");
  assert.equal((await page.inputValue("#apiKey")).length, 48);
  await page.click("#save");
  await page.waitForSelector("#bar",{state:"hidden"});
  assert.equal(webSaves.length, 1);
  assert.equal(webSaves[0].method, 2);
  assert.equal(webSaves[0].period, 5000);
  assert.equal(await page.inputValue("#httpSecret"), "");
  assert.equal(await page.inputValue("#apiKey"), "");
  assert.equal(await page.innerText("#httpState"), "Dừng quét");
  assert.match(await page.innerText("#httpMetrics"), /3 đã gửi/);
  assert.match(await page.innerText("#apiExample"), /GET http:\/\/gateway.test\/api\/data/);
  await page.click("#notice");
  await shot("http-output");
  await page.fill("#httpUrl", "https://example.org/new");
  await page.click("#save");
  assert.equal(webSaves.length, 1);
  await page.click("#notice");
  await page.click("#undo");
  assert.equal(await page.inputValue("#httpUrl"), "https://example.com/hook");
  await go("plc");
  await page.click("#newDevice");
  await page.selectOption("#source", "1");
  await page.fill("#plcHost", "192.168.1.30");
  await page.click("#add");
  await page.fill('[data-k="key"]', "temperature");
  await page.selectOption('[data-k="type"]', "4");
  await page.selectOption('[data-k="order"]', "2");
  await page.fill('[data-k="offset"]', "65535");
  await page.click("#save");
  assert(!saved);
  assert.match(await page.innerText("#notice"), /Dòng 1/);
  await page.click("#notice");
  await page.fill('[data-k="offset"]', "20");
  await page.click("#add");
  assert.equal(await page.locator('[data-k="offset"]').nth(1).inputValue(), "22");
  await page.locator('[data-k="key"]').nth(1).fill("pressure");
  await page.click("#add");
  await page.locator('[data-k="key"]').last().fill("product");
  await page.locator('[data-k="type"]').last().selectOption("14");
  await page.locator('[data-k="size"]').last().fill("32");
  assert.equal(await page.locator('[data-k="size"]').last().getAttribute("aria-label"), "Byte / bit");
  await shot("plc");
  await page.locator("#points button").last().click();
  await go("outputs");
  await page.selectOption("#format", "2");
  await page.selectOption("#mqtt", "1");
  await page.fill("#broker", "192.168.1.25");
  await page.selectOption("#opc", "1");
  await page.selectOption("#socketio", "1");
  await page.fill("#socket_url", "http://192.168.1.20:3000");
  await page.fill("#token", "example-test-token");
  assert.deepEqual(JSON.parse(await page.innerText("#preview")), { "PLC1.temperature": null, "PLC1.pressure": null });
  await shot("outputs");
  await go("serial");
  await page.selectOption("#bits0", "7");
  await page.selectOption("#mode0", "2");
  assert.equal(await page.inputValue("#bits0"), "8");
  await page.fill("#last0", "10");
  await page.fill("#first0", "12");
  await page.click("#save");
  assert(!saved);
  assert.match(await page.innerText("#notice"), /Unit ID/);
  await page.click("#notice");
  await page.fill("#first0", "1");
  await page.selectOption("#readonly0", "1");
  await go("profiles");
  const [file] = await Promise.all([page.waitForEvent("download"), page.click("#download")]);
  const backup = fs.readFileSync(await file.path(), "utf8");
  assert.deepEqual(Object.keys(JSON.parse(backup)), ["schema", "ports"]);
  await page.click("#reset");
  assert.equal(await page.inputValue("#mode0"), "0");
  await go("profiles");
  await page.setInputFiles("#file", {
    name: "test.json",
    mimeType: "application/json",
    buffer: Buffer.from(backup),
  });
  await page.waitForSelector("#last0");
  assert.equal(await page.inputValue("#last0"), "10");
  await page.click("#notice");
  await go("wifi");
  await page.click("#scan");
  await page.selectOption("#results", "Xưởng");
  assert.equal(await page.inputValue("#ssid"), "Xưởng");
  await page.fill("#password", "dummy-wifi");
  await page.selectOption("#networkMode", "1");
  await page.fill("#address", "192.168.4.42");
  await page.click("#save");
  assert(!saved);
  assert.match(await page.innerText("#notice"), /192.168.4.0/);
  await page.click("#notice");
  await page.fill("#address", "192.168.1.88");
  await page.fill("#gateway", "192.168.2.1");
  await page.click("#save");
  assert(!saved);
  assert.match(await page.innerText("#notice"), /Gateway/);
  await page.click("#notice");
  await page.fill("#gateway", "192.168.1.1");
  await page.fill("#dns", "192.168.1.1");
  await shot("network");
  await page.click("#save");
  await page.waitForSelector('#notice:text("Đã lưu")');
  assert.equal(saved.plc.points[0].type, 4);
  assert.equal(saved.plc.points[0].order, 2);
  assert.equal(saved.plc.format, 2);
  assert.equal(saved.plc.opc, 1);
  assert.equal(saved.plc.socketio, 1);
  assert.equal(saved.plc.mqtt, 1);
  assert.equal(saved.network.address, "192.168.1.88");
  assert.equal(saved.ports[0].readonly, 1);
  status.plc = emptyPlc;
  await page.reload();
  await go("wifi");
  await page.selectOption("#networkMode", "2");
  await visible("direct");
  await page.click("#save");
  await page.waitForSelector('#notice:text("Đã lưu")');
  assert.equal(saved.network.mode, 2);
  assert.equal(saved.ssid, status.ssid);
  await page.reload();
  await go("plc");
  await page.click("#newDevice");
  await page.selectOption("#source", "1");
  await page.fill("#plcHost", "192.168.1.30");
  await page.click("#add");
  await page.selectOption('[data-k="type"]', "15");
  await page.fill('[data-k="size"]', "17");
  await page.click("#save");
  assert.match(await page.innerText("#notice"), /UTF-16/);
  await page.click("#notice");
  await page.fill('[data-k="size"]', "32");
  await page.click(".bulk summary");
  await page.fill("#amount", "127");
  await page.click("#generate");
  assert.equal(await page.locator("#points tbody tr").count(), 128);
  assert.equal(await page.locator('[data-k="offset"]').last().inputValue(), "2032");
  assert(await page.isDisabled("#add"));
  assert.match(await page.innerText("#count"), /2048/);
  const [csv] = await Promise.all([page.waitForEvent("download"), page.click("#exportPoints")]);
  const buffer = fs.readFileSync(await csv.path());
  assert.match(buffer.toString(), /tag128,3,2032,String UTF-16,0,1,0,32/);
  await page.locator("#points button").last().click();
  await page.setInputFiles("#csvFile", { name: "registers.csv", mimeType: "text/csv", buffer });
  await page.waitForSelector("#points tbody tr:nth-child(128)");
  await page.click("#notice");
  await page.click("#save");
  await page.waitForFunction(() => current.plc?.points.length === 128 && !saving);
  assert.equal(scans.at(-1).points.length, 128);
  assert.deepEqual(JSON.parse(scans.at(-1).points[127]), ["tag128", 0, 3, 2032, 15, 0, 1, 0, 32]);
  status.plc = emptyPlc;
  console.log("128 points / 2048 registers: bulk entry, UTF-16 validation, compact save passed");
  await page.reload();
  await go("plc");
  for (const [name, source, unit] of [["pump",1,1],["meter",3,1],["meter2",3,2],["scale",2,1]]) {
    await page.click("#newDevice");
    await page.fill("#deviceName", name);
    await page.selectOption("#source", String(source));
    await page.fill("#unit", String(unit));
    if (source === 1) await page.fill("#plcHost", "192.168.1.22");
    else if (await page.isVisible("#assignBus")) await page.click("#assignBus");
    await page.click("#add");
    await page.fill('[data-k="key"]', "value");
    await page.fill('[data-k="offset"]', String(10 * source + unit));
  }
  await page.selectOption("#deviceList", "0");
  assert.equal(await page.inputValue('[data-k="offset"]'), "11");
  await go("serial");
  for (const i of [0,1]) assert.equal(await page.inputValue("#mode" + i), "3");
  await go("plc");
  await page.selectOption("#deviceList", "2");
  await page.fill("#unit", "1");
  await page.click("#save");
  assert.match(await page.innerText("#notice"), /Trùng Unit ID/);
  await page.click("#notice");
  await page.fill("#unit", "2");
  await page.click("#save");
  await page.waitForSelector('#notice:text("Đã lưu")');
  assert.deepEqual(saved.plc.devices.map(d => d.source), [1,3,3,2]);
  assert.deepEqual(saved.plc.points.map(p => [p.owner,p.offset]), [[0,11],[1,31],[2,32],[3,21]]);
  status.ports = saved.ports.map((p, i) => ({ ...status.ports[i], ...p }));
  status.plc = saved.plc;
  status.plc.points = saved.plc.points.map(({ owner, ...row }) => ({ owner, ...row }));
  status.reading = {requests:4,message:{cycle:2,data:{"meter.value":42,"pump.value":17}}};
  await page.reload();
  await page.waitForSelector("#registerEditor");
  await go("outputs");
  assert.match(await page.innerText("#httpState"), /202/);
  await shot("http-live");
  await go("plc");
  assert.equal(await page.inputValue("#deviceName"), "meter2");
  await page.selectOption("#deviceList", "0");
  assert.equal(await page.innerText(".reading"), "17");
  assert.equal(await page.locator("#plc table").count(), 1);
  await page.selectOption("#deviceList","1");
  assert(await page.isHidden("#bar"));
  assert.equal(await page.innerText(".reading"), "42");
  await page.fill('[data-k="offset"]', "35");
  assert.equal(await page.innerText(".quality"), "Chưa lưu");
  assert.equal(await page.innerText(".reading"), "—");
  assert(await page.isVisible("#bar"));
  await page.click("#save");
  await page.waitForSelector('.quality:text("Chờ đọc")');
  assert.equal(await page.inputValue("#deviceName"), "meter");
  status.reading = {requests:4,message:{cycle:3,data:{"meter.value":0}}};
  await page.waitForSelector('.quality:text("Tốt")');
  assert.equal(await page.innerText(".reading"), "0");
  assert(await page.isHidden("#bar"));
  const count = scans.length;
  await page.fill("#interval", "500");
  await page.fill("#timeout", "750");
  await page.waitForTimeout(1300);
  assert.equal(scans.length, count);
  assert.equal(status.plc.interval, 2000);
  await page.click("#save");
  await page.waitForSelector("#bar", { state: "hidden" });
  assert.equal(scans.length, count + 1);
  assert.equal(status.plc.interval, 500);
  assert.equal(status.plc.timeout, 750);
  assert.match(await page.innerText("#scanState"), /500 ms.*750 ms/);
  status.reading = {requests:4,message:{cycle:4,data:{"meter.value":0}}};
  await page.waitForSelector('.quality:text("Tốt")');
  await page.selectOption("#deviceList", "2");
  assert.equal(await page.innerText(".quality"), "Lỗi đọc");
  await page.selectOption("#deviceList", "1");
  for (const width of [320, 390, 768, 1366]) {
    await page.setViewportSize({ width, height: 860 });
    assert(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), "devices " + width);
    assert(await page.locator(".reading").isVisible());
    if (width === 1366) assert(await page.locator("#points").evaluate(t => t.offsetWidth <= t.parentElement.clientWidth));
    if (width === 320) {
      await page.locator(".reading").scrollIntoViewIfNeeded();
      await shot("small-plc");
    }
  }
  await page.evaluate(() => render({ ...current, reading: { requests: 4, message: {cycle: 4, data: {"meter.value": "X".repeat(250)}} } }));
  assert(await page.locator("#points").evaluate(t => t.scrollWidth <= t.clientWidth + 1));
  await page.evaluate(() => poll());
  await shot("devices");
  await go("wifi");
  await page.fill("#ssid", "draft-only");
  await go("plc");
  const previous = scans.length;
  await page.click("#add");
  await page.locator('[data-k="key"]').last().fill("level");
  await page.click("#save");
  await page.waitForFunction(() => current.plc.points.some(p => p.key === "level") && !saving);
  assert.equal(scans.length, previous + 1);
  assert.equal(await page.inputValue("#ssid"), "draft-only");
  assert.equal(await page.inputValue("#deviceName"), "meter");
  await page.click("#undo");
  assert.equal(await page.locator("#points tbody tr").count(), 2);
  await page.click("#removeDevice");
  assert.equal(await page.inputValue("#deviceName"), "meter2");
  assert.equal(await page.inputValue('[data-k="offset"]'), "32");
  await page.click("#save");
  await page.waitForFunction(() => current.plc.devices.length === 3 && !saving);
  assert.equal(await page.locator("#deviceList option").count(), 3);
  console.log("Mixed devices, duplicate IDs, saved readings, deletion and undo passed");
  await go("firmware");
  assert.match(await page.innerText("#fwBrand"), /1[.]9[.]0/);
  await shot("firmware");
  const bin = Buffer.alloc(8192);
  bin[0] = 0xe9;
  bin.writeUInt16LE(5,12);
  bin[23] = 1;
  bin.writeUInt32LE(0xabcd5432,32);
  bin.write("1.9.0",48);
  bin.write("rsc3_gateway",80);
  const choose = buffer => page.setInputFiles("#fwFile", {name:"app.bin",mimeType:"application/octet-stream",buffer});
  await choose(Buffer.alloc(8192));
  await page.waitForSelector('#fwState:text("ESP32-C3")');
  await choose(bin);
  await page.waitForSelector('#fwState:text("mới hơn")');
  assert.equal(uploads,0);
  bin.write("1.10.0",48);
  await choose(bin);
  await page.waitForSelector('#fwState:text("thất bại")');
  assert.equal(uploads,1);
  await page.locator("#fwDrop").evaluate((el,bytes) => {
    const dataTransfer = new DataTransfer();
    dataTransfer.items.add(new File([new Uint8Array(bytes)],"release.bin"));
    el.dispatchEvent(new DragEvent("drop",{bubbles:true,cancelable:true,dataTransfer}));
  },Array.from(bin));
  await page.waitForSelector("#fwReturn",{timeout:8500});
  assert.equal(uploads,2);
  assert.equal(await page.innerText("#fwPercent"),"100%");
  assert.match(await page.innerText("#fwCurrent"),/1[.]10[.]0/);
  console.log("OTA rejected invalid, same and corrupted files; drag/drop and boot confirmation passed");
  assert.deepEqual(errors, []);
  console.log("Chrome UI passed: login, 5 widths, profiles, Modbus, scan, static IPv4 and direct AP");
}
(async () => {
  const browser = await chromium.launch({ channel: "chrome" });
  try {
    await test(browser);
  } finally {
    await browser.close();
  }
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
