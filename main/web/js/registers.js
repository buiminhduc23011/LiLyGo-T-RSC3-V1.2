const pointFields = ["key", "fc", "offset", "type", "order", "scale", "bias", "size"];
const typeNames = [
  "UInt16",
  "Int16",
  "UInt32",
  "Int32",
  "Float32",
  "Float64",
  "UInt64",
  "Int64",
  "Bit",
  "UInt8",
  "Int8",
  "BCD16",
  "BCD32",
  "String ASCII",
  "String UTF-8",
  "String UTF-16",
  "S7 STRING",
  "HEX",
];
const header = pointFields.join(",");
$("exportPoints").onclick = () => {
  const points = readRows();
  if (points.some((p) => !/^[A-Za-z0-9_.-]+$/.test(p.key) || Object.values(p).includes(null)))
    return say("Kiểm tra tên trường và các ô trống trước khi xuất.");
  const lines = points.map((p) =>
    pointFields.map((k) => (k === "type" ? typeNames[p.type] : p[k])).join(","),
  );
  const a = document.createElement("a");
  a.href = URL.createObjectURL(
    new Blob([[header, ...lines].join("\r\n")], { type: "text/csv;charset=utf-8" }),
  );
  a.download = "DBI-registers.csv";
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 2000);
};
$("importPoints").onclick = () => $("csvFile").click();
$("csvFile").onchange = async (e) => {
  const file = e.target.files[0];
  if (!file) return;
  e.target.value = "";
  try {
    if (file.size > 32768) throw Error("Tệp vượt 32 KB.");
    const [head, ...rows] = (await file.text()).trim().split(/\r?\n/);
    if (head !== header || !rows.length || rows.length > maxPoints)
      throw Error("Dùng mẫu Xuất CSV, từ 1 đến 128 dòng.");
    const seen = new Set();
    const points = rows.map((line, i) => {
      const cells = line.split(",").map((s) => s.trim());
      const fail = () => {
        throw Error("Kiểm tra dòng CSV " + (i + 2) + ".");
      };
      if (cells.length !== pointFields.length || cells.some((v) => !v)) fail();
      const p = Object.fromEntries(
        pointFields.map((k, j) => [
          k,
          k === "key" ? cells[j] : k === "type" ? typeNames.indexOf(cells[j]) : Number(cells[j]),
        ]),
      );
      const range = (v, min, max) => Number.isInteger(v) && v >= min && v <= max;
      if (
        !/^[A-Za-z0-9_.-]{1,24}$/.test(p.key) ||
        seen.has(p.key) ||
        p.type < 0 ||
        !range(p.fc, 1, 4) ||
        !addressOK(+$("source").value, p) ||
        !range(p.order, 0, p.type >= 13 || words(p) === 1 ? 1 : 3) ||
        (p.fc < 3 && (p.type || p.order)) ||
        ![p.scale, p.bias].every((v) => Number.isFinite(Math.fround(v))) ||
        ((p.type >= 13 || p.type === 6 || p.type === 7) && (p.scale !== 1 || p.bias !== 0)) ||
        !range(
          p.size,
          p.type >= 13 ? 1 : 0,
          p.type === 8 ? 15 : p.type === 16 ? 248 : p.type >= 13 ? 250 : 0,
        ) ||
        (p.type === 15 && p.size % 2)
      )
        fail();
      seen.add(p.key);
      return p;
    });
    if (exceedsCapacity(points)) throw Error("Tổng vượt 128 điểm hoặc 2.048 thanh ghi.");
    if (tbody.rows.length && !confirm("Thay bảng đang chỉnh bằng " + points.length + " dòng từ CSV?"))
      return;
    updateRows(points);
    say("Đã nhập " + points.length + " điểm. Bấm Lưu để áp dụng.");
  } catch (err) {
    say(err.message);
  }
};
const maxPoints = 128,
  maxWords = 2048;
function words(p) {
  if (p.fc < 3) return 1;
  if (p.type >= 13) return Math.ceil(p.size / 2) + (p.type === 16 ? 1 : 0);
  if (p.type >= 5 && p.type <= 7) return 4;
  return [2, 3, 4, 12].includes(p.type) ? 2 : 1;
}
function exceedsCapacity(points) {
  const all = drafts.flatMap((d, i) => (i === selected ? points : d.points));
  return all.length > maxPoints || all.reduce((sum, p) => sum + words(p), 0) > maxWords;
}
function updateRows(points) {
  tbody.replaceChildren();
  points.forEach(addPoint);
  dirty();
}
$("sortPoints").onclick = () =>
  updateRows(readRows().sort((a, b) => a.fc - b.fc || a.offset - b.offset));
$("generate").onclick = () => {
  const points = readRows();
  const last = points.at(-1),
    template = last || { fc: 3, offset: 0, type: 0, order: 0, size: 0, scale: 1, bias: 0 };
  const start =
    $("startAt").value === "" ? (last ? last.offset + words(last) : 0) : +$("startAt").value;
  const step = $("stride").value === "" ? words(template) : +$("stride").value;
  const n = +$("amount").value,
    prefix = $("prefix").value.trim();
  if (
    !/^[A-Za-z0-9_.-]+$/.test(prefix) ||
    ![start, step, n].every(Number.isInteger) ||
    n < 1 ||
    n > maxPoints ||
    step < 1 ||
    start < 0 ||
    start + (n - 1) * step + words(template) > 65536
  )
    return say("Kiểm tra tiền tố, số lượng và dải địa chỉ.");
  if (exceedsCapacity([...points, ...Array.from({ length: n }, () => template)]))
    return say("Dãy vượt 128 điểm hoặc 2.048 thanh ghi.");
  const keys = new Set(points.map((p) => p.key));
  let suffix = 1;
  for (let i = 0; i < n; i++) {
    while (keys.has(prefix + suffix)) suffix++;
    addPoint({ ...template, key: prefix + suffix++, offset: start + i * step });
  }
  const bulk = document.querySelector(".bulk");
  if (bulk) bulk.open = false;
  dirty();
  $("startAt").value = "";
  $("points").parentElement.scrollTop = $("points").offsetHeight;
};
