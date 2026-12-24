let ioDirty = false, ioBusy = false, ioRevision = 0;
const ioNav = document.querySelector('nav [data-go="io"]');
ioNav.hidden = true;
function boardView(hw, cpu) {
  if (!hw) return;
  document.title = "DBI.Gateway · " + hw.name;
  $("boardName").textContent = hw.name;
  $("fwBoard").textContent = hw.name + " · " + cpu;
  $("keyHelp").parentElement.hidden = hw.key < 0;
  const available = names.filter((_,i) => hw.serial[i]);
  $("portTitle").textContent = "Cổng nối tiếp · " + available.join(" / ");
  $("cards").parentElement.hidden = !available.length;
  for (const k of ["serial","profiles"])
    document.querySelector('nav [data-go="' + k + '"]').hidden = !available.length;
  hw.serial.forEach((h,i) => {
    $("link"+i).closest("article").hidden = $("copy"+i).closest("article").hidden = !h;
    $("copy"+i).hidden = available.length < 2;
    if (h) $("pins"+i).textContent = "UART"+h.uart+" · TX"+h.tx+" / RX"+h.rx+(h.de>=0 ? " / DE"+h.de : "");
  });
  for (const option of $("source").options) {
    const bus = busIndex(+option.value);
    option.disabled = option.hidden = bus>=0 && !hw.serial[bus];
  }
  $("ethernet").hidden = !hw.ethernet;
  if (hw.ethernet) {
    tabs.wifi = "Mạng LAN / Wi-Fi";
    document.querySelector('nav [data-go="wifi"] span').textContent = tabs.wifi;
  }
  ioNav.hidden = !hw.channels.length;
  if (hw.channels.length) {
    const count = hw.channels.filter(c => !c.output).length;
    setNavCount("io", count + " / " + (hw.channels.length-count));
    buildIO(hw);
  }
}
function buildIO(hw) {
  ioDirty = false;
  ioRevision = hw.revision;
  $("ioGroups").replaceChildren();
  for (const output of [false,true]) {
    const group = document.createElement("article");
    group.innerHTML = '<div class="row p-head"><h2></h2></div><div class="p-body"></div>';
    let number = 0;
    hw.channels.forEach((c,i) => {
      if (c.output !== output) return;
      const code = (output ? "DO" : "DI") + (++number);
      const row = document.createElement("div");
      row.className = "io-line";
      row.innerHTML = '<div><b></b><small></small><span class="pill"></span></div>' +
        '<label>Tên kênh<input maxlength="24" spellcheck="false"></label>' +
        '<label>Sử dụng<select><option value="0">Tắt</option><option value="1">Bật</option></select></label>' +
        (output ? '<button type="button"></button>' :
        '<label>Tín hiệu<select><option value="0">Gốc</option><option value="1">Đảo</option></select></label>');
      row.id = "ioRow"+i;
      row.querySelector("b").textContent = code;
      row.querySelector("small").textContent = "GPIO " + c.pin + (c.low ? " · LOW" : " · HIGH");
      row.querySelector("input").value = c.name;
      const selects = row.querySelectorAll("select");
      selects[0].value = +c.enabled;
      if (!output) selects[1].value = +c.invert;
      else row.querySelector("button").onclick = () => {
        const ch = current.hardware.channels[i];
        if (ch.state || confirm("Bật " + ch.name + " trên GPIO " + ch.pin + "?"))
          sendIO({index:i, state:!ch.state});
      };
      group.lastElementChild.append(row);
    });
    group.querySelector("h2").textContent = (output ? "Ngõ ra" : "Ngõ vào") + " · " + number;
    if (number) $("ioGroups").append(group);
  }
  refreshIO(hw);
}
function refreshIO(hw) {
  if (!ioDirty && !ioBusy && hw.revision !== ioRevision) return buildIO(hw);
  $("ioSave").disabled = $("ioUndo").disabled = ioBusy || !ioDirty;
  hw.channels.forEach((c,i) => {
    const row = $("ioRow"+i), badge = row.querySelector(".pill");
    badge.textContent = !c.enabled ? "Đã khóa" : c.state ? "ON" : "OFF";
    badge.className = "pill" + (c.state ? " ok" : "");
    if (c.output) {
      const b = row.querySelector("button");
      b.disabled = (ioDirty && !c.state) || ioBusy || !c.enabled || !online;
      b.textContent = c.state ? "Tắt" : "Bật";
    }
  });
}
$("ioGroups").oninput = () => { ioDirty = true; refreshIO(current.hardware); };
$("ioUndo").onclick = () => buildIO(current.hardware);
$("ioSave").onclick = () => {
  const channels = current.hardware.channels.map((c,i) => {
    const row = $("ioRow"+i), selects = row.querySelectorAll("select");
    return {name:row.querySelector("input").value.trim(), enabled:selects[0].value==="1",
            invert:!c.output && selects[1].value==="1"};
  });
  if (channels.some(c => !/^[A-Za-z0-9_.-]{1,24}$/.test(c.name)) ||
      new Set(channels.map(c => c.name)).size !== channels.length)
    return say("Tên kênh phải khác nhau, tối đa 24 ký tự gồm chữ không dấu, số, dấu chấm, gạch dưới hoặc gạch ngang.");
  sendIO({channels});
};
async function sendIO(change) {
  if (ioBusy || !online || saving) return;
  ioBusy = true;
  $("ioGroups").inert = true;
  refreshIO(current.hardware);
  ++pollId;
  clearTimeout(nextPoll);
  try {
    const response = await post("/io", {revision:ioRevision, ...change}, AbortSignal.timeout?.(7000));
    if (!response.ok) throw Error();
    current.hardware = (await response.json()).hardware;
    if (!change.channels && ioDirty) ioRevision = current.hardware.revision;
    else buildIO(current.hardware);
    if (change.channels) say("Đã lưu cấu hình I/O.");
  } catch {
    say("Chưa xác nhận được thay đổi. Kiểm tra trạng thái mới nhất và bấm Hoàn tác nếu cấu hình đã đổi.");
  } finally {
    ioBusy = false;
    $("ioGroups").inert = false;
    refreshIO(current.hardware);
    schedule();
  }
}
