// 나라 이름표(src/core/countries.inc)를 만든다: node tools/make_countries.mjs <iptv-org의 index.m3u> <Radio Browser의 json/countrycodes> > src/core/countries.inc
// 이름은 Node.js에 든 Unicode CLDR의 짧은 이름이다. 두 파일은 어느 나라의 채널이 있는지 아는 데만 쓰고 주소는 읽지 않는다.
import { readFileSync } from "node:fs";
const listed = new Set([...readFileSync(process.argv[2], "utf8").matchAll(/tvg-id="[^"]*\.([a-z]{2})@/g)].map(m => m[1]));
const radio = new Set(JSON.parse(readFileSync(process.argv[3], "utf8")).filter(c => c.stationcount > 0).map(c => c.name === "GB" ? "uk" : c.name.toLowerCase()));
const names = ["en", "zh-Hans", "ko"].map(l => new Intl.DisplayNames([l], { type: "region", style: "short", fallback: "none" }));
// 좁은 자리에 맞게 줄이거나 흔히 쓰는 말로 바꾼 것
const fix = { kr: [, , "대한민국"], us: ["United States"], uk: ["United Kingdom"], cd: ["DR Congo", "刚果（金）", "콩고민주공화국"], cg: ["Congo", "刚果（布）", "콩고"], mm: ["Myanmar"], ps: ["Palestine", "巴勒斯坦", "팔레스타인"], ba: [, "波黑", "보스니아"] };
const rows = [];
for (let a = 97; a < 123; a++) for (let b = 97; b < 123; b++) {
	const code = String.fromCharCode(a, b), iso = code === "uk" ? "GB" : code.toUpperCase();
	if (["gb", "eu", "ez", "un", "qo", "zz", "xa", "xb"].includes(code)) continue;
	if (code !== "uk" && Intl.getCanonicalLocales("und-" + iso)[0] !== "und-" + iso) continue;	// 없어진 나라의 옛 코드
	const n = names.map((d, i) => fix[code]?.[i] ?? d.of(iso));
	if (n.every(Boolean)) rows.push([code, (listed.has(code) ? 1 : 0) + (radio.has(code) ? 2 : 0), ...n]);
	else if (listed.has(code) || radio.has(code)) console.error("이름이 없는 나라:", code);
}
console.log("// tools/make_countries.mjs가 만든 파일. 코드, 채널이 있는 곳(1 iptv-org의 TV, 2 Radio Browser의 라디오), 영어, 중국어, 한국어 이름(Unicode CLDR)");
for (const [c, l, ...n] of rows) console.log(`COUNTRY("${c}", ${l}, ${n.map(x => JSON.stringify(x)).join(", ")})`);
console.error(rows.length, "나라, TV", rows.filter(r => r[1] & 1).length, "라디오", rows.filter(r => r[1] & 2).length, "표에 없는 라디오 코드", [...radio].filter(c => !rows.some(r => r[0] === c)).join(" "));
