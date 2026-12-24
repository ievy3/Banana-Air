"""채널 검색에서 한자와 로마자를 자판의 글자로 바꾸는 표(src/core/search_data.inc)를 만든다.

사용: python3 tools/make_search_data.py > src/core/search_data.inc

GB 2312의 1급 한자 3,755자는 병음 순서로 늘어서 있어, 글자마다 처음 나오는 자리만 알면 병음의 첫 글자가 정해진다.
2급 한자와 번체자는 부수 순서라 방송국 이름에 자주 나오는 것만 손으로 적었다.
"""
import sys
import unicodedata

FIRST = {"A": 0xB0A1, "B": 0xB0C5, "C": 0xB2C1, "D": 0xB4EE, "E": 0xB6EA, "F": 0xB7A2, "G": 0xB8C1, "H": 0xB9FE, "J": 0xBBF7, "K": 0xBFA6, "L": 0xC0AC,
         "M": 0xC2E8, "N": 0xC4C3, "O": 0xC5B6, "P": 0xC5BE, "Q": 0xC6DA, "R": 0xC8BB, "S": 0xC8F6, "T": 0xCBFA, "W": 0xCDDA, "X": 0xCEF4, "Y": 0xD1B9, "Z": 0xD4D1}
END = 0xD7FA
EXTRA = {"A": "愛", "B": "亳寶", "C": "處場傳", "D": "獨儋東電動帶島導點調讀", "E": "兒", "F": "鳳發飛風訪婦翡", "G": "莞廣國觀歸宮", "H": "濠華漢話歡環畫會湟", "J": "經劇級濟紀傑郏錦",
         "K": "開", "L": "漯泸麗龍靈蘭藍歷聯綠樓來", "M": "媽門們夢岷", "N": "寧農鳥", "O": "歐甌", "P": "濮鄱邳頻蘋", "Q": "衢親氣慶瓊", "R": "熱", "S": "歲視數書聲實時賽雙薩",
         "T": "體臺聽圖鐵團頭", "W": "無衛灣網聞萬維圍緯", "X": "鮮綫線現鄉戲鑫獻訊學續選興", "Y": "亞邕娛藝陽雲語樂遠園鹽兖郓業", "Z": "圳綜戰資雜專眾鐘轉證製莊"}


def latin(cp):
    """기본 글자로. 글자가 아니면 빈칸, 자판의 글자로 바꿀 수 없으면 ?"""
    c = dict(zip("ØøĐđÐðŁłıĦħŊŋŦŧĸſ", "OODDDDLLIHHNNTTKS")).get(chr(cp)) or unicodedata.normalize("NFD", chr(cp))[0].upper()[0]  # ß의 대문자는 두 글자
    return c if "A" <= c <= "Z" else "?" if unicodedata.category(chr(cp))[0] == "L" else " "


def table(name, a, b):
    return 'constexpr char %s[] = "%s";	// U+%04X부터 U+%04X까지' % (name, "".join(map(latin, range(a, b + 1))).replace("??", '?""?'), a, b)


out = ["// tools/make_search_data.py가 만든 파일. 고칠 때는 그 파일을 고치고 다시 만든다", table("Latin", 0xC0, 0x24F), table("LatinMore", 0x1E00, 0x1EFF), "constexpr struct { char key; const char* han; } pinyin[] = {"]
starts = list(FIRST.values()) + [END]
for key, a, b in zip(FIRST, starts, starts[1:]):
    row = "".join(bytes([c >> 8, c & 255]).decode("gb2312") for c in range(a, b) if 0xA1 <= c & 255 <= 0xFE)
    out.append("\t{'%s', \"%s\"}," % (key, row + EXTRA[key]))
sys.stdout.buffer.write(("\n".join(out + ["};"]) + "\n").encode())
