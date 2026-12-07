"""Offline PP-OCRv6 Small worker. Input is a BMP on stdin, output is UTF-8."""

import math
from pathlib import Path
import re
from statistics import median
import sys
from unicodedata import east_asian_width


# Limit repairs to a single line and to small gaps. Larger gaps can separate
# independent columns, even when their contents resemble an address.
INLINE_GAP = r"[ \t]?"
DOMAIN_DOT = r"(?:\.(?![ \t])|[ \t]\.[ \t]?)"
DOMAIN_LABEL = r"[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?"
DOMAIN = rf"{DOMAIN_LABEL}(?:{DOMAIN_DOT}{DOMAIN_LABEL})*{DOMAIN_DOT}[a-z]{{2,63}}\b"
URL = (
    rf"(?<![\w@.])(?:https?{INLINE_GAP}:{INLINE_GAP}/{INLINE_GAP}/{INLINE_GAP}|"
    rf"(?=www{INLINE_GAP}\.|t{INLINE_GAP}\.{INLINE_GAP}me\b))"
    rf"{DOMAIN}(?:{INLINE_GAP}/[^\s<>\"'，。；！？]*)?"
)
EMAIL = (
    rf"(?<![\w.+@%-])[a-z0-9_+%-]+(?:{INLINE_GAP}\.{INLINE_GAP}[a-z0-9_+%-]+)*"
    rf"(?:@{INLINE_GAP}|{INLINE_GAP}@){DOMAIN}"
)
HANDLE = rf"(?<![\w@.+%-])@{INLINE_GAP}[a-z][a-z0-9_]{{4,31}}(?![\w@]|\.[a-z])"
PHONE = (
    r"(?<![a-z0-9_.+/-])(?P<label>(?:手机号|手机|电话|(?:phone|mobile|tel)\b)[ \t]*[:：]?[ \t]*)?"
    r"(?P<number>\+?[ \t]?(?:[0-9]+|\([0-9]{2,4}\)[ -]?[0-9]+)"
    r"(?:[ -][0-9]+|[ -]?\([0-9]{2,4}\)[ -]?[0-9]+)*"
    r")(?![a-z0-9_+-]|\.[0-9])"
)
ENTITIES = re.compile(rf"(?P<address>(?a:{URL}|{EMAIL}|{HANDLE}))|{PHONE}", re.IGNORECASE)
HAN = r"[\u3400-\u9fff\uf900-\ufaff\U00020000-\U000323af]"
CJK_OPEN = "[（［｛《〈「『【〔〖〘〚“‘]"
CJK_CLOSE = "[，。！？、；：）］｝》〉」』】〕〗〙〛”’…]"
CJK_SPACING = re.compile(
    rf"(?<={HAN}) (?={HAN}|[,.;:!?])|(?<=[,.;:!?]) (?={HAN})|"
    rf"(?<=[^\s]) (?={CJK_CLOSE})|(?<={CJK_OPEN}) (?=[^\s])|"
    rf"(?<={CJK_CLOSE}) (?={HAN}|{CJK_OPEN})|(?<={HAN}) (?={CJK_OPEN})"
)


def normalize_entities(text):
    def repair(match):
        if match["address"]:
            return re.sub(r"[ \t]", "", match[0])
        number = match["number"].lstrip()
        digits = re.sub(r"[^0-9]", "", number)
        chinese_mobile = re.fullmatch(r"1[3-9][0-9]{9}", digits)
        if not 7 <= len(digits) <= 15 or not (match["label"] or number.startswith("+") or chinese_mobile):
            return match[0]
        return match[0][:-len(number)] + ("+" if number.startswith("+") else "") + digits

    return ENTITIES.sub(repair, text)


def columns(text):
    return sum(2 if east_asian_width(char) in ("W", "F") else 1 for char in text)


def bounds(points):
    xs, ys = zip(*points)
    return float(min(xs)), float(min(ys)), float(max(xs)), float(max(ys))


def read_lines(output):
    if output.boxes is None:
        return []
    lines = []
    word_lines = output.word_results or ()
    for index, (box, text, score) in enumerate(zip(output.boxes, output.txts, output.scores)):
        rectangle = bounds(box)
        left, _, right, _ = rectangle
        words = []
        if len(word_lines) == len(output.txts):
            for value, _, polygon in word_lines[index]:
                if value and polygon is not None:
                    a, _, b, _ = bounds(polygon)
                    words.append((a, b, value))
        # Use geometry only when the word boxes account for every recognized character.
        if not words or re.sub(r"\s", "", "".join(word[2] for word in words)) != re.sub(r"\s", "", text):
            words = [(left, right, text)]
        lines.append((rectangle, text, float(score), words))
    return lines


