#!/usr/bin/env python3
"""Translate Qt release additions or Linux desktop and AppStream metadata."""

import argparse
from contextlib import contextmanager
import errno
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

from catalog import LANGUAGES, patch_ts, read_ts, select_new
from localize import Codex, DEFAULT_BUDGET, Memory, Sources, json_loads, make_batches, progress, translate_batch


def atomic_write(path, content, expected=None):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary = tempfile.mkstemp(prefix='.' + path.name + '-', dir=path.parent)
    try:
        if path.exists():
            os.chmod(temporary, stat.S_IMODE(path.stat().st_mode))
        with os.fdopen(descriptor, 'wb') as stream:
            stream.write(content)
            stream.flush()
            os.fsync(stream.fileno())
        if expected is not None and path.read_bytes() != expected:
            raise ValueError('Catalog changed while translating: ' + str(path))
        os.replace(temporary, path)
    finally:
        if os.path.exists(temporary):
            os.unlink(temporary)


def write_report(path, report):
    atomic_write(path, (json.dumps(report, ensure_ascii=False, indent=2) + '\n').encode('utf-8'))


def git(root, *arguments):
    result = subprocess.run(['git', '-C', str(root), *arguments], capture_output=True)
    if result.returncode:
        raise ValueError('Git failed: ' + result.stderr.decode('utf-8', errors='replace').strip())
    return result.stdout


def source_paths(root):
    paths = git(root, 'ls-files', '-z', '--cached', '--others', '--exclude-standard')
    suffixes = {'.cpp', '.h', '.c', '.hpp', '.ui', '.tri', '.qml', '.js', '.pro', '.pri', '.qrc'}
    excluded = ('build/', 'tests/', 'devtools/', '3rdparty/')
    return sorted({os.fsdecode(path) for path in paths.split(b'\0') if path
                   and not os.fsdecode(path).startswith(excluded)
                   and Path(os.fsdecode(path)).suffix in suffixes
                   and (root / os.fsdecode(path)).is_file()})


def source_signature(root, paths):
    result = {}
    for path in paths:
        target = (root / path).resolve()
        if not target.is_relative_to(root):
            raise ValueError('Project source escapes QLog: ' + path)
        result[path] = hashlib.sha256(target.read_bytes()).hexdigest()
    return result


def update_catalogs(root, executable):
    executable = os.path.abspath(executable) if os.path.dirname(executable) else str(executable)
    help_result = subprocess.run([str(executable), '-help'], cwd=root, capture_output=True, text=True)
    if help_result.returncode:
        raise ValueError(f'lupdate failed with exit status {help_result.returncode}; translation was not started')
    supported = re.search(r'-disable-heuristic\s+\{([^}]+)\}', help_result.stdout)
    if not supported:
        raise ValueError('Cannot determine supported lupdate heuristics from -help')
    argv = [str(executable), str(root / 'QLog.pro'), '-no-obsolete', '-locations', 'absolute']
    for heuristic in ('similartext', 'sametext', 'number'):
        if heuristic in supported.group(1).split('|'):
            argv.extend(['-disable-heuristic', heuristic])
    print('Updating current QLog catalogs with lupdate', flush=True)
    result = subprocess.run(argv, cwd=root)
    if result.returncode:
        raise ValueError(f'lupdate failed with exit status {result.returncode}; translation was not started')


def check_catalog(raw, executable):
    """Compile a candidate TS with Qt, without creating QM files in the checkout."""
    executable = os.path.abspath(executable) if os.path.dirname(executable) else str(executable)
    with tempfile.TemporaryDirectory(prefix='qlog-ts-check-') as temporary:
        path = Path(temporary)
        source, compiled = path / 'candidate.ts', path / 'candidate.qm'
        source.write_bytes(raw)
        result = subprocess.run([str(executable), '-silent', str(source), '-qm', str(compiled)],
                                cwd=path, capture_output=True, text=True)
        if result.returncode or not compiled.is_file():
            raise ValueError('lrelease rejected TS: ' + (result.stderr + result.stdout)[-2000:])


