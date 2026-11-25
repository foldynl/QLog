import contextlib
import io
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import qlog_localize as tool
from metadata import DESKTOP as DESKTOP_PATH, insert_translation, read_desktop


DESKTOP = b'''[Desktop Entry]
Type=Application
Name=QLog
Comment=Amateur radio logbook
Comment[fr]=Carnet de trafic
Keywords=Ham;Radio;Log;
Exec=qlog
Icon=qlog
'''
METAINFO = b'''<?xml version="1.0" encoding="UTF-8"?>
<component type="desktop-application">
  <id>io.github.foldynl.QLog</id>
  <launchable type="desktop-id">qlog.desktop</launchable>
  <metadata_license>CC0-1.0</metadata_license>
  <project_license>GPL-3.0-or-later</project_license>
  <name>QLog</name>
  <summary>Amateur radio logbook</summary>
  <description>
    <p>Keep track of your radio contacts with an electronic logbook.</p>
    <ul>
      <li>Station profiles</li>
      <li>Radio control</li>
    </ul>
  </description>
  <url type="homepage">https://github.com/foldynl/QLog</url>
  <releases>
    <release version="1.0" date="2025-01-01"><description><p>Release note</p></description></release>
  </releases>
</component>
'''


class MetadataTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        (self.root / 'QLog.pro').touch()
        (self.root / 'res').mkdir()
        self.desktop = self.root / 'res/qlog.desktop'
        self.metainfo = self.root / 'res/io.github.foldynl.QLog.metainfo.xml'
        self.desktop.write_bytes(DESKTOP)
        self.metainfo.write_bytes(METAINFO)
        subprocess.run(['git', 'init', '-q', str(self.root)], check=True)
        self.git('add', '.')
        self.git('-c', 'user.name=Test', '-c', 'user.email=test@example.invalid', 'commit', '-qm', 'release')
        self.stages = []

    def git(self, *args):
        return subprocess.run(['git', '-C', str(self.root), *args], check=True, capture_output=True)

    def provider(self, prompt):
        self.stages.append(prompt['stage'])
        if prompt['language'] == 'French':
            translations = {'Amateur radio logbook': 'Carnet de trafic radioamateur',
                            'Ham;Radio;Log;': 'radioamateur;radio;carnet de trafic;',
                            'Keep track of your radio contacts with an electronic logbook.':
                            'Gardez une trace de vos contacts radio dans un carnet de trafic électronique.',
                            'Station profiles': 'Profils de station', 'Radio control': 'Commande de la radio'}
        elif prompt['language'] == 'Simplified Chinese (Mainland China)':
            translations = {'Amateur radio logbook': '业余无线电通联日志',
                            'Ham;Radio;Log;': '业余无线电;日志;',
                            'Keep track of your radio contacts with an electronic logbook.': '用电子日志记录无线电通联。',
                            'Station profiles': '电台配置', 'Radio control': '电台控制'}
        else:
            translations = {'Amateur radio logbook': 'Radioamatérský deník',
                            'Ham;Radio;Log;': 'amatérské rádio;deník;',
                            'Keep track of your radio contacts with an electronic logbook.':
                            'Zaznamenávejte si rádiová spojení do elektronického deníku.',
                            'Station profiles': 'Profily stanovišť', 'Radio control': 'Ovládání rádia'}
        return {'translations': [{'id': row['id'], 'forms': [translations[row['source']]],
                                  'needs_review': False, 'reason': ''} for row in prompt['messages']],
                'source_requests': [], 'terms': []}

    def require_validators(self):
        if not shutil.which('desktop-file-validate') or not shutil.which('appstreamcli'):
            self.skipTest('Linux metadata validators unavailable')

    def run_metadata(self, baseline=None, provider=None, languages=('cs', 'fr')):
        self.require_validators()
        with contextlib.redirect_stdout(io.StringIO()):
            return tool.run_metadata(self.root, baseline, provider or self.provider, languages=languages)

    def test_initial_run_and_rerun_preserve_existing_text_and_release_notes(self):
        self.run_metadata()
        desktop, metainfo = self.desktop.read_bytes(), self.metainfo.read_bytes()
        self.assertIn(b'Comment[fr]=Carnet de trafic\n', desktop)
        self.assertIn('Comment[cs]=Radioamatérský deník'.encode(), desktop)
        self.assertIn('Keywords[cs]=amatérské rádio;deník;'.encode(), desktop)
        self.assertIn('<li xml:lang="cs">Profily stanovišť</li>'.encode(), metainfo)
        self.assertEqual(metainfo.split(b'<releases>')[1], METAINFO.split(b'<releases>')[1])
        self.assertEqual(self.stages, ['translate', 'review', 'translate', 'review'])
        self.assertFalse((self.root / 'i18n').exists())
        self.run_metadata()
        self.assertEqual(len(self.stages), 4)
        self.assertEqual(self.desktop.read_bytes(), desktop)
        self.assertEqual(self.metainfo.read_bytes(), metainfo)

    def test_chinese_locale_matches_each_format_and_is_recognized_on_rerun(self):
        self.run_metadata(languages=['zh_CN'])
        desktop, metainfo = self.desktop.read_bytes(), self.metainfo.read_bytes()
        self.assertIn('Comment[zh_CN]=业余无线电通联日志'.encode(), desktop)
        self.assertIn('Keywords[zh_CN]=业余无线电;日志;'.encode(), desktop)
        self.assertIn('<summary xml:lang="zh">业余无线电通联日志</summary>'.encode(), metainfo)
        self.assertNotIn(b'xml:lang="zh_CN"', metainfo)
        self.assertNotIn(b'xml:lang="zh-CN"', metainfo)

        for tag in (b'xml:lang="zh"', b'xml:lang="zh-CN"', b'xml:lang="zh_CN"'):
            with self.subTest(tag=tag):
                existing = metainfo.replace(b'xml:lang="zh"', tag)
                self.metainfo.write_bytes(existing)
                report = self.run_metadata(languages=['zh_CN'])
                self.assertEqual(report['model_requests'], 0)
                self.assertEqual(self.desktop.read_bytes(), desktop)
                self.assertEqual(self.metainfo.read_bytes(), existing)

    def test_metadata_approval_keeps_the_validated_translation(self):
        def provider(prompt):
            response = self.provider(prompt)
            if prompt['stage'] == 'review':
                for row in response['translations']:
                    if row['forms'] == ['Profily stanovišť']:
                        row['forms'] = ['Profily jsou stanoviště']
                    elif prompt['language'] == 'French':
                        row['forms'] = []
            return response

        report = self.run_metadata(provider=provider)
        metainfo = self.metainfo.read_bytes()
        self.assertIn('<li xml:lang="cs">Profily stanovišť</li>'.encode(), metainfo)
        self.assertNotIn('Profily jsou stanoviště'.encode(), metainfo)
        self.assertEqual(report['status'], 'complete')
        self.assertEqual(report['model_requests'], 4)

    def test_both_stages_receive_only_existing_metadata_examples_for_the_target_language(self):
        self.desktop.write_bytes(DESKTOP.replace(b'Comment=Amateur radio logbook',
                                                 b'Comment=Amateur Radio Logbook\nComment[de]=Amateurfunklogbuch'))
        self.metainfo.write_bytes(METAINFO.replace(b'<li>Radio control</li>', b'<li>Radio control</li>'
                                                  b'<li xml:lang="fr">Commande du poste</li>').replace(
            b'<li>Station profiles</li>', b'<li>Station profiles</li><li xml:lang="fr">Profils radio</li>'))
        self.require_validators()
        prompts = []

        def provider(prompt):
            prompts.append(prompt)
            return self.provider(prompt)

        with contextlib.redirect_stdout(io.StringIO()):
            tool.run_metadata(self.root, None, provider, languages=['fr'])
        self.assertEqual([prompt['stage'] for prompt in prompts], ['translate', 'review'])
        for prompt in prompts:
            self.assertNotIn('mnemonic', prompt['instructions'])
            self.assertNotIn('plural_forms', prompt)
            examples = {(row['source'], tuple(row['forms'])) for row in prompt['examples']}
            self.assertIn(('Amateur Radio Logbook', ('Carnet de trafic',)), examples)
            self.assertIn(('Radio control', ('Commande du poste',)), examples)
            self.assertNotIn(('Amateur Radio Logbook', ('Amateurfunklogbuch',)), examples)
            self.assertEqual({row['origin'] for row in prompt['examples']}, {'existing_metadata'})

    def test_appstream_accepts_natural_conjunctions_and_escapes_literal_xml_text(self):
        self.metainfo.write_bytes(METAINFO.replace(b'<li>Radio control</li>', b'<li>Radio &amp; station control</li>'))

        def provider(prompt):
            ordinary = [row for row in prompt['messages'] if row['source'] != 'Radio & station control']
            response = self.provider({**prompt, 'messages': ordinary})
            response['translations'].extend({'id': row['id'], 'forms': ['Commande du poste et de la station'],
                                            'reason': '', 'needs_review': False}
                                           for row in prompt['messages'] if row not in ordinary)
            for row in response['translations']:
                if row['forms'] == ['Profils de station']:
                    row['forms'] = ['Profils radio & station']
            return response

        report = self.run_metadata(provider=provider)
        self.assertEqual(report['status'], 'complete')
        self.assertIn(b'Commande du poste et de la station</li>', self.metainfo.read_bytes())
        self.assertIn(b'Profils radio &amp; station</li>', self.metainfo.read_bytes())

    def test_bad_keyword_escapes_are_repaired_before_review(self):
        attempts = []

        def provider(prompt):
            response = self.provider(prompt)
            for row in response['translations']:
                if row['forms'] == ['amatérské rádio;deník;']:
                    attempts.append((prompt['stage'], bool(prompt.get('validation_errors'))))
                    if len(attempts) == 1:
                        row['forms'] = [r'radio\d;']
            return response

        report = self.run_metadata(provider=provider)
        self.assertEqual(attempts, [('translate', False), ('translate', True), ('review', False)])
        self.assertEqual(report['status'], 'complete')
        self.assertIn('Keywords[cs]=amatérské rádio;deník;'.encode(), self.desktop.read_bytes())

    def test_appstream_translation_rejects_product_name_changes_and_forbidden_characters(self):
        self.metainfo.write_bytes(METAINFO.replace(b'<li>Radio control</li>', b'<li>Hamlib radio control</li>'))

        def provider(prompt):
            ordinary = [row for row in prompt['messages'] if row['source'] != 'Hamlib radio control']
            response = self.provider({**prompt, 'messages': ordinary})
            for row in prompt['messages']:
                if row not in ordinary:
                    target = 'Hamlib\x00' if prompt['language'] == 'French' else 'HamLib'
                    response['translations'].append({'id': row['id'], 'forms': [target], 'reason': '', 'needs_review': False})
            return response

        report = self.run_metadata(provider=provider)
        self.assertEqual(report['status'], 'needs_review')
        self.assertEqual(len(report['needs_review']), 2)
        self.assertNotIn(b'<li xml:lang=', self.metainfo.read_bytes())

    def test_unrequested_metadata_term_suggestions_do_not_block_reviewed_text(self):
        def provider(prompt):
            response = self.provider(prompt)
            for row in prompt['messages']:
                if row['source'] in ('Radio control', 'Amateur radio logbook'):
                    response['terms'].append({'source': 'radio', 'meaning': 'amateur radio',
                                              'target': row['source'], 'message_ids': [row['id']]})
            return response

        report = self.run_metadata(provider=provider)
        self.assertEqual(report['status'], 'complete')
        self.assertIn(b'<li xml:lang="fr">', self.metainfo.read_bytes())

    def test_changed_source_reports_existing_translations_without_replacing_them(self):
        self.run_metadata()
        updated = self.desktop.read_bytes().replace(b'Comment=Amateur radio logbook', b'Comment=Digital radio logbook')
        self.desktop.write_bytes(updated)
        report = self.run_metadata('HEAD')
        self.assertEqual(report['status'], 'needs_review')
        self.assertEqual({row['language'] for row in report['needs_review']}, {'cs', 'fr'})
        self.assertEqual(self.desktop.read_bytes(), updated)

    def test_cli_metadata_does_not_require_a_release_tag_or_qt(self):
        self.require_validators()
        with patch.object(tool, '__file__', str(self.root / 'devtools/translator/qlog_localize.py')), \
                patch.object(tool, 'Codex', return_value=self.provider), contextlib.redirect_stdout(io.StringIO()):
            result = tool.main(['--metadata', '--language', 'cs', '--lupdate', 'unavailable', '--lrelease', 'unavailable'])
        self.assertEqual(result, 0)
        self.assertEqual(self.stages, ['translate', 'review'])
        self.assertIn(b'<summary xml:lang="cs">', self.metainfo.read_bytes())
        self.assertNotIn(b'<summary xml:lang="fr">', self.metainfo.read_bytes())

    def test_external_change_is_detected_before_writing_either_file(self):
        edited = METAINFO.replace(b'<name>QLog', b'<name>QLog (edited)')

        def edit_while_translating(prompt):
            self.metainfo.write_bytes(edited)
            return self.provider(prompt)

        with self.assertRaisesRegex(ValueError, 'Metadata changed while translating'):
            self.run_metadata(provider=edit_while_translating)
        self.assertEqual(self.desktop.read_bytes(), DESKTOP)
        self.assertEqual(self.metainfo.read_bytes(), edited)

    def test_candidate_validation_failure_leaves_both_files_intact(self):
        with patch('metadata.validate_metadata', side_effect=[None, ValueError('Candidate rejected')]) as validate:
            with self.assertRaisesRegex(ValueError, 'Candidate rejected'):
                self.run_metadata()
        self.assertEqual(set(validate.call_args.args[0]), {'res/qlog.desktop', 'res/io.github.foldynl.QLog.metainfo.xml'})
        self.assertEqual(self.desktop.read_bytes(), DESKTOP)
        self.assertEqual(self.metainfo.read_bytes(), METAINFO)

    def test_description_is_published_only_when_all_parts_are_ready(self):
        def uncertain_feature(prompt):
            response = self.provider(prompt)
            for row in response['translations']:
                if prompt['stage'] == 'review' and row['forms'] == ['Profily stanovišť']:
                    row.update(needs_review=True, forms=[], reason='Uncertain terminology')
            return response

        report = self.run_metadata(provider=uncertain_feature)
        metainfo = self.metainfo.read_bytes()
        description = metainfo.split(b'<description>', 1)[1].split(b'</description>', 1)[0]
        self.assertEqual(report['status'], 'needs_review')
        self.assertEqual([issue['reason'] for issue in report['needs_review']], ['Uncertain terminology'])
        self.assertNotIn(b'xml:lang="cs"', description)
        self.assertIn(b'<summary xml:lang="cs">', metainfo)
        self.assertIn(b'<li xml:lang="fr">', description)

    def test_retry_preserves_a_manually_translated_description_paragraph(self):
        paragraph = b'<p xml:lang="cs">Rucne prelozeny popis.</p>'
        self.metainfo.write_bytes(METAINFO.replace(b'</p>', b'</p>' + paragraph, 1))
        self.run_metadata()
        content = self.metainfo.read_bytes()
        self.assertEqual(content.count(paragraph), 1)
        self.assertIn('<li xml:lang="cs">Profily stanovišť</li>'.encode(), content)

    def test_incomplete_manual_list_needs_review_before_writing_the_rest_of_the_description(self):
        item = b'<li xml:lang="cs">Rucne prelozena polozka</li>'
        self.metainfo.write_bytes(METAINFO.replace(b'</li>', b'</li>' + item, 1))
        report = self.run_metadata()
        content = self.metainfo.read_bytes()
        self.assertEqual(content.count(item), 1)
        self.assertNotIn(b'<p xml:lang="cs">', content)
        self.assertIn(b'<summary xml:lang="cs">', content)
        self.assertEqual(report['status'], 'needs_review')

    def test_retry_after_later_language_failure_skips_completed_language(self):
        def fail_in_french(prompt):
            if prompt['language'] == 'French':
                raise ValueError('Model failed in French')
            return self.provider(prompt)

        with self.assertRaisesRegex(ValueError, 'Model failed in French'):
            self.run_metadata(provider=fail_in_french)
        self.assertIn(b'Comment[cs]=', self.desktop.read_bytes())
        self.assertIn(b'<li xml:lang="cs">', self.metainfo.read_bytes())
        self.assertNotIn(b'<li xml:lang="fr">', self.metainfo.read_bytes())

        def french_only(prompt):
            self.assertEqual(prompt['language'], 'French')
            return self.provider(prompt)

        self.run_metadata(provider=french_only)
        self.assertEqual(self.stages, ['translate', 'review', 'translate', 'review'])


class DesktopEncodingTests(unittest.TestCase):
    def test_keyword_list_keeps_literal_semicolons_and_backslashes(self):
        raw = DESKTOP.replace(b'Ham;Radio;Log;', rb'Ham\;Radio;Ham\\;Log;')
        group = read_desktop(raw)['Keywords']
        message = group.messages[0]
        _, localized = insert_translation(DESKTOP_PATH, group.insertions[message.id], 'cs', message.source)
        self.assertEqual(localized, b'\n' + rb'Keywords[cs]=Ham\;Radio;Ham\\;Log;')

    def test_comment_keeps_escaped_line_breaks_and_boundary_spaces(self):
        raw = DESKTOP.replace(b'Comment=Amateur radio logbook', rb'Comment=\sAmateur\nradio\rlogbook\t\s')
        group = read_desktop(raw)['Comment']
        message = group.messages[0]
        _, localized = insert_translation(DESKTOP_PATH, group.insertions[message.id], 'cs', message.source)
        self.assertEqual(localized, b'\n' + rb'Comment[cs]=\sAmateur\nradio\rlogbook\t\s')
