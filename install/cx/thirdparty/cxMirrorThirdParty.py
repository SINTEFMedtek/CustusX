#!/usr/bin/env python3
'''
Keeps a copy of each third-party file in cxThirdPartyFiles.json in CustusX's GitLab
package registry, so builds don't break when a file disappears upstream. Uploads only
the files that are missing, after checking their SHA-256. Run by the CI job
mirror-third-party, or by hand with a token that can write to the package registry:

    GITLAB_TOKEN=... python3 install/cx/thirdparty/cxMirrorThirdParty.py

Always uploads to CustusX's registry, where the users download from, also when run in a
fork. Set CX_MIRROR_PROJECT to upload to another project, e.g. to test the job.

Standard library only.
'''
import argparse
import hashlib
import http.client
import json
import os
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request

FILES_LIST = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'cxThirdPartyFiles.json')
DEFAULT_API_URL = 'https://gitlab.sintef.no/api/v4'
DEFAULT_PROJECT = '4624' # custusx/CustusX, by id so that a rename doesn't break it
DOWNLOAD_TIME_LIMIT_S = 30*60
KEYS = ('package', 'version', 'file', 'url', 'sha256')


def loadFiles(path=FILES_LIST):
    with open(path) as listFile:
        files = json.load(listFile)['files']
    for entry in files:
        missing = [key for key in KEYS if not entry.get(key)]
        if missing:
            raise ValueError('%s: %s lacks %s' % (path, entry, ', '.join(missing)))
    return files


def sha256OfFile(path):
    digest = hashlib.sha256()
    with open(path, 'rb') as packed:
        for block in iter(lambda: packed.read(1024*1024), b''):
            digest.update(block)
    return digest.hexdigest()


def download(url, path, timeLimit=DOWNLOAD_TIME_LIMIT_S):
    'A stalled connection, or a download that takes too long, raises an OSError'
    deadline = time.time() + timeLimit
    with urllib.request.urlopen(url, timeout=60) as response, open(path, 'wb') as output:
        for block in iter(lambda: response.read(1024*1024), b''):
            output.write(block)
            if time.time() > deadline:
                raise OSError('Download of %s took more than %d s' % (url, timeLimit))


class Registry(object):
    'The generic packages of one GitLab project'

    def __init__(self, apiUrl, project, tokenHeader):
        self.apiUrl = apiUrl.rstrip('/')
        self.project = urllib.parse.quote(str(project), safe='')
        self.tokenHeader = tokenHeader

    def _request(self, path, method='GET', data=None, headers=None):
        allHeaders = dict(self.tokenHeader)
        allHeaders.update(headers or {})
        request = urllib.request.Request('%s/projects/%s/%s' % (self.apiUrl, self.project, path), data=data, headers=allHeaders, method=method)
        with urllib.request.urlopen(request, timeout=300) as response:
            body = response.read()
        return json.loads(body) if body else None

    def _requestAllPages(self, path):
        retval = []
        page = 1
        while page:
            items = self._request('%s&per_page=100&page=%d' % (path, page))
            retval.extend(items)
            page = page + 1 if len(items) == 100 else None
        return retval

    def fileSha256s(self, package, version):
        'The SHA-256 of each file already in the package version, as {file name: set of SHA-256}'
        retval = {}
        packages = self._requestAllPages('packages?package_type=generic&package_name=%s' % urllib.parse.quote(package))
        for found in packages:
            if found['name'] == package and found['version'] == version:
                for packageFile in self._requestAllPages('packages/%d/package_files?sort=asc' % found['id']):
                    retval.setdefault(packageFile['file_name'], set()).add((packageFile.get('file_sha256') or '').lower() or None)
        return retval

    def upload(self, entry, path):
        with open(path, 'rb') as packed:
            self._request('packages/generic/%s/%s/%s' % (entry['package'], entry['version'], entry['file']), method='PUT', data=packed,
                          headers={'Content-Length': str(os.path.getsize(path)), 'Content-Type': 'application/octet-stream'})


def mirrorFile(entry, registry, workdir, log=print):
    'Uploads the file if it is missing in the registry. Raises an exception on failure'
    existing = registry.fileSha256s(entry['package'], entry['version']).get(entry['file'], set())
    # Without a SHA-256 from the registry, the file is taken to be there, as the users check it themselves
    if entry['sha256'].lower() in existing or None in existing:
        log('%s/%s/%s is already in the registry' % (entry['package'], entry['version'], entry['file']))
    else:
        path = os.path.join(workdir, entry['file'])
        try:
            log('Downloading %s' % entry['url'])
            download(entry['url'], path)
            found = sha256OfFile(path)
            if found != entry['sha256'].lower():
                raise ValueError('SHA-256 of %s is %s, expected %s' % (entry['url'], found, entry['sha256']))
            registry.upload(entry, path)
            log('Uploaded %s/%s/%s' % (entry['package'], entry['version'], entry['file']))
        finally:
            if os.path.exists(path):
                os.remove(path)


def mirror(files, registry, log=print):
    'Returns the number of files that could not be mirrored'
    failures = 0
    with tempfile.TemporaryDirectory(prefix='cxMirrorThirdParty_') as workdir:
        for entry in files:
            try:
                mirrorFile(entry, registry, workdir, log)
            except (OSError, ValueError, KeyError, TypeError, urllib.error.URLError, http.client.HTTPException) as error:
                log('ERROR: Could not mirror %s: %s' % (entry['file'], error))
                failures += 1
    return failures


def tokenHeaderFromEnvironment():
    if os.environ.get('CI_JOB_TOKEN'):
        retval = {'JOB-TOKEN': os.environ['CI_JOB_TOKEN']}
    elif os.environ.get('GITLAB_TOKEN'):
        retval = {'PRIVATE-TOKEN': os.environ['GITLAB_TOKEN']}
    else:
        raise SystemExit('Set CI_JOB_TOKEN or GITLAB_TOKEN to a token that can write to the package registry')
    return retval


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--list', default=FILES_LIST, help='The list of files, default: %(default)s')
    args = parser.parse_args(argv)
    registry = Registry(os.environ.get('CI_API_V4_URL', DEFAULT_API_URL), os.environ.get('CX_MIRROR_PROJECT', DEFAULT_PROJECT), tokenHeaderFromEnvironment())
    failures = mirror(loadFiles(args.list), registry)
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
