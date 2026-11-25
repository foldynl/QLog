"""Read and insert localized values in QLog's Linux metadata."""

from collections import Counter
from dataclasses import dataclass, field
from pathlib import Path
import re
import subprocess
import tempfile
from xml.parsers import expat
from xml.sax.saxutils import escape

from catalog import Message, PROTECTED, validate_text_forms
from localize import COMMON_INSTRUCTIONS, JSON_RESPONSE_INSTRUCTION, Memory


DESKTOP = 'res/qlog.desktop'
METAINFO = 'res/io.github.foldynl.QLog.metainfo.xml'
DESKTOP_FIELDS = {
    'Comment': 'Short description shown in the Linux application menu.',
    'Keywords': ('Search terms for finding QLog. Return a semicolon-separated list of local search terms, '
                 r'ending in a semicolon. Escape literal semicolons as \; and backslashes as \\.'),
}
DESKTOP_ESCAPES = {r'\s': ' ', r'\n': '\n', r'\r': '\r', r'\t': '\t', '\\\\': '\\'}
DESKTOP_ENCODING = str.maketrans({text: code for code, text in DESKTOP_ESCAPES.items() if text != ' '})
XML_FIELDS = {
    ('component', 'summary'): 'Short summary shown in Linux software centers.',
    ('component', 'description', 'p'): 'Paragraph in the software center description.',
    ('component', 'description', 'ul', 'li'): 'Feature in the software center description.',
    ('component', 'description', 'ol', 'li'): 'Feature in the software center description.',
    ('component', 'screenshots', 'screenshot', 'caption'): 'Screenshot caption in software centers.',
}
METADATA_NAMES = PROTECTED + ('Linux', 'Windows', 'Qt', 'SQLite', 'CWDaemon', 'HRDLog.net', 'ON4KST')


class MetadataMemory(Memory):
    instructions = (COMMON_INSTRUCTIONS + JSON_RESPONSE_INSTRUCTION
                    + """Write for people browsing a Linux application menu
or software center. Match the field's purpose: a concise desktop Comment or AppStream
summary, natural descriptive paragraphs, clear feature list items and screenshot captions.
Use the existing_metadata examples as references for local phrasing and terminology.
At stage translate, use natural punctuation and sentence structure. Return one plain
text value per field, with literal characters for the writer to escape. For desktop
Keywords follow the field's list and escape syntax.
At stage review, approve the proposal as written or mark a specific problem with
needs_review=true and explain it in reason. Return an empty forms array for each review
decision. Return an empty terms array in both stages.
""")
    format = 'metadata'

    def __init__(self, groups, previous, language, glossary):
        super().__init__([], glossary)
        for path, file_groups in groups.items():
            for key, group in file_groups.items():
                targets = group.localized.get(language, ())
                baseline = previous.get(path, {}).get(key)
                if len(targets) != len(group.messages) or (baseline and baseline.sources != group.sources):
                    continue
                for message, target in zip(group.messages, targets):
                    if target and target.strip() and message.supported:
                        self.add(message, [target], origin='existing_metadata')

    @staticmethod
    def validate_translation(message, forms, language):
        validate_text_forms(message.source, forms, language, 1, METADATA_NAMES)
        if message.context == f'{DESKTOP}: Keywords':
            encode_keywords(forms[0])


@dataclass
class TranslationGroup:
    publication_key: str
    messages: list = field(default_factory=list)
    localized: dict = field(default_factory=dict)
    insertions: dict = field(default_factory=dict)

    @property
    def sources(self):
        return tuple(message.source for message in self.messages)

    def add(self, path, key, text, hint, line, insertion, supported=True):
        context = f'{path}: {key}'
        ident = f'{context}[{len(self.messages) + 1}]'
        self.messages.append(Message(ident, context, text, '', False, hint, '', (), 'unfinished',
                                     supported, ({'filename': '../' + path, 'line': str(line)},), ()))
        self.insertions[ident] = insertion


