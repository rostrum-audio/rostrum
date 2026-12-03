"""tools/release/set-version.py on throwaway copies of the files it edits. Nothing in the repository
is written."""
import importlib.util
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / 'tools/release/set-version.py'
spec = importlib.util.spec_from_file_location('set_version', SCRIPT)
set_version = importlib.util.module_from_spec(spec)
spec.loader.exec_module(set_version)

CMAKE = 'cmake_minimum_required(VERSION 3.22)\nproject(rostrum VERSION 0.4.0 LANGUAGES CXX)\n'
METAINFO = '''<component>
  <releases>
    <release version="0.4.0" date="2026-11-19">
      <description>
        <p>Older notes.</p>
      </description>
    </release>
  </releases>
</component>
'''
REPO = 'https://github.com/rostrum-audio/rostrum'
CHANGELOG = f'''# Changelog

## [Unreleased]

<!-- Write entries as changes land. -->

### Added

- A new thing.

### Fixed

- An old bug.

## [0.4.0] - 2026-11-19

### Added

- Per-mix levels.

[Unreleased]: {REPO}/compare/v0.4.0...HEAD
[0.4.0]: {REPO}/compare/v0.3.0...v0.4.0
'''


class SetVersionTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        (self.root / 'data').mkdir()
        self.write(CHANGELOG)

    def write(self, changelog, cmake=CMAKE, metainfo=METAINFO):
        (self.root / 'CMakeLists.txt').write_text(cmake)
        (self.root / set_version.METAINFO).write_text(metainfo)
        if changelog is not None:
            (self.root / 'CHANGELOG.md').write_text(changelog)

    def run_script(self, version, date='2026-12-10', notes='One plain sentence.'):
        return subprocess.run([sys.executable, '-B', str(SCRIPT), '--version', version, '--notes', notes,
                               '--date', date, '--root', str(self.root)],
                              capture_output=True, text=True, timeout=10)

    def changelog(self):
        return (self.root / 'CHANGELOG.md').read_text()

    def test_final_release_moves_the_unreleased_entries(self):
        result = self.run_script('0.5.0')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), 'changed')
        text = self.changelog()
        self.assertIn('## [Unreleased]\n\n<!-- Write entries as changes land. -->\n\n## [0.5.0] - 2026-12-10\n\n'
                      '### Added\n\n- A new thing.\n\n### Fixed\n\n- An old bug.\n\n## [0.4.0] - 2026-11-19', text)
        self.assertIn(f'[Unreleased]: {REPO}/compare/v0.5.0...HEAD\n'
                      f'[0.5.0]: {REPO}/compare/v0.4.0...v0.5.0\n'
                      f'[0.4.0]: {REPO}/compare/v0.3.0...v0.4.0\n', text)
        self.assertNotIn('One plain sentence.', text)
        self.assertIn('VERSION 0.5.0', (self.root / 'CMakeLists.txt').read_text())

    def test_empty_unreleased_section_gets_the_notes(self):
        self.write(CHANGELOG.replace('### Added\n\n- A new thing.\n\n### Fixed\n\n- An old bug.\n\n', ''))
        self.assertEqual(self.run_script('0.5.0').returncode, 0)
        self.assertIn('## [0.5.0] - 2026-12-10\n\nOne plain sentence.\n\n## [0.4.0]', self.changelog())

    def test_pre_release_leaves_the_changelog_alone(self):
        result = self.run_script('0.5.0-rc1')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), 'changed')
        self.assertEqual(self.changelog(), CHANGELOG)

    def test_final_after_a_candidate_releases_the_changelog(self):
        self.assertEqual(self.run_script('0.5.0-rc1', date='2026-12-08').returncode, 0)
        self.assertEqual(self.run_script('0.5.0', date='2026-12-10').returncode, 0)
        self.assertIn('## [0.5.0] - 2026-12-10\n', self.changelog())
        self.assertIn('<release version="0.5.0" date="2026-12-10">',
                      (self.root / set_version.METAINFO).read_text())

    def test_running_again_changes_nothing(self):
        self.assertEqual(self.run_script('0.5.0').returncode, 0)
        released = self.changelog()
        result = self.run_script('0.5.0')
        self.assertEqual(result.stdout.strip(), 'unchanged')
        self.assertEqual(self.changelog(), released)

    def test_a_new_date_moves_the_released_heading(self):
        self.assertEqual(self.run_script('0.5.0', date='2026-12-10').returncode, 0)
        self.assertEqual(self.run_script('0.5.0', date='2026-12-11').returncode, 0)
        text = self.changelog()
        self.assertIn('## [0.5.0] - 2026-12-11\n', text)
        self.assertEqual(text.count('## [0.5.0]'), 1)

    def test_problems_stop_before_any_file_is_written(self):
        cases = {
            'no unreleased section': CHANGELOG.replace('## [Unreleased]\n', ''),
            'no compare link': CHANGELOG.replace(f'[Unreleased]: {REPO}/compare/v0.4.0...HEAD\n', ''),
            'no changelog': None,
            'a TODO under unreleased': CHANGELOG.replace('Write entries', 'TODO: write entries'),
        }
        for name, changelog in cases.items():
            with self.subTest(name):
                (self.root / 'CHANGELOG.md').unlink(missing_ok=True)
                self.write(changelog)
                result = self.run_script('0.5.0')
                self.assertNotEqual(result.returncode, 0, name)
                self.assertEqual((self.root / 'CMakeLists.txt').read_text(), CMAKE)
                self.assertEqual((self.root / set_version.METAINFO).read_text(), METAINFO)

    def test_a_pre_release_ignores_a_todo(self):
        self.write(CHANGELOG.replace('Write entries', 'TODO: write entries'))
        self.assertEqual(self.run_script('0.5.0-rc1').returncode, 0)

    def test_the_repository_changelog_can_be_released(self):
        text = (ROOT / 'CHANGELOG.md').read_text()
        # Its own TODOs are for the maintainer; the shape is what this checks.
        text = set_version.COMMENT_RE.sub('', text)
        released = set_version.update_changelog(text, '9.9.9', '2099-01-01', 'Notes.')
        self.assertIn('## [9.9.9] - 2099-01-01\n', released)
        self.assertIn('[Unreleased]: https://github.com/rostrum-audio/rostrum/compare/v9.9.9...HEAD\n', released)
        self.assertRegex(released, r'\[9\.9\.9\]: https://github\.com/rostrum-audio/rostrum/compare/v\d+\.\d+\.\d+'
                                   r'\.\.\.v9\.9\.9\n')


if __name__ == '__main__':
    unittest.main()
