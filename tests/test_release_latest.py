"""tools/release/is-latest.py, and that the Release workflow uses it for make_latest."""
import importlib.util
from pathlib import Path
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / 'tools/release/is-latest.py'
WORKFLOW = ROOT / '.github/workflows/release.yml'
spec = importlib.util.spec_from_file_location('is_latest', SCRIPT)
is_latest = importlib.util.module_from_spec(spec)
spec.loader.exec_module(is_latest)


class IsLatestTests(unittest.TestCase):
    def latest(self, version, tags):
        return is_latest.is_latest(version, tags)

    def test_first_release_is_latest(self):
        self.assertTrue(self.latest('0.1.0', []))

    def test_a_higher_version_is_latest(self):
        self.assertTrue(self.latest('0.5.0', ['v0.1.0', 'v0.4.0']))

    def test_a_patch_to_an_older_line_is_not_latest(self):
        self.assertFalse(self.latest('0.4.1', ['v0.4.0', 'v0.5.0']))

    def test_running_again_for_the_latest_keeps_it_latest(self):
        self.assertTrue(self.latest('0.5.0', ['v0.4.0', 'v0.5.0']))

    def test_versions_compare_as_numbers(self):
        self.assertTrue(self.latest('0.10.0', ['v0.9.0', 'v0.9.12']))
        self.assertFalse(self.latest('0.9.12', ['v0.10.0']))
        self.assertFalse(self.latest('1.9.9', ['v2.0.0']))

    def test_a_pre_release_is_never_latest(self):
        self.assertFalse(self.latest('0.6.0-rc1', ['v0.5.0']))
        self.assertFalse(self.latest('0.6.0-rc1', []))

    def test_other_tags_do_not_count(self):
        self.assertTrue(self.latest('0.5.0', ['v0.6.0-rc1', 'nightly', 'v1.0', '0.9.0', 'v0.4.0']))

    def test_command_line(self):
        def run(version, stdin):
            return subprocess.run([sys.executable, '-B', str(SCRIPT), '--version', version],
                                  input=stdin, capture_output=True, text=True, timeout=10)
        self.assertEqual(run('0.5.0', 'v0.4.0\nv0.4.1\n').stdout, 'true\n')
        self.assertEqual(run('0.4.1', 'v0.4.0\nv0.5.0\n').stdout, 'false\n')
        self.assertEqual(run('0.5.0', '').stdout, 'true\n')
        bad = run('v0.5.0', '')
        self.assertNotEqual(bad.returncode, 0)
        self.assertEqual(bad.stdout, '')


class WorkflowTests(unittest.TestCase):
    def publish_job(self):
        text = WORKFLOW.read_text()
        start = text.index('\n  publish:\n')
        following = text.find('\n  ', start + len('\n  publish:\n'))
        while following != -1 and text[following + 3] == ' ':
            following = text.find('\n  ', following + 1)
        return text[start:following if following != -1 else len(text)]

    def test_publish_sets_make_latest_from_the_script(self):
        job = self.publish_job()
        self.assertIn('tools/release/is-latest.py --version', job)
        self.assertIn('make_latest: ${{ steps.latest.outputs.latest }}', job)
        self.assertLess(job.index('id: latest'), job.index('softprops/action-gh-release'))

    def test_checkout_comes_before_the_downloads(self):
        # actions/checkout empties the workspace, so it must run before the artifacts land there.
        job = self.publish_job()
        self.assertLess(job.index('actions/checkout'), job.index('actions/download-artifact'))

    def test_update_feed_uses_new_york_date(self):
        text = WORKFLOW.read_text()
        self.assertIn('TZ=America/New_York date +%F', text)
        self.assertIn('--date "$feed_date"', text)
        # ubuntu:26.04 has no zoneinfo until tzdata is installed with the build deps.
        self.assertIn('tzdata', text)
        self.assertIn('test -f /usr/share/zoneinfo/America/New_York', text)


if __name__ == '__main__':
    unittest.main()