def decode_desktop_value(value, keyword=False):
    def unescape(match):
        code = match[0]
        if keyword and code == r'\;':
            return ';'
        if code not in DESKTOP_ESCAPES:
            raise ValueError('Invalid Desktop Entry escape: ' + repr(code))
        return DESKTOP_ESCAPES[code]

    return re.sub(r'\\(?:.|$)', unescape, value, flags=re.DOTALL)


def encode_desktop_value(value):
    return re.sub(r'^ +| +$', lambda spaces: r'\s' * len(spaces[0]), value.translate(DESKTOP_ENCODING))


def encode_keywords(value):
    # Match escapes before separators, so even and odd runs of backslashes differ.
    terms, current = [], []
    for token in re.findall(r'\\.|\\|[^\\;]+|;', value, flags=re.DOTALL):
        if token == ';':
            terms.append(''.join(current))
            current.clear()
        else:
            current.append(token)
    if current:
        terms.append(''.join(current))
    keywords = [decode_desktop_value(term.strip(' '), keyword=True) for term in terms]
    if not keywords or any(not term.strip() for term in keywords):
        raise ValueError('Expected a semicolon-separated list of nonempty search terms')
    return ''.join(encode_desktop_value(term).replace(';', r'\;') + ';' for term in keywords)


def read_desktop(raw):
    groups = {}
    section = b''
    offset = 0
    pattern = re.compile(rb'(Comment|Keywords)(?:\[([^\]]+)\])?[ \t]*=[ \t]*(.*)')
    for line_number, line in enumerate(raw.splitlines(keepends=True), 1):
        content = line.rstrip(b'\r\n')
        offset += len(line)
        if content.startswith(b'['):
            section = content
        if section != b'[Desktop Entry]':
            continue
        match = pattern.fullmatch(content.strip(b' \t'))
        if match is None:
            continue
        key = match[1].decode('ascii')
        group = groups.setdefault(key, TranslationGroup(key))
        value = match[3].decode('utf-8')
        if key == 'Comment':
            value = decode_desktop_value(value)
        if match[2]:
            group.localized.setdefault(match[2].decode('ascii'), []).append(value)
        elif group.messages:
            raise ValueError(f'Duplicate Desktop Entry key: {key}')
        else:
            newline = line[len(content):] or b'\n'
            group.add(DESKTOP, key, value, DESKTOP_FIELDS[key], line_number,
                      (offset - len(line) + len(content), newline, key))
    return groups


def read_metainfo(raw):
    parser = expat.ParserCreate()
    stack, groups = [], {}
    current = None
    has_inline_markup = False
    newline = b'\r\n' if b'\r\n' in raw else b'\n'

    def start(tag, attributes):
        nonlocal current, has_inline_markup
        index = 1
        if stack:
            siblings = stack[-1][2]
            siblings[tag] += 1
            index = siblings[tag]
        translatable = (not stack or stack[-1][3]) and attributes.get('translate') != 'no'
        stack.append((tag, index, Counter(), translatable))
        if current is not None:
            has_inline_markup = True
            return
        path = tuple(name for name, _, _, _ in stack)
        if path not in XML_FIELDS or not translatable:
            return
        parents = [f'{name}[{position}]' for name, position, _, _ in stack[:-1]]
        key = '/'.join([*parents, tag])
        publication_key = '/'.join(parents[:2]) if path[1] == 'description' else key
        group = groups.setdefault(key, TranslationGroup(publication_key))
        language = attributes.get('xml:lang', '').replace('-', '_')
        if language == 'zh':
            language = 'zh_CN'
        current = (key, path, group, language, parser.CurrentByteIndex, parser.CurrentLineNumber, [])
        has_inline_markup = False

    def character_data(text):
        if current is not None:
            current[-1].append(text)

    def end(tag):
        nonlocal current
        if current is not None and len(stack) == len(current[1]):
            key, path, group, language, start_offset, line, parts = current
            current = None
            # Read source text with its entities decoded, but keep all original XML bytes.
            text = ' '.join(''.join(parts).split())
            if language:
                group.localized.setdefault(language, []).append(None if has_inline_markup else text)
            else:
                if not text:
                    raise ValueError(f'Empty AppStream element at line {line}')
                close = parser.CurrentByteIndex
                offset = raw.index(b'>', close) + 1
                indentation = raw[raw.rfind(b'\n', 0, start_offset) + 1:start_offset]
                prefix = newline + indentation if not indentation.strip() else b''
                group.add(METAINFO, key, text, XML_FIELDS[path], line, (offset, prefix, tag), not has_inline_markup)
        stack.pop()

    parser.StartElementHandler = start
    parser.EndElementHandler = end
    parser.CharacterDataHandler = character_data
    try:
        parser.Parse(raw, True)
    except expat.ExpatError as error:
        raise ValueError(f'Invalid AppStream XML: {error}') from error
    return groups


