"""Translate UTF-8 paragraphs using the bundled Argos 1.9 CPU models."""
import re
import sys
from pathlib import Path

import ctranslate2
import sentencepiece


def main(direction):
    if direction not in {"en_zh", "zh_en"}:
        raise ValueError("Unsupported translation direction")
    package = Path(__file__).parent / f"translate-{direction}-1_9"
    tokenizer = sentencepiece.SentencePieceProcessor(model_file=str(package / "sentencepiece.model"))
    engine = ctranslate2.Translator(str(package / "model"), device="cpu",
                                    inter_threads=1, intra_threads=1)
    for paragraph in sys.stdin.buffer.read().decode("utf-8").splitlines():
        tokens = tokenizer.encode(paragraph, out_type=str)
        groups = [tokens] if len(tokens) <= 240 else []
        if not groups:
            for sentence in re.split(r"(?<=[。！？])|(?<=[.!?])\s+", paragraph):
                pieces = tokenizer.encode(sentence, out_type=str)
                groups.extend(pieces[i:i + 240] for i in range(0, len(pieces), 240))
        results = engine.translate_batch(groups, beam_size=4, max_decoding_length=512) if tokens else []
        separator = "" if direction == "en_zh" else " "
        output = separator.join(tokenizer.decode(item.hypotheses[0]).replace("▁", " ").strip()
                                for item in results)
        sys.stdout.buffer.write((output + "\n").encode("utf-8"))


if __name__ == "__main__":
    main(sys.argv[1])