@contextmanager
def _repository_lock(root):
    path = root / 'build/qlog-localize.lock'
    path.parent.mkdir(parents=True, exist_ok=True)
    # Keep the file in place so all processes lock the same file, even after a run ends.
    with path.open('a+b') as stream:
        try:
            if os.name == 'nt':
                import msvcrt
                stream.seek(0)
                msvcrt.locking(stream.fileno(), msvcrt.LK_NBLCK, 1)
            else:
                import fcntl
                fcntl.flock(stream.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError as error:
            if error.errno in (errno.EACCES, errno.EAGAIN, errno.EDEADLK):
                raise ValueError('QLog localization is already running in this checkout; wait for it to finish.') from error
            raise
        yield


def repository_root(root):
    root = Path(root).resolve()
    if not (root / 'QLog.pro').is_file() or Path(os.fsdecode(git(root, 'rev-parse', '--show-toplevel')).strip()).resolve() != root:
        raise ValueError('Run the tool installed in the QLog repository')
    return root


def run(root, baseline, provider, lupdate='lupdate', budget=DEFAULT_BUDGET, glossary=None, report_path=None,
        lrelease='lrelease', languages=None):
    root = repository_root(root)
    with _repository_lock(root):
        return _run_locked(root, baseline, provider, lupdate, budget, glossary, report_path, lrelease, languages)


def localization_options(budget, glossary, languages):
    languages = list(dict.fromkeys(languages)) if languages is not None else list(LANGUAGES)
    if not languages or any(language not in LANGUAGES for language in languages):
        raise ValueError('Choose at least one supported language: ' + ', '.join(LANGUAGES))
    if budget < 8000:
        raise ValueError('--prompt-budget must be at least 8000 UTF-8 bytes')
    overrides = json_loads(Path(glossary).read_text(encoding='utf-8')) if glossary else {}
    if not isinstance(overrides, dict) or any(language not in LANGUAGES for language in overrides):
        raise ValueError('Glossary must map supported language codes to source/target dictionaries')
    for values in overrides.values():
        if not isinstance(values, dict) or any(not isinstance(key, str) or not key.strip()
                                              or not isinstance(value, str) or not value.strip()
                                              for key, value in values.items()):
            raise ValueError('Glossary labels and translations must be nonempty strings')
    return languages, overrides


def localization_report_path(root, report_path, default):
    report_path = Path(report_path).resolve() if report_path else root / 'build' / default
    memory_path = (root / 'devtools/translator/memory.json').resolve()
    if report_path.suffix != '.json' or report_path.is_relative_to(root / 'i18n') or report_path == memory_path:
        raise ValueError('--report must name a JSON file outside i18n and translation memory')
    return report_path


def _run_locked(root, baseline, provider, lupdate, budget, glossary, report_path, lrelease, languages):
    languages, overrides = localization_options(budget, glossary, languages)
    # Resolve the ref before mutating anything; a missing ref must never mean all texts.
    commit = git(root, 'rev-parse', '--verify', '--end-of-options', baseline + '^{commit}').decode('ascii').strip()
    report_path = localization_report_path(root, report_path, 'qlog-localize-report.json')
    memory_path = (root / 'devtools/translator/memory.json').resolve()
    report = {'from': baseline, 'base_commit': commit, 'status': 'running',
              'translated': 0, 'reused': 0, 'languages': {}, 'needs_review': [], 'warnings': [],
              'requested_languages': languages, 'model_requests': 0, 'drafts_for_review': 0}
    write_report(report_path, report)

    def model_request(prompt):
        report['model_requests'] += 1
        write_report(report_path, report)
        return provider(prompt)

    progress(f'Baseline {baseline} ({commit[:12]}); target languages: {", ".join(languages)}')
    try:
        memory_raw = memory_path.read_bytes() if memory_path.exists() else None
        saved = json_loads(memory_raw.decode('utf-8')) if memory_raw is not None else {'version': 1, 'languages': {}}
        if (not isinstance(saved, dict) or set(saved) != {'version', 'languages'} or type(saved['version']) is not int
                or saved['version'] != 1 or not isinstance(saved['languages'], dict)
                or any(language not in LANGUAGES for language in saved['languages'])):
            raise ValueError('Invalid devtools/translator/memory.json')
        update_catalogs(root, lupdate)
        catalogs = {}
        for language in languages:
            relative = f'i18n/qlog_{language}.ts'
            previous = read_ts(git(root, 'show', commit + ':' + relative), language)
            raw = (root / relative).read_bytes()
            current = read_ts(raw, language)
            progress(f'{language}: checking updated TS with lrelease')
            check_catalog(raw, lrelease)
            catalogs[language] = (raw, current, previous)
        paths = source_paths(root)
        signature = source_signature(root, paths)
        sources = Sources(root, paths)
        progress(f'Source context is available from {len(paths)} current QLog files')
        for language, (raw, current, previous) in catalogs.items():
            selected = select_new(current, previous)
            old_phrases = {message.phrase for message in previous}
            summary = {'selected': len(selected), 'translated': 0, 'reused': 0, 'drafts_for_review': 0,
                       'excluded_backlog': sum(message.empty and message.phrase in old_phrases for message in current),
                       'preserved_drafts': sum(message.state == 'unfinished' and any(message.forms)
                                              and message.phrase not in old_phrases for message in current)}
            report['languages'][language] = summary
            print(f'{language}: {len(selected)} release additions; {summary["excluded_backlog"]} old empty messages excluded', flush=True)
            # Baseline memory retains approved terms removed by lupdate -no-obsolete.
            memory = Memory(current, overrides.get(language, {}), saved['languages'].get(language))
            current_ids = {message.id for message in current}
            for message in previous:
                if message.id not in current_ids and message.approved:
                    memory.add(message, message.forms)
            known = {message.id: message for message in selected}
            destination = root / f'i18n/qlog_{language}.ts'

            def save_memory():
                nonlocal memory_raw
                saved['languages'][language] = memory.snapshot()
                content = (json.dumps(saved, ensure_ascii=False, indent=2) + '\n').encode('utf-8')
                atomic_write(memory_path, content, expected=memory_raw)
                memory_raw = content

            def commit_batch(rows, terms=(), direct=False):
                nonlocal raw
                replacements = {ident: row['forms'] for ident, row in rows.items() if row['forms']}
                accepted = [known[ident] for ident in replacements if not rows[ident]['needs_review']]
                for ident, row in rows.items():
                    if row['needs_review']:
                        message = known[ident]
                        report['needs_review'].append({'language': language, 'source': message.source,
                                                       'context': message.context, **row})
                        progress(f"{language}: check in Qt Linguist — {message.context}: {message.source} ({row['reason']})")
                if replacements:
                    result = patch_ts(raw, replacements, language)
                    progress(f'{language}: validating {len(replacements)} translations with lrelease before writing')
                    check_catalog(result, lrelease)
                    if source_paths(root) != paths or source_signature(root, paths) != signature:
                        raise ValueError('QLog sources changed while translating; rerun against the current state')
                    for message in accepted:
                        memory.add(message, replacements[message.id], reviewed=True)
                    memory.add_terms(terms, accepted)
                    # An operator may have cleared an earlier suggestion. Remove its review
                    # evidence before writing the same wording back as an uncertain draft.
                    previous_reviews = saved['languages'].get(language, {}).get('reviewed', {})
                    clear_review = any(rows[ident]['needs_review'] and ident in previous_reviews for ident in replacements)
                    if clear_review:
                        save_memory()
                    atomic_write(destination, result, expected=raw)
                    raw = result
                    draft_count = len(replacements) - len(accepted)
                    summary['drafts_for_review'] += draft_count
                    report['drafts_for_review'] += draft_count
                    summary['translated'] += len(accepted)
                    report['translated'] += len(accepted)
                    progress(f'Wrote i18n/qlog_{language}.ts: {len(accepted)} {"reused" if direct else "reviewed"}, '
                             f'{draft_count} drafts for Qt Linguist')
                    if direct:
                        summary['reused'] += len(accepted)
                        report['reused'] += len(accepted)
                    if accepted and not clear_review:
                        save_memory()
                write_report(report_path, report)
                progress(f'{language}: saved progress; {summary["translated"]} written, '
                         f'{sum(row["needs_review"] for row in rows.values())} unresolved in this batch; '
                         f'{report["model_requests"]} model requests so far')

            for batch in make_batches(selected, memory, language, budget):
                direct, pending = {}, []
                for message in batch:
                    reused = memory.reuse(message, language)
                    if reused:
                        direct[message.id] = {'id': message.id, 'forms': reused,
                                              'needs_review': False, 'reason': 'Reused a phrase with matching meaning evidence'}
                    else:
                        pending.append(message)
                if direct:
                    commit_batch(direct, direct=True)
                if not pending:
                    continue
                print(f'Localizing {language}: {len(pending)} messages in {len({message.context for message in pending})} contexts', flush=True)
                rows, terms = translate_batch(pending, memory, language, sources, model_request, budget,
                                              warnings=report['warnings'])
                commit_batch(rows, terms)
        executable = os.path.abspath(lrelease) if os.path.dirname(lrelease) else str(lrelease)
        progress('Compiling selected QLog catalogs with lrelease')
        result = subprocess.run([executable, *(str(root / f'i18n/qlog_{language}.ts') for language in languages)],
                                cwd=root)
        if result.returncode:
            raise ValueError(f'lrelease failed with exit status {result.returncode}; translations remain in TS')
        report['status'] = 'needs_review' if report['needs_review'] else 'complete'
    except BaseException as error:
        report['status'] = 'interrupted' if isinstance(error, KeyboardInterrupt) else 'failed'
        report['error'] = str(error)
        write_report(report_path, report)
        raise
    write_report(report_path, report)
    print(f'Wrote {report["translated"]} translations ({report["reused"]} reused) and '
          f'{report["drafts_for_review"]} drafts for Qt Linguist; '
          f'{len(report["needs_review"])} require review; {report["model_requests"]} model requests. Report: {report_path}', flush=True)
    return report


def run_metadata(root, baseline, provider, budget=DEFAULT_BUDGET, glossary=None, report_path=None, languages=None):
    from metadata import DESKTOP, METAINFO, MetadataMemory, read_desktop, read_metainfo, render_candidates, select_missing, validate_metadata

    root = repository_root(root)
    languages, overrides = localization_options(budget, glossary, languages)
    report_path = localization_report_path(root, report_path, 'qlog-localize-metadata-report.json')
    parsers = {DESKTOP: read_desktop, METAINFO: read_metainfo}

    with _repository_lock(root):
        commit = (git(root, 'rev-parse', '--verify', '--end-of-options', baseline + '^{commit}').decode('ascii').strip()
                  if baseline is not None else None)
        report = {'from': baseline, 'base_commit': commit, 'status': 'running', 'translated': 0,
                  'needs_review': [], 'warnings': [], 'model_requests': 0, 'requested_languages': languages}
        write_report(report_path, report)

        def model_request(prompt):
            report['model_requests'] += 1
            return provider(prompt)

        try:
            raw = {path: (root / path).read_bytes() for path in parsers}
            groups = {path: parse(raw[path]) for path, parse in parsers.items()}
            previous = ({path: parse(git(root, 'show', commit + ':' + path)) for path, parse in parsers.items()}
                        if commit else {})
            sources = Sources(root, parsers)
            validate_metadata(raw)
            for language in languages:
                pending = select_missing(groups, previous, language, report['needs_review'])
                messages = [message for unit in pending.values() for group in unit for message in group.messages]
                memory = MetadataMemory(groups, previous, language, overrides.get(language, {}))
                rows = {}
                for batch in make_batches(messages, memory, language, budget):
                    reviewed, _ = translate_batch(batch, memory, language, sources, model_request,
                                                  budget, warnings=report['warnings'])
                    rows.update(reviewed)
                candidates = render_candidates(raw, pending, rows, language, report['needs_review'])
                if candidates:
                    validate_metadata({path: content for path, (content, _) in candidates.items()})
                for path, original in raw.items():
                    if (root / path).read_bytes() != original:
                        raise ValueError('Metadata changed while translating: ' + path)
                for path, (content, count) in candidates.items():
                    atomic_write(root / path, content, expected=raw[path])
                    raw[path] = content
                    report['translated'] += count
                    groups[path] = parsers[path](content)
                write_report(report_path, report)
            report['status'] = 'needs_review' if report['needs_review'] else 'complete'
        except BaseException as error:
            report['status'] = 'interrupted' if isinstance(error, KeyboardInterrupt) else 'failed'
            report['error'] = str(error)
            write_report(report_path, report)
            raise
        write_report(report_path, report)
        print(f'Wrote {report["translated"]} metadata translations; '
              f'{len(report["needs_review"])} require review. Report: {report_path}', flush=True)
        return report


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--metadata', action='store_true', help='Translate Linux desktop and AppStream metadata')
    parser.add_argument('--from', dest='baseline', help='Previous release tag or commit; optional in metadata mode')
    parser.add_argument('--language', action='append', choices=LANGUAGES, help='Translate only this language; repeat to select several. Default: all supported languages')
    parser.add_argument('--lupdate', default='lupdate', help='lupdate executable from your Qt kit')
    parser.add_argument('--lrelease', default='lrelease', help='lrelease executable from your Qt kit; validates TS and generates QM files')
    parser.add_argument('--model', help='Optional Codex model override; otherwise use your configured model')
    parser.add_argument('--timeout', type=int, default=600, help='Timeout per Codex request in seconds')
    parser.add_argument('--prompt-budget', type=int, default=DEFAULT_BUDGET, help='Maximum input JSON size in UTF-8 bytes')
    parser.add_argument('--glossary', type=Path, help='Optional JSON: language -> source label -> mandatory target label')
    parser.add_argument('--report', type=Path, help='Override the JSON report path')
    args = parser.parse_args(argv)
    if args.timeout < 1:
        parser.error('--timeout must be positive')
    if args.baseline is None and not args.metadata:
        parser.error('--from is required when translating Qt catalogs')
    try:
        root = Path(__file__).resolve().parents[2]
        provider = Codex(args.model, args.timeout)
        if args.metadata:
            run_metadata(root, args.baseline, provider, args.prompt_budget,
                         args.glossary, args.report, languages=args.language)
        else:
            run(root, args.baseline, provider, args.lupdate, args.prompt_budget,
                args.glossary, args.report, args.lrelease, languages=args.language)
    except KeyboardInterrupt:
        detail = '' if args.metadata else ' Completed translations remain in TS.'
        print(f'Interrupted.{detail} Rerun the same command to continue.', file=sys.stderr)
        return 130
    except (OSError, ValueError, ET.ParseError, subprocess.SubprocessError) as error:
        print('Error: ' + str(error), file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