def insert_translation(path, insertion, language, target):
    offset, prefix, name = insertion
    if path == DESKTOP:
        value = encode_keywords(target) if name == 'Keywords' else encode_desktop_value(target)
        line = f'{name}[{language}]={value}'
    else:
        # Both POSIX-locale and BCP 47 AppStream readers can match the language-only tag.
        xml_language = 'zh' if language == 'zh_CN' else language.replace('_', '-')
        line = f'<{name} xml:lang="{xml_language}">{escape(target)}</{name}>'
    return offset, prefix + line.encode('utf-8')


def select_missing(groups, previous, language, issues):
    pending, blocked = {}, set()
    for path, file_groups in groups.items():
        for key, group in file_groups.items():
            unit = (path, group.publication_key)
            issue = {'language': language, 'file': path, 'field': key}
            present = len(group.localized.get(language, ()))
            old_group = previous.get(path, {}).get(key)
            if present and old_group is not None and group.sources != old_group.sources:
                issues.append({**issue, 'reason': 'English source changed; check existing translations'})
            if present and present != len(group.messages):
                blocked.add(unit)
                issues.append({**issue, 'reason': 'Existing translation is incomplete or has extra entries'})
            elif not present and group.messages:
                if all(message.supported for message in group.messages):
                    pending.setdefault(unit, []).append(group)
                else:
                    blocked.add(unit)
                    issues.append({**issue, 'reason': 'Translate inline XML markup by hand'})
    return {unit: groups for unit, groups in pending.items() if unit not in blocked}


def render_candidates(raw, pending, rows, language, issues):
    insertions = {}
    for (path, _), groups in pending.items():
        additions = []
        for group in groups:
            for message in group.messages:
                row = rows[message.id]
                reason = row['reason']
                if not row['needs_review']:
                    try:
                        additions.append(insert_translation(path, group.insertions[message.id], language, row['forms'][0]))
                        continue
                    except ValueError as error:
                        reason = str(error)
                issues.append({'language': language, 'file': path, 'field': message.context,
                               'source': message.source, 'reason': reason})
        # AppStream can fall back to the entire English description if a localized part is missing.
        if len(additions) == sum(len(group.messages) for group in groups):
            insertions.setdefault(path, []).extend(additions)

    candidates = {}
    for path, additions in insertions.items():
        content = raw[path]
        for offset, text in sorted(additions, reverse=True):
            content = content[:offset] + text + content[offset:]
        candidates[path] = (content, len(additions))
    return candidates


def validate_metadata(files):
    with tempfile.TemporaryDirectory(prefix='qlog-metadata-check-') as temporary:
        for path, raw in files.items():
            filename = Path(temporary) / Path(path).name
            filename.write_bytes(raw)
            command = (['desktop-file-validate'] if path == DESKTOP
                       else ['appstreamcli', 'validate', '--no-net'])
            result = subprocess.run(command + [str(filename)], capture_output=True, text=True)
            if result.returncode:
                raise ValueError(f'{path} rejected by {command[0]}: ' + (result.stdout + result.stderr)[-2000:])
