# SPDX-FileCopyrightText: 2026 Shubham Padkonde <shubhampadkonde12@gmail.com>
# SPDX-License-Identifier: GPL-2.0-only

import io
import json
import os
import subprocess
import tarfile
import tempfile
import unittest
import zipfile
from unittest.mock import Mock, patch

from ScanDeps.Downloader import Downloader
from ScanDeps.Parsers import (DOWNLOAD_URL_KEY, ComposerParser, GitHubParser,
                              GoParser, MavenParser, Parser, PythonParser)


class PythonParserTest(unittest.TestCase):
  def test_null_project_urls_is_accepted(self):
    components = [
      {'name': name, 'version': '1.0', 'purl': f'pkg:pypi/{name}@1.0'}
      for name in ['example-one', 'example-two']
    ]
    with tempfile.TemporaryDirectory() as directory:
      sbom = os.path.join(directory, 'bom.json')
      with open(sbom, 'w', encoding='utf-8') as stream:
        json.dump({'components': components}, stream)
      parser = Parser(sbom)
      parser.classify_components(directory)
      responses = []
      for name in ['example-one', 'example-two']:
        response = Mock()
        response.json.return_value = {
          'info': {'project_urls': None},
          'urls': [{'packagetype': 'sdist',
                    'url': f'https://example.com/{name}.tar.gz'}],
        }
        responses.append(response)
      with patch('ScanDeps.Parsers.requests.get', side_effect=responses):
        with self.assertNoLogs(level='ERROR'):
          PythonParser().parse_components(parser)
      for component in parser.python_components:
        name = component['name']
        self.assertEqual(component[DOWNLOAD_URL_KEY],
                         f'https://example.com/{name}.tar.gz')
        self.assertNotIn('vcs_url', component)
        self.assertNotIn('homepage_url', component)

  def test_project_urls_preserves_source_and_homepage(self):
    with tempfile.TemporaryDirectory() as directory:
      sbom = os.path.join(directory, 'bom.json')
      with open(sbom, 'w', encoding='utf-8') as stream:
        json.dump({'components': [{'name': 'example', 'version': '1.0',
                                  'purl': 'pkg:pypi/example@1.0'}]}, stream)
      parser = Parser(sbom)
      parser.classify_components(directory)
      response = Mock()
      response.json.return_value = {
        'info': {
          'project_urls': {
            'Source': 'https://example.com/source',
            'Homepage': 'https://example.com',
          },
        },
        'urls': [{'packagetype': 'sdist',
                  'url': 'https://example.com/example.tar.gz'}],
      }
      with patch('ScanDeps.Parsers.requests.get', return_value=response):
        PythonParser().parse_components(parser)
      component = parser.python_components[0]
      self.assertEqual(component['vcs_url'], 'https://example.com/source')
      self.assertEqual(component['homepage_url'], 'https://example.com')


def make_parser(directory, purls):
  sbom = os.path.join(directory, 'bom.json')
  with open(sbom, 'w', encoding='utf-8') as stream:
    json.dump({'components': [
      {'name': p.split('/')[-1].split('@')[0], 'version': '1', 'purl': p}
      for p in purls]}, stream)
  parser = Parser(sbom)
  parser.classify_components(directory)
  return parser


