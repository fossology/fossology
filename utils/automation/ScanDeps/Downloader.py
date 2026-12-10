#!/usr/bin/env python3

# SPDX-FileContributor: © Rajul Jha <rajuljha49@gmail.com>
# SPDX-FileContributor: Gaurav Mishra <mishra.gaurav@siemens.com>
# SPDX-FileCopyrightText: © 2025 Siemens AG

# SPDX-License-Identifier: GPL-2.0-only

import concurrent.futures
import logging
import os
import shutil
import subprocess
import tarfile
import threading
import urllib.parse
import zipfile
from pathlib import Path

import requests

from .Parsers import DOWNLOAD_URL_KEY, Parser


MAX_UNPACKED_BYTES = 5 * 1024 ** 3
DEBSBOM_TIMEOUT = 600  # Seconds per debsbom call


class Downloader:
  """
  Class for parallely downloading dependencies from download urls.
  """

  def __init__(self):
    self.parser = None
    self.lock = threading.Lock()
    self.download_timeout = 30  # Seconds for network requests

  @staticmethod
  def __extract_zip(zip_ref: zipfile.ZipFile, destination: str) -> None:
    """Extract a zip archive unless it unpacks to an unreasonable size."""
    if sum(i.file_size for i in zip_ref.infolist()) > MAX_UNPACKED_BYTES:
      raise zipfile.BadZipFile("Archive unpacks to too much data")
    zip_ref.extractall(destination)

  @staticmethod
  def __extract_tar(tar_ref: tarfile.TarFile, destination: str) -> None:
    """
    Extract the regular files and directories of a tar archive.

    Links and device files are skipped: scanning does not need them, and a
    link extracted earlier in the archive can redirect a later member outside
    the destination, which no check made before extraction can see.
    """
    root = os.path.realpath(destination)
    members = tar_ref.getmembers()
    if sum(m.size for m in members) > MAX_UNPACKED_BYTES:
      raise tarfile.TarError("Archive unpacks to too much data")
    safe_members = []
    for member in members:
      if not (member.isfile() or member.isdir()):
        continue
      target = os.path.realpath(os.path.join(root, member.name))
      if os.path.commonpath([root, target]) != root:
        raise tarfile.TarError(f"Unsafe archive member: {member.name}")
      member.mode = 0o755 if member.isdir() else 0o644
      safe_members.append(member)
    skipped = len(members) - len(safe_members)
    if skipped:
      logging.debug(f"Skipped {skipped} links or special files in archive")
    if hasattr(tarfile, 'data_filter'):
      tar_ref.extractall(destination, members=safe_members, filter='data')
    else:
      tar_ref.extractall(destination, members=safe_members)

  def __get_archive_base_dir(self, archive_path: str,
                             destination: str | Path) -> str:
    """Return the single extracted wrapper directory, or an empty string."""
    base_dir = ""
    try:
      if zipfile.is_zipfile(archive_path):
        with zipfile.ZipFile(archive_path, 'r') as zip_ref:
          members = zip_ref.namelist()
          if members:
            # Check if all members start with a common prefix (single root
            # directory)
            first_part = members[0].split('/')[0]
            if all(
                m.startswith(first_part + '/') or m == first_part for m in
                members
            ):
              base_dir = first_part
            # else: archive extracts directly into
            # package_folder or has multiple roots
      elif tarfile.is_tarfile(archive_path):
        with tarfile.open(archive_path, 'r:*') as tar_ref:
          members = tar_ref.getnames()
          if members:
            first_part = members[0].split('/')[0]
            if all(
                m.startswith(first_part + '/') or m == first_part for m in
                members
            ):
              base_dir = first_part
            # else: archive extracts directly into
            # package_folder or has multiple roots
    except (zipfile.BadZipFile, tarfile.TarError, IOError) as e:
      logging.warning(
        f"Could not inspect archive {archive_path} for base directory: {e}"
      )
    if base_dir and os.path.isdir(os.path.join(destination, base_dir)):
      return base_dir
    return ""

  def __download_package(self, component: dict) -> None:
    download_url = component.get(DOWNLOAD_URL_KEY)
    if not download_url:
      logging.warning(
        "No download URL found for component: "
        f"{component.get('name', 'N/A')}. Skipping."
      )
      return

    package_name = component.get('name', 'unknown_package')
    package_folder = component.get('download_dir')

    if not package_folder:
      logging.error(
        f"Download directory not specified for {package_name}. Skipping."
      )
      return

    os.makedirs(package_folder, exist_ok=True)

    parsed_url = urllib.parse.urlparse(download_url)
    filename = os.path.basename(parsed_url.path)
    if not filename:  # Fallback if basename is empty (e.g., URL ends with /)
      filename = f"{package_name}_download"

    # Try to determine a common archive extension or use a generic one
    # This list is more specific for common archive types
    archive_extensions = [
      '.tar.gz', '.tgz', '.tar.bz2', '.tbz', '.tar.xz', '.txz', '.zip', '.whl',
      '.jar', '.tar'
    ]
    file_extension = ''
    for ext in archive_extensions:
      if filename.lower().endswith(ext):
        file_extension = ext
        break
    if not file_extension:
      # Fallback to simple splitext if no known archive extension is found
      _, file_extension = os.path.splitext(filename)
      if not file_extension:  # Ensure there's at least some extension
        file_extension = '.bin'  # Unable to determine. Ignore

    file_path = os.path.join(package_folder, f"archive{file_extension}")

    temp_archive_path = file_path  # Use this path for download and extraction

    try:
      logging.info(
        f"Downloading {package_name} from {download_url} to {temp_archive_path}"
      )
      response = requests.get(
        download_url, stream=True, timeout=self.download_timeout
      )
      response.raise_for_status()  # Raise HTTPError for bad responses (4xx
      # or 5xx)

      with open(temp_archive_path, 'wb') as f:
        for chunk in response.iter_content(chunk_size=8192):
          f.write(chunk)
      logging.info(f"Downloaded {package_name} to {temp_archive_path}")

      if zipfile.is_zipfile(temp_archive_path):
        with zipfile.ZipFile(temp_archive_path, 'r') as zip_ref:
          self.__extract_zip(zip_ref, package_folder)
      elif tarfile.is_tarfile(temp_archive_path):
        with tarfile.open(temp_archive_path, 'r:*') as tar_ref:
          self.__extract_tar(tar_ref, package_folder)
      else:
        logging.warning(
          f"Unsupported file format for extraction: {file_extension} for "
          f"{package_name}. File downloaded but not extracted."
        )
        return

      base_dir = self.__get_archive_base_dir(temp_archive_path, package_folder)
      # Update base_dir in parser's components, ensuring thread safety
      purl = component.get('purl')
      if purl and self.parser and purl in self.parser.parsed_components:
        with self.lock:
          self.parser.parsed_components[purl]['base_dir'] = base_dir

      logging.info(
        f"Exported {package_name} to {package_folder} (base_dir: '{base_dir}')"
      )

    except requests.exceptions.Timeout:
      logging.error(
        f"Timeout occurred while downloading {package_name} from {download_url}"
      )
    except requests.exceptions.HTTPError as e:
      logging.error(
        f"HTTP error {e.response.status_code} while downloading "
        f"{package_name} from {download_url}: {e}"
      )
    except requests.exceptions.RequestException as e:
      logging.error(
        f"Network error while downloading {package_name} from {download_url}: "
        f"{e}"
      )
    except (zipfile.BadZipFile, tarfile.TarError) as e:
      logging.error(
        f"Error extracting archive for {package_name} from "
        f"{temp_archive_path}: {e}"
      )
    except IOError as e:
      logging.error(
        f"File I/O error during download or extraction for {package_name}: {e}"
      )
    except Exception as e:
      logging.error(
        f"An unexpected error occurred during download or extraction for "
        f"{package_name}: {e}"
      )
    finally:
      # Clean up the downloaded archive file
      if os.path.exists(temp_archive_path):
        try:
          os.remove(temp_archive_path)
        except OSError as e:
          logging.warning(
            f"Could not remove temporary archive file {temp_archive_path}: {e}"
          )

  def download_concurrently(self, parser: Parser):
    """
    Download files concurrently from a list of urls
    """
    self.parser = parser

    download_list = [
      component for component in parser.parsed_components.values()
      if component.get(DOWNLOAD_URL_KEY, None)
    ]

    if not download_list:
      logging.info("No packages with download URLs found to download.")
      return "0 packages downloaded."

    logging.info(
      f"Attempting to download {len(download_list)} packages concurrently..."
    )

    with concurrent.futures.ThreadPoolExecutor(
        max_workers=os.cpu_count() or 4
    ) as executor:
      futures = [
        executor.submit(self.__download_package, comp)
        for comp in download_list
      ]

      for future in concurrent.futures.as_completed(futures):
        try:
          future.result()
        except Exception as e:
          logging.error(f"Error downloading package: {e}")

    logging.info(
      f"Finished concurrent download process for {len(download_list)} packages."
    )
    return f"{len(download_list)} packages downloaded."

  def download_debian_sources(self, parser: Parser) -> str:
    """Download and unpack patched Debian source packages with debsbom."""
    source_components = parser.debian_source_components
    binary_components = [component for component in parser.debian_components
                         if component not in source_components]
    for component in binary_components:
      logging.warning(
        'Skipping Debian binary package %s. Use a source PURL with '
        'the arch=source qualifier.', component.get('purl', 'N/A')
      )

    if not source_components:
      return '0 Debian source packages downloaded.'
    if not shutil.which('debsbom'):
      logging.error('debsbom is required to download Debian source packages.')
      return '0 Debian source packages downloaded.'

    prepared = 0
    for component in source_components:
      purl = component['purl']
      package_folder = Path(component['download_dir'])
      work_dir = package_folder / '.debsbom'
      try:
        package_folder.mkdir(parents=True, exist_ok=True)
        subprocess.run(
          ['debsbom', 'download', '--sources', '--outdir', str(work_dir)],
          input=f'{purl}\n', text=True, capture_output=True, check=True,
          timeout=DEBSBOM_TIMEOUT
        )
        subprocess.run(
          [
            'debsbom', 'source-merge', '--apply-patches', '--pkgdir',
            str(work_dir / 'sources'), '--outdir', str(package_folder)
          ],
          input=f'{purl}\n', text=True, capture_output=True, check=True,
          timeout=DEBSBOM_TIMEOUT
        )
        archives = list(package_folder.rglob('*.merged.patched.tar*'))
        if len(archives) != 1:
          raise RuntimeError(
            f'Expected one patched source archive, found {len(archives)}.'
          )
        archive_path = archives[0]
        with tarfile.open(archive_path, 'r:*') as tar_ref:
          self.__extract_tar(tar_ref, package_folder)
        base_dir = self.__get_archive_base_dir(str(archive_path),
                                               package_folder)
        if not base_dir:
          raise RuntimeError('Patched source archive has no single base directory.')
        component['base_dir'] = base_dir
        prepared += 1
      except (OSError, subprocess.SubprocessError, tarfile.TarError,
              RuntimeError) as error:
        details = getattr(error, 'stderr', '')
        logging.error(
          'Failed to prepare Debian source package %s: %s %s',
          purl, error, details.strip() if details else ''
        )
      finally:
        shutil.rmtree(work_dir, ignore_errors=True)
        for archive_path in package_folder.rglob('*.merged.patched.tar*'):
          archive_path.unlink()

    return f'{prepared} Debian source packages downloaded.'