def recover_faint_lines(ocr, image, lines, cv2, np):
    gray = cv2.cvtColor(image, cv2.COLOR_BGR2GRAY)
    corners = gray[[0, -1, 0, -1], [0, 0, -1, -1]]
    background = int(np.median(corners))
    contrast = gray.astype(np.int16) - background
    weak = (abs(contrast) >= 5) & (abs(contrast) <= 35)
    for (left, top, right, bottom), *_ in lines:
        weak[max(0, int(top) - 4):int(bottom) + 5, max(0, int(left) - 4):int(right) + 5] = False
    if np.count_nonzero(weak) < 24:
        return lines
    # Cropping weak horizontal bands prevents the detector from shrinking tiny text
    # along with a mostly empty selection.
    grouped = cv2.dilate(weak.astype(np.uint8), cv2.getStructuringElement(cv2.MORPH_RECT, (15, 3)))
    _, _, stats, _ = cv2.connectedComponentsWithStats(grouped, connectivity=8)
    regions = [(x, y, w, h) for x, y, w, h, area in stats[1:]
               if 6 <= h <= 72 and w >= 18 and area >= 32]
    for x, y, w, h in sorted(regions, key=lambda box: box[2] * box[3], reverse=True)[:8]:
        region = weak[y:y + h, x:x + w]
        ys, xs = np.nonzero(region)
        if len(xs) < 24:
            continue
        right = min(weak.shape[1], x + int(xs.max()) + 6)
        bottom = min(weak.shape[0], y + int(ys.max()) + 6)
        x, y = max(0, x + int(xs.min()) - 5), max(0, y + int(ys.min()) - 5)
        enhanced = np.clip(background + contrast[y:bottom, x:right] * 5, 0, 255).astype(np.uint8)
        crop = cv2.copyMakeBorder(enhanced, 16, 16, 16, 16, cv2.BORDER_CONSTANT, value=background)
        for box, text, score, words in read_lines(ocr(cv2.cvtColor(crop, cv2.COLOR_GRAY2BGR))):
            if score < 0.82 or sum(ch.isalnum() for ch in text) < 2:
                continue
            left, top, right, bottom = (value - 16 + offset
                                        for value, offset in zip(box, (x, y, x, y)))
            if any(left < r and right > l and top < b and bottom > t for (l, t, r, b), *_ in lines):
                continue
            mapped_words = [(x + a - 16, x + b - 16, value) for a, b, value in words]
            lines.append(((left, top, right, bottom), text, score, mapped_words))
    return lines


def text_layout(lines):
    original_breaks = set()
    for _, text, _, words in lines:
        char_positions = [match.start() for match in re.finditer(r"\S", text)]
        offset = 0
        for word in words:
            if 0 < offset < len(char_positions) and char_positions[offset] > char_positions[offset - 1] + 1:
                original_breaks.add(id(word))
            offset += sum(not char.isspace() for char in word[2])
    rows = [(top, bottom, words) for (_, top, _, bottom), _, _, words in lines]
    rows.sort(key=lambda row: (row[0] + row[1]) / 2)
    merged = []
    for top, bottom, words in rows:
        if merged:
            a, b, prior_words = merged[-1]
            overlap = min(b, bottom) - max(a, top)
            separate = not any(x < other_right and right > other_left
                               for x, right, _ in words for other_left, other_right, _ in prior_words)
            if separate and overlap >= 0.6 * min(b - a, bottom - top):
                merged[-1] = min(a, top), max(b, bottom), prior_words + words
                continue
        merged.append((top, bottom, words))
    if not merged:
        return ""
    words = [word for _, _, row in merged for word in row]
    origin = min(word[0] for word in words)
    cell = max(2.0, median((right - left) / max(1, columns(value)) for left, right, value in words))
    result = []
    previous_row = None
    for top, bottom, row in merged:
        if previous_row:
            a, b = previous_row
            pitch = max(3.0, 1.45 * max(b - a, bottom - top))
            result.append("\n" * max(1, min(24, round((top + bottom - a - b) / (2 * pitch)))))
        previous_row = top, bottom
        previous_word = None
        column = 0
        for word in sorted(row, key=lambda word: word[0]):
            left, right, value = word
            target = round((left - origin) / cell)
            spaces = target
            if previous_word:
                prior_right, prior_value = previous_word
                gap = left - prior_right
                if gap >= 1.5 * cell:
                    spaces = max(target - column, round(gap / cell))
                else:
                    is_latin_gap = (columns(prior_value[-1]) == columns(value[0]) == 1
                                    and (prior_value[-1].isalnum() or prior_value[-1] in ",.;:!?)]")
                                    and value[0].isalnum())
                    before, after = prior_value[-1], value[0]
                    mixed_ascii = (
                        before.isascii() and after.isascii()
                        and ((before.isalpha() and after.isdigit())
                             or (before.isdigit() and after.isalpha()))
                    )
                    single_fragments = len(prior_value) == len(value) == 1
                    geometric_gap = mixed_ascii or single_fragments
                    spaces = int(gap >= (0.35 if geometric_gap else 0.8) * cell
                                 or (is_latin_gap and not geometric_gap)
                                 or (id(word) in original_breaks and gap >= 0.2 * cell))
            spaces = max(0, min(512, spaces))
            result.extend((" " * spaces, value))
            column += spaces + columns(value)
            previous_word = right, value
    return normalize_entities(CJK_SPACING.sub("", "".join(result)))