class DependencyParsersTest(unittest.TestCase):
  def test_composer_matches_v_prefixed_release(self):
    purl = 'pkg:composer/acme/lib@1.2.3'
    with tempfile.TemporaryDirectory() as directory:
      parser = make_parser(directory, [purl])
      response = Mock()
      response.json.return_value = {'packages': {'acme/lib': [
        {'version': 'v1.2.3', 'dist': {'url': 'https://example.com/l.zip'},
         'source': {'url': 'https://example.com/l.git'}}]}}
      with patch('ScanDeps.Parsers.requests.get', return_value=response):
        ComposerParser().parse_components(parser)
      self.assertEqual(parser.parsed_components[purl][DOWNLOAD_URL_KEY],
                       'https://example.com/l.zip')

  def test_maven_prefers_sources_jar_and_falls_back_to_binary(self):
    purls = ['pkg:maven/org.acme/lib@1.0',
             'pkg:maven/org.acme/lib@1.0?classifier=javadoc']
    with tempfile.TemporaryDirectory() as directory:
      parser = make_parser(directory, purls)
      with patch('ScanDeps.Parsers.requests.head',
                 return_value=Mock(ok=True)):
        MavenParser().parse_components(parser)
      urls = [parser.parsed_components[p][DOWNLOAD_URL_KEY] for p in purls]
      self.assertTrue(urls[0].endswith('/lib-1.0-sources.jar'))
      self.assertTrue(urls[1].endswith('/lib-1.0-javadoc.jar'))
      with patch('ScanDeps.Parsers.requests.head',
                 return_value=Mock(ok=False)):
        MavenParser().parse_components(parser)
      self.assertTrue(
        parser.parsed_components[purls[0]][DOWNLOAD_URL_KEY].endswith(
          '/lib-1.0.jar'))

  def test_github_resolves_archive(self):
    purl = 'pkg:github/acme/lib@1.0'
    with tempfile.TemporaryDirectory() as directory:
      parser = make_parser(directory, [purl])
      GitHubParser().parse_components(parser)
      self.assertEqual(parser.parsed_components[purl][DOWNLOAD_URL_KEY],
                       'https://github.com/acme/lib/archive/1.0.tar.gz')

  def test_download_dir_cannot_escape_root(self):
    with tempfile.TemporaryDirectory() as directory:
      sbom = os.path.join(directory, 'bom.json')
      with open(sbom, 'w', encoding='utf-8') as stream:
        json.dump({'components': [
          {'name': '../../x', 'version': '..', 'purl': 'pkg:golang/a/b@1'}]},
          stream)
      parser = Parser(sbom)
      parser.classify_components(directory)
      path = parser.golang_components[0]['download_dir']
      self.assertEqual(os.path.dirname(os.path.dirname(path)),
                       os.path.join(directory, 'golang'))

  def test_download_dirs_are_distinct_per_purl(self):
    purls = ['pkg:maven/org.a/core@1.0', 'pkg:maven/com.b/core@1.0',
             'pkg:maven/com.b/core@1.0?classifier=javadoc',
             'pkg:golang/github.com/pkg/errors@v0.9.1',
             'pkg:golang/github.com/go-errors/errors@v0.9.1',
             'pkg:golang/github.com/a/x/v2@v2.0.0',
             'pkg:golang/github.com/b/y/v2@v2.0.0']
    with tempfile.TemporaryDirectory() as directory:
      parser = make_parser(directory, purls)
      dirs = [parser.parsed_components[p]['download_dir'] for p in purls]
      self.assertEqual(len(set(dirs)), len(purls))
      for path in dirs:
        self.assertTrue(path.startswith(directory + os.sep))
        self.assertEqual(len(os.path.relpath(path, directory).split(os.sep)),
                         3)

  def test_go_proxy_url_escapes_uppercase(self):
    url = GoParser()._get_download_url('pkg:golang/github.com/Azure/go-sdk@v1.0.0')
    self.assertEqual(
      url, 'https://proxy.golang.org/github.com/!azure/go-sdk/@v/v1.0.0.zip')

  def test_go_proxy_url_escapes_uppercase_version(self):
    url = GoParser()._get_download_url(
      'pkg:golang/github.com/foo/bar@v1.0.0-RC1+incompatible')
    self.assertEqual(
      url, 'https://proxy.golang.org/github.com/foo/bar/@v/'
           'v1.0.0-!r!c1%2Bincompatible.zip')

  def test_debian_source_components_need_arch_source(self):
    purls = ['pkg:deb/debian/bash@5.2?arch=source',
             'pkg:deb/debian/bash@5.2?arch=amd64']
    with tempfile.TemporaryDirectory() as directory:
      parser = make_parser(directory, purls)
      self.assertEqual([c['purl'] for c in parser.debian_source_components],
                       [purls[0]])


def make_tar(path, members):
  with tarfile.open(path, 'w') as tar:
    for name, kind, data in members:
      info = tarfile.TarInfo(name)
      if kind in ('sym', 'hard'):
        info.type = tarfile.SYMTYPE if kind == 'sym' else tarfile.LNKTYPE
        info.linkname = data
        tar.addfile(info)
      else:
        info.size = len(data)
        tar.addfile(info, io.BytesIO(data))


