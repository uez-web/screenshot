"""Translate locally with direction-specific SentencePiece and CTranslate2 models."""
import re
import sys
from pathlib import Path

import ctranslate2
import sentencepiece


def paragraphs(text, english, tokenizer):
    for block in re.split(r"\n[ \t]*\n", text):
        merged = ""
        for raw in block.splitlines():
            line = raw.strip()
            if not line:
                continue
            if english and merged.endswith("\u00ad"):
                merged = merged[:-1] + line
                continue
            if english and merged.endswith("-") and line[0].islower():
                # Rejoin a discretionary break only for a known whole word.
                left = re.search(r"([A-Za-z]+)-$", merged)
                right = re.match(r"[a-z]+", line)
                if left and right:
                    word = left[1] + right[0]
                    if tokenizer.piece_to_id("▁" + word.lower()) != tokenizer.unk_id():
                        merged = merged[:-1]
                merged += line
                continue
            space = english or (merged[-1:].isascii() and line[:1].isascii()
                                and merged[-1:].isalnum() and line[:1].isalnum())
            merged += (" " if merged and space else "") + line
        if merged:
            yield merged


END = re.compile(r"""[。！？!?]+[”’"'」』）)]*|\.+[”’"')]*(?=\s|$)""")
ABBREVIATION = re.compile(r"(?:\b(?:Mr|Mrs|Ms|Dr|Prof|Fig|Eq|No|St|vs|e\.g|i\.e)|\b[A-Z]|(?:\b[A-Za-z]\.)+[A-Za-z])\.$", re.I)


def sentences(text):
    start = 0
    for match in END.finditer(text):
        if match[0].startswith(".") and ABBREVIATION.search(text[start:match.end()]):
            continue
        yield text[start:match.end()].strip()
        start = match.end()
    if text[start:].strip():
        yield text[start:].strip()


def chunks(text, tokenizer, limit=240):
    """Prefer clause and word boundaries; split unspaced runs by Unicode character."""
    pending = [text]
    while pending:
        part = pending.pop()
        tokens = tokenizer.encode(part, out_type=str)
        if len(tokens) <= limit:
            if tokens:
                yield tokens
            continue
        middle = len(part) // 2
        lo, hi = max(1, middle // 2), min(len(part)-1, middle + middle//2)
        split = middle
        for pattern in (r"[,;:，；：、]\s*", r"\s+"):
            points = [m.end() for m in re.finditer(pattern, part) if lo <= m.end() <= hi]
            if points:
                split = min(points, key=lambda p: abs(p-middle))
                break
        pending.extend((part[split:].strip(), part[:split].strip()))


def main(direction, ocr_lines=False):
    if direction not in {"en_zh", "zh_en"}:
        raise ValueError("Unsupported translation direction")
    root = Path(__file__).parent
    opus = direction == "zh_en" and (root/"opus-zh-en"/"model.bin").is_file()
    package = root/"opus-zh-en" if opus else root/f"translate-{direction}-1_9"
    source = sentencepiece.SentencePieceProcessor(model_file=str(package/("source.spm" if opus else "sentencepiece.model")))
    target = sentencepiece.SentencePieceProcessor(model_file=str(package/"target.spm")) if opus else source
    engine = ctranslate2.Translator(str(package if opus else package/"model"), device="cpu",
                                    compute_type="int8" if opus else "default", inter_threads=1, intra_threads=1)
    text = sys.stdin.buffer.read().decode("utf-8").replace("\r\n", "\n")
    blocks = paragraphs(text, direction=="en_zh", source) if ocr_lines else text.splitlines()
    for paragraph in blocks:
        groups = [group for sentence in sentences(paragraph) for group in chunks(sentence, source)]
        if opus:
            # This Marian conversion expects the source EOS in the tokenizer output.
            for group in groups:
                group.append("</s>")
        results = engine.translate_batch(groups, beam_size=4, max_decoding_length=512,
                                         max_batch_size=8, max_input_length=0) if groups else []
        parts = []
        for item in results:
            if len(item.hypotheses[0]) >= 512:
                raise ValueError("Translation exceeded decoder output limit")
            decoded = target.decode(item.hypotheses[0]).replace("▁", " ").strip()
            if not decoded:
                raise ValueError("Empty translation")
            parts.append(decoded)
        output = ("" if direction=="en_zh" else " ").join(parts)
        sys.stdout.buffer.write((output+"\n").encode("utf-8"))


if __name__ == "__main__":
    main(sys.argv[1], "--ocr-lines" in sys.argv[2:])
