"""Extract firmware definitions for host tests without target placement attributes."""
from pathlib import Path
import re


def method(source, signature):
    """Return a top-level definition, allowing FLASHMEM/FASTRUN before its signature."""
    pattern = r'^(?:(?:FLASHMEM|FASTRUN)[ \t]+)?(' + re.escape(signature) + r'[ \t]*(?://[^\n]*)?\n\{.*?^\})'
    match = re.search(pattern, source, re.M | re.S)
    if match is None:
        raise ValueError(f'Production definition not found: {signature}')
    return match.group(1) + '\n'


def text_frame():
    """Compile the firmware's text frame against the fixture's cursor and drawing calls."""
    folder = Path(__file__).resolve().parents[2] / 'lib/DisplayPrimitives'
    header = (folder / 'DisplayPrimitives.h').read_text(encoding='utf-8')
    source = (folder / 'DisplayPrimitives.cpp').read_text(encoding='utf-8')
    declaration = re.search(r'^class TextFrame\n\{.*?^};', header, re.M | re.S).group(0)
    implementation = source[source.index('void TextFrame::Draw'):source.index('void Show_popup_text(')]
    return declaration + '\n' + implementation