class DownloaderTest(unittest.TestCase):
  def extract(self, members):
    """Extract into <tmp>/out; return the files created anywhere in <tmp>."""
    extract = Downloader()._Downloader__extract_tar
    with tempfile.TemporaryDirectory() as directory:
      archive = os.path.join(directory, 'a.tar')
      out = os.path.join(directory, 'out')
      os.mkdir(out)
      make_tar(archive, members)
      with tarfile.open(archive) as tar:
        extract(tar, out)
      return sorted(
        os.path.relpath(os.path.join(base, name), directory)
        for base, dirs, files in os.walk(directory)
        for name in files + [d for d in dirs
                             if os.path.islink(os.path.join(base, d))]
        if name != 'a.tar')

  def test_tar_extracts_regular_archive(self):
    self.assertEqual(self.extract([('pkg/a.txt', 'file', b'hi')]),
                     [os.path.join('out', 'pkg', 'a.txt')])

  def test_tar_rejects_paths_outside_destination(self):
    for name in ['../evil.txt', '/tmp/evil.txt']:
      with self.subTest(name=name):
        with self.assertRaises(tarfile.TarError):
          self.extract([(name, 'file', b'hi')])

  def test_tar_skips_links(self):
    self.assertEqual(self.extract([('pkg/a.txt', 'file', b'hi'),
                                   ('pkg/abs', 'sym', '/etc/passwd'),
                                   ('pkg/up', 'sym', '../../etc/passwd'),
                                   ('pkg/hard', 'hard', 'pkg/a.txt')]),
                     [os.path.join('out', 'pkg', 'a.txt')])

  def test_tar_chained_links_cannot_escape(self):
    members = [('a', 'sym', '.'), ('a/c', 'sym', '..'),
               ('a/c/escaped.txt', 'file', b'hi')]
    for has_data_filter in (True, False):
      with self.subTest(has_data_filter=has_data_filter):
        with patch('ScanDeps.Downloader.hasattr',
                   return_value=has_data_filter, create=True):
          try:
            files = self.extract(members)
          except tarfile.TarError:
            continue
        self.assertNotIn('escaped.txt', files)
        self.assertTrue(all(f.startswith('out' + os.sep) for f in files))

  def test_archive_base_dir_is_an_extracted_directory(self):
    layouts = [(['NOTICE'], ''),
               (['NOTICE', 'README'], ''),
               (['pkg/NOTICE'], 'pkg')]
    for extension in ('zip', 'tar'):
      for members, expected in layouts:
        with self.subTest(extension=extension, members=members), \
             tempfile.TemporaryDirectory() as directory:
          archive_path = os.path.join(directory, f'source.{extension}')
          if extension == 'zip':
            with zipfile.ZipFile(archive_path, 'w') as archive:
              for member in members:
                archive.writestr(member, b'example')
          else:
            make_tar(archive_path, [(m, 'file', b'example') for m in members])
          purl = 'pkg:pypi/example@1.0'
          parser = make_parser(directory, [purl])
          component = parser.parsed_components[purl]
          component[DOWNLOAD_URL_KEY] = f'https://example.com/pkg.{extension}'
          response = Mock()
          with open(archive_path, 'rb') as archive:
            response.iter_content.return_value = [archive.read()]
          with patch('ScanDeps.Downloader.requests.get', return_value=response):
            Downloader().download_concurrently(parser)
          self.assertEqual(component['base_dir'], expected)
          scan_dir = os.path.join(component['download_dir'], expected)
          self.assertTrue(os.path.isdir(scan_dir), scan_dir)
          with open(os.path.join(scan_dir, 'NOTICE'), 'rb') as extracted:
            self.assertEqual(extracted.read(), b'example')

  def test_debian_source_download_survives_timeout(self):
    purl = 'pkg:deb/debian/bash@5.2?arch=source'
    with tempfile.TemporaryDirectory() as directory:
      parser = make_parser(directory, [purl])
      timeout = subprocess.TimeoutExpired('debsbom', 1)
      with patch('ScanDeps.Downloader.shutil.which', return_value='/bin/x'), \
           patch('ScanDeps.Downloader.subprocess.run', side_effect=timeout):
        result = Downloader().download_debian_sources(parser)
    self.assertEqual(result, '0 Debian source packages downloaded.')


if __name__ == '__main__':
  unittest.main()