def article_text(lines):
    lines = [(box, text) for box, text, _, _ in lines]

    def reading_order(block, depth=0):
        block.sort(key=lambda line: line[0][1])
        if len(block) < 2 or depth >= 12:
            return block
        bottom = block[0][0][3]
        for index, ((_, t, _, b), _) in enumerate(block[1:], 1):
            if t - bottom > 1.25 * (b - t):
                return reading_order(block[:index], depth + 1) + reading_order(block[index:], depth + 1)
            bottom = max(bottom, b)
        by_left = sorted(block, key=lambda line: line[0][0])
        right = by_left[0][0][2]
        for index, ((x, t, r, b), _) in enumerate(by_left[1:], 1):
            if x - right > max(20.0, 1.5 * (b - t)):
                return reading_order(by_left[:index], depth + 1) + reading_order(by_left[index:], depth + 1)
            right = max(right, r)
        return block

    result = []
    previous = None
    for (left, top, right, bottom), text in reading_order(lines):
        if previous:
            a, b, c, d = previous
            height = bottom - top
            paragraph = (top - d > 0.85 * min(height, d - b) or top + height * 0.5 < b
                         or left >= c or right <= a or left - a > 1.5 * height
                         or re.match(r"^(?:[•●]|- |\d{1,3}[)、]|\d{1,3}\. )", text))
            result.append("\n\n" if paragraph else "\n")
        result.append(text)
        previous = left, top, right, bottom
    return "".join(result)


def main():
    if len(sys.argv) != 2 or sys.argv[1] not in ("extract", "article"):
        return 1
    runtime = Path(__file__).resolve().parent / "pp-ocrv6" / "runtime"
    model_dir = runtime / "rapidocr" / "models"
    sys.path.insert(0, str(runtime))
    import cv2
    import numpy as np
    from rapidocr import RapidOCR
    from rapidocr.utils.download_file import DownloadFile

    def reject_download(*args, **kwargs):
        raise RuntimeError("OCR models must already be installed locally")

    DownloadFile.run = staticmethod(reject_download)
    cv2.setNumThreads(1)
    data = sys.stdin.buffer.read(256 * 1024 * 1024 + 55)
    image = cv2.imdecode(np.frombuffer(data, dtype=np.uint8), cv2.IMREAD_COLOR)
    if image is None:
        return 1
    extract = sys.argv[1] == "extract"
    ocr = RapidOCR(params={
        "Det.model_path": str(model_dir / "PP-OCRv6_det_small.onnx"),
        "Rec.model_path": str(model_dir / "PP-OCRv6_rec_small.onnx"),
        "Global.use_cls": False,
        "Global.return_word_box": extract,
        "Global.text_score": 0.68,
        "Global.max_side_len": 3000,
        "Global.log_level": "error",
        "EngineConfig.onnxruntime.intra_op_num_threads": 2,
        "EngineConfig.onnxruntime.inter_op_num_threads": 1,
    })
    h, w = image.shape[:2]
    if h < 48 and w <= 1400:
        scale = min(3, math.ceil(48 / h))
        if scale > 1:
            image = cv2.resize(image, None, fx=scale, fy=scale, interpolation=cv2.INTER_CUBIC)
    corners = image[[0, -1, 0, -1], [0, 0, -1, -1]]
    background = tuple(int(value) for value in np.median(corners, axis=0))
    padded = cv2.copyMakeBorder(image, 16, 16, 16, 16, cv2.BORDER_CONSTANT, value=background)
    lines = recover_faint_lines(ocr, padded, read_lines(ocr(padded)), cv2, np)
    text = text_layout(lines) if extract else article_text(lines)
    sys.stdout.buffer.write(text.encode("utf-8"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
