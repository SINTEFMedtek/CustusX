'''
Tests for cx.thirdparty.cxMirrorThirdParty, which keeps a copy of pinned third-party
files in the package registry. The registry is faked and the downloads are local
file:// URLs: no network access.

Run with:
    cd install && python3 -m unittest discover -s cx/thirdparty/testing -v
'''
import hashlib
import json
import os
import pathlib
import shutil
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..')))

from cx.thirdparty import cxMirrorThirdParty


class FakeRegistry(object):
    def __init__(self):
        self.files = {}
        self.uploads = []

    def fileSha256s(self, package, version):
        retval = {}
        for (filePackage, fileVersion, name), sha256 in self.files.items():
            if (filePackage, fileVersion) == (package, version):
                retval.setdefault(name, set()).add(sha256)
        return retval

    def upload(self, entry, path):
        self.uploads.append(entry['file'])
        self.files[(entry['package'], entry['version'], entry['file'])] = cxMirrorThirdParty.sha256OfFile(path)


class TestMirrorThirdParty(unittest.TestCase):

    def setUp(self):
        self.workdir = tempfile.mkdtemp(prefix='cxMirrorThirdParty_test_')
        self.registry = FakeRegistry()
        self.log = []

    def tearDown(self):
        shutil.rmtree(self.workdir)

    def _entry(self, name, content, sha256=None):
        source = os.path.join(self.workdir, 'upstream_' + name)
        with open(source, 'wb') as output:
            output.write(content)
        return {'package': 'lib', 'version': '1.0', 'file': name, 'url': pathlib.Path(source).as_uri(),
                'sha256': sha256 or hashlib.sha256(content).hexdigest()}

    def _mirror(self, files):
        return cxMirrorThirdParty.mirror(files, self.registry, log=self.log.append)

    def test_uploads_a_missing_file(self):
        self.assertEqual(self._mirror([self._entry('a.nupkg', b'package')]), 0)
        self.assertEqual(self.registry.uploads, ['a.nupkg'])

    def test_skips_a_file_already_in_the_registry(self):
        entry = self._entry('a.nupkg', b'package')
        self._mirror([entry])
        self.assertEqual(self._mirror([entry]), 0)
        self.assertEqual(self.registry.uploads, ['a.nupkg'])

    def test_uploads_a_file_whose_registry_copy_has_another_checksum(self):
        entry = self._entry('a.nupkg', b'package')
        self.registry.files[('lib', '1.0', 'a.nupkg')] = 'other'
        self.assertEqual(self._mirror([entry]), 0)
        self.assertEqual(self.registry.uploads, ['a.nupkg'])

    def test_does_not_upload_a_file_with_a_wrong_checksum(self):
        entries = [self._entry('bad.nupkg', b'package', sha256='0'*64), self._entry('good.nupkg', b'package')]
        self.assertEqual(self._mirror(entries), 1)
        self.assertEqual(self.registry.uploads, ['good.nupkg'])
        self.assertTrue(any('bad.nupkg' in line and 'ERROR' in line for line in self.log))

    def test_counts_a_file_that_is_gone_upstream_as_a_failure(self):
        entry = self._entry('a.nupkg', b'package')
        entry['url'] = pathlib.Path(os.path.join(self.workdir, 'missing.nupkg')).as_uri()
        self.assertEqual(self._mirror([entry]), 1)
        self.assertEqual(self.registry.uploads, [])

    def test_download_stops_when_it_takes_too_long(self):
        entry = self._entry('a.nupkg', b'package')
        with self.assertRaises(OSError):
            cxMirrorThirdParty.download(entry['url'], os.path.join(self.workdir, 'target'), timeLimit=-1)

    def test_load_files_rejects_an_entry_without_a_checksum(self):
        path = os.path.join(self.workdir, 'files.json')
        with open(path, 'w') as output:
            json.dump({'files': [{'package': 'lib', 'version': '1.0', 'file': 'a', 'url': 'https://example.com/a'}]}, output)
        with self.assertRaises(ValueError):
            cxMirrorThirdParty.loadFiles(path)

    def test_the_list_in_the_repository_is_valid(self):
        files = cxMirrorThirdParty.loadFiles()
        self.assertTrue(files)
        for entry in files:
            self.assertEqual(len(entry['sha256']), 64)
            self.assertTrue(entry['url'].startswith('https://'))
            self.assertEqual(entry['url'].rsplit('/', 1)[1], entry['file'])

    def test_takes_a_registry_file_without_a_checksum_as_present(self):
        self.registry.files[('lib', '1.0', 'a.nupkg')] = None
        self.assertEqual(self._mirror([self._entry('a.nupkg', b'package')]), 0)
        self.assertEqual(self.registry.uploads, [])

    def test_accepts_an_upper_case_checksum(self):
        entry = self._entry('a.nupkg', b'package')
        entry['sha256'] = entry['sha256'].upper()
        self.assertEqual(self._mirror([entry]), 0)
        self.assertEqual(self._mirror([entry]), 0)
        self.assertEqual(self.registry.uploads, ['a.nupkg'])

    def test_mirrors_the_other_files_after_an_unexpected_error(self):
        entries = [self._entry('a.nupkg', b'a'), self._entry('b.nupkg', b'b')]
        entries[0]['package'] = 'broken'
        fileSha256s = self.registry.fileSha256s
        def failForBroken(package, version):
            if package == 'broken':
                raise KeyError('id')
            return fileSha256s(package, version)
        self.registry.fileSha256s = failForBroken
        self.assertEqual(self._mirror(entries), 1)
        self.assertEqual(self.registry.uploads, ['b.nupkg'])

    def test_uploads_to_the_custusx_project_also_in_a_fork(self):
        with mock.patch.dict(os.environ, {'CI_PROJECT_ID': '999', 'CI_JOB_TOKEN': 't'}, clear=True), \
                mock.patch.object(cxMirrorThirdParty, 'mirror', return_value=0) as mirror:
            self.assertEqual(cxMirrorThirdParty.main([]), 0)
        self.assertEqual(mirror.call_args[0][1].project, cxMirrorThirdParty.DEFAULT_PROJECT)
        with mock.patch.dict(os.environ, {'CX_MIRROR_PROJECT': '42', 'CI_JOB_TOKEN': 't'}, clear=True), \
                mock.patch.object(cxMirrorThirdParty, 'mirror', return_value=0) as mirror:
            cxMirrorThirdParty.main([])
        self.assertEqual(mirror.call_args[0][1].project, '42')

    def test_registry_reads_all_pages(self):
        registry = cxMirrorThirdParty.Registry('https://gitlab.example.com/api/v4', '1', {})
        packages = [{'name': 'lib-other', 'version': '1.0', 'id': i} for i in range(100)] + [{'name': 'lib', 'version': '1.0', 'id': 7}]
        files = [{'file_name': 'a.nupkg', 'file_sha256': 'ABC'}]
        def request(path):
            if path.startswith('packages?'):
                return packages[:100] if path.endswith('&page=1') else packages[100:]
            return files
        with mock.patch.object(registry, '_request', side_effect=request):
            self.assertEqual(registry.fileSha256s('lib', '1.0'), {'a.nupkg': {'abc'}})

    def test_registry_paths(self):
        registry = cxMirrorThirdParty.Registry('https://gitlab.example.com/api/v4/', 'group/project', {'JOB-TOKEN': 't'})
        self.assertEqual(registry.project, 'group%2Fproject')
        self.assertEqual(registry.apiUrl, 'https://gitlab.example.com/api/v4')


if __name__ == '__main__':
    unittest.main()
