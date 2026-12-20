#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Copyright (C) 2023  Sushant Kumar (sushantmishra02102002@gmail.com)

SPDX-License-Identifier: GPL-2.0-only
"""

import os
import gc
import sys
import json
import time
import ctypes
import argparse
import tempfile
from functools import partial

# Set SCANCODE_CACHE environment variable
script_directory = os.path.dirname(os.path.abspath(__file__))
os.environ["SCANCODE_CACHE"] = os.path.join(script_directory, '.cache')

from scancode import api
from scancode.interrupt import interruptible

DEFAULT_TIMEOUT = int(os.environ.get("SCANCODE_TIMEOUT", "120"))
DEFAULT_MAX_CHUNK_SIZE = int(os.environ.get("SCANCODE_MAX_CHUNK_SIZE", str(512 * 1024)))
CHUNK_OVERLAP_LINES = 50
MAX_OVERLAP_LINE_BYTES = 8192
MAX_EMAILS_OR_URLS = 50
GC_INTERVAL_FILES = 100

try:
  _libc = ctypes.CDLL("libc.so.6")
  _malloc_trim = _libc.malloc_trim
  _malloc_trim.argtypes = [ctypes.c_size_t]
  _malloc_trim.restype = ctypes.c_int
except Exception:
  _malloc_trim = None


def _reclaim_memory():
  gc.collect()
  if _malloc_trim is not None:
    try:
      _malloc_trim(0)
    except Exception:
      pass


def _run_with_timeout(func, timeout, pass_deadline=False):
  """
  Run a scanner callable with an optional per-call timeout and soft deadline,
  matching scancode toolkit CLI behavior.
  """
  if timeout and timeout > 0:
    if pass_deadline:
      deadline = time.time() + max(1, int(timeout / 2.5))
      runner = partial(func, deadline=deadline)
    else:
      runner = func
    err, value = interruptible(runner, timeout=timeout)
    if err:
      print(f"ScanCode interrupted: {err.strip().splitlines()[-1]}", file=sys.stderr)
      return None
    return value
  return func()

def update_license(licenses):
  """
  Extracts relevant information from the 'licenses' data.
  Parameters:
    licenses (dict): A dictionary containing license information.
  Returns:
    list: A list of dictionaries containing relevant license information.
  """
  updated_licenses = []
  keys_to_extract_from_licenses = ['license_expression_spdx', 'score', 'license_expression', 'rule_url', 'start_line', 'matched_text']

  for license in licenses:
    for matches in license.get("matches", []):
      updated_licenses.append({
        key: matches[key] for key in keys_to_extract_from_licenses if key in matches
      })

  return updated_licenses

def update_copyright(copyrights):
  """
  Extracts relevant information from the 'copyrights' data.
  Parameters:
    copyrights (dict): A dictionary containing copyright information.
  Returns:
    tuple: A tuple of two lists. The first list contains updated copyright information,
    and the second list contains updated holder information.
  """
  updated_copyrights = []
  updated_holders = []
  keys_to_extract_from_copyrights = ['copyright', 'start_line']
  keys_to_extract_from_holders = ['holder', 'start_line']
  key_mapping = {
    'start_line': 'start',
    'copyright': 'value',
    'holder': 'value'
  }

  for key, value in copyrights.items():
    if key == 'copyrights':
      for copyright in value:
        updated_copyrights.append({key_mapping.get(key, key): copyright[key] for key in keys_to_extract_from_copyrights if key in copyright})
    if key == 'holders':
      for holder in value:
        updated_holders.append({key_mapping.get(key, key): holder[key] for key in keys_to_extract_from_holders if key in holder})
  return updated_copyrights, updated_holders

def update_emails(emails):
  """
  Extracts relevant information from the 'emails' data.
  Parameters:
    emails (dict): A dictionary containing email information.
  Returns:
    list: A list of dictionaries containing relevant email information.
  """
  updated_emails = []
  keys_to_extract_from_emails = ['email', 'start_line']
  key_mapping = {
    'start_line': 'start',
    'email': 'value'
  }

  for key, value in emails.items():
    if key == 'emails':
      for email in value:
        updated_emails.append({key_mapping.get(key, key): email[key] for key in keys_to_extract_from_emails if key in email})

  return updated_emails

def update_urls(urls):
  """
  Extracts relevant information from the 'urls' data.
  Parameters:
    urls (dict): A dictionary containing url information.
  Returns:
    list: A list of dictionaries containing relevant url information.
  """
  updated_urls = []
  keys_to_extract_from_urls = ['url', 'start_line']
  key_mapping = {
    'start_line': 'start',
    'url': 'value'
  }

  for key, value in urls.items():
    if key == 'urls':
      for url in value:
        updated_urls.append({key_mapping.get(key, key): url[key] for key in keys_to_extract_from_urls if key in url})

  return updated_urls

def _scan_target(target_path, scan_copyrights, scan_licenses, scan_emails, scan_urls, min_score, timeout=DEFAULT_TIMEOUT):
  """
  Run enabled ScanCode API scanners on a single file or chunk path.
  """
  result = {
    'licenses': [],
    'copyrights': [],
    'holders': [],
    'emails': [],
    'urls': [],
  }

  if scan_copyrights:
    copyrights = _run_with_timeout(
      partial(api.get_copyrights, target_path),
      timeout=timeout,
      pass_deadline=True,
    )
    if copyrights:
      updated_copyrights, updated_holders = update_copyright(copyrights)
      result['copyrights'] = updated_copyrights
      result['holders'] = updated_holders

  if scan_licenses:
    licenses = _run_with_timeout(
      partial(api.get_licenses, target_path, include_text=True, min_score=min_score),
      timeout=timeout,
      pass_deadline=True,
    )
    if licenses:
      result['licenses'] = update_license(licenses.get("license_detections", []))

  if scan_emails:
    emails = _run_with_timeout(
      partial(api.get_emails, target_path),
      timeout=timeout,
      pass_deadline=False,
    )
    if emails:
      result['emails'] = update_emails(emails)

  if scan_urls:
    urls = _run_with_timeout(
      partial(api.get_urls, target_path),
      timeout=timeout,
      pass_deadline=False,
    )
    if urls:
      result['urls'] = update_urls(urls)

  return result


def _scan_large_file(filepath, scan_copyrights, scan_licenses, scan_emails, scan_urls, min_score, timeout, max_chunk_size):
  """
  Stream a large file in bounded line aligned chunks to keep ScanCode memory
  usage flat while preserving accurate 1-based line numbers.
  """
  result = {
    'file': filepath,
    'licenses': [],
    'copyrights': [],
    'holders': [],
    'emails': [],
    'urls': [],
  }

  seen_licenses = {}
  seen_copyrights = set()
  seen_holders = set()
  seen_emails = set()
  seen_urls = set()

  file_deadline = (time.time() + timeout) if (timeout and timeout > 0) else None
  suffix = os.path.splitext(filepath)[1]

  overlap_lines = []
  overlap_start_offset = 0
  lines_read_total = 0

  with open(filepath, "rb") as source:
    while True:
      if file_deadline is not None and time.time() >= file_deadline:
        print(f"ScanCode file timeout ({timeout}s) reached for '{filepath}' at line {lines_read_total}", file=sys.stderr)
        break

      new_lines = []
      chunk_bytes = 0
      while chunk_bytes < max_chunk_size:
        raw_line = source.readline(max_chunk_size)
        if not raw_line:
          break
        new_lines.append(raw_line)
        chunk_bytes += len(raw_line)

      if not new_lines:
        break

      chunk_lines = overlap_lines + new_lines
      chunk_start_offset = overlap_start_offset if overlap_lines else lines_read_total

      tmp_path = None
      try:
        with tempfile.NamedTemporaryFile(suffix=suffix, delete=False) as tmp_file:
          tmp_file.writelines(chunk_lines)
          tmp_path = tmp_file.name

        if file_deadline is not None:
          remaining = max(1, int(file_deadline - time.time()))
        else:
          remaining = 0

        chunk_result = _scan_target(
          tmp_path,
          scan_copyrights=scan_copyrights,
          scan_licenses=scan_licenses,
          scan_emails=scan_emails and len(result['emails']) < MAX_EMAILS_OR_URLS,
          scan_urls=scan_urls and len(result['urls']) < MAX_EMAILS_OR_URLS,
          min_score=min_score,
          timeout=remaining,
        )

        for item in chunk_result['licenses']:
          if 'start_line' in item:
            item['start_line'] += chunk_start_offset
          key = (item.get('license_expression_spdx'), item.get('start_line'))
          existing_idx = seen_licenses.get(key)
          if existing_idx is None:
            seen_licenses[key] = len(result['licenses'])
            result['licenses'].append(item)
          else:
            existing = result['licenses'][existing_idx]
            if (item.get('score', 0), len(item.get('matched_text', ''))) > (existing.get('score', 0), len(existing.get('matched_text', ''))):
              result['licenses'][existing_idx] = item

        for item in chunk_result['copyrights']:
          if 'start' in item:
            item['start'] += chunk_start_offset
          key = (item.get('value'), item.get('start'))
          if key not in seen_copyrights:
            seen_copyrights.add(key)
            result['copyrights'].append(item)

        for item in chunk_result['holders']:
          if 'start' in item:
            item['start'] += chunk_start_offset
          key = (item.get('value'), item.get('start'))
          if key not in seen_holders:
            seen_holders.add(key)
            result['holders'].append(item)

        for item in chunk_result['emails']:
          if len(result['emails']) >= MAX_EMAILS_OR_URLS:
            break
          if 'start' in item:
            item['start'] += chunk_start_offset
          key = (item.get('value'), item.get('start'))
          if key not in seen_emails:
            seen_emails.add(key)
            result['emails'].append(item)

        for item in chunk_result['urls']:
          if len(result['urls']) >= MAX_EMAILS_OR_URLS:
            break
          if 'start' in item:
            item['start'] += chunk_start_offset
          key = (item.get('value'), item.get('start'))
          if key not in seen_urls:
            seen_urls.add(key)
            result['urls'].append(item)
      finally:
        if tmp_path and os.path.exists(tmp_path):
          os.unlink(tmp_path)

      new_newlines = sum(1 for entry in new_lines if entry.endswith(b'\n'))
      lines_read_total += new_newlines

      overlap_lines = []
      for entry in reversed(new_lines[-CHUNK_OVERLAP_LINES:]):
        if not entry.endswith(b'\n') or len(entry) > MAX_OVERLAP_LINE_BYTES:
          break
        overlap_lines.append(entry)
      overlap_lines.reverse()
      overlap_start_offset = lines_read_total - len(overlap_lines)

      del chunk_lines, new_lines
      _reclaim_memory()

  return result


def scan(line, scan_copyrights, scan_licenses, scan_emails, scan_urls, min_score, timeout=DEFAULT_TIMEOUT, max_chunk_size=DEFAULT_MAX_CHUNK_SIZE):
  """
  Processes a single file and returns the results.
  Parameters:
    line (str): A line from the file containing the list of files to scan.
    scan_copyrights (bool):
    scan_licenses (bool):
    scan_emails (bool):
    scan_urls (bool):
    min_score (int):
    timeout (int):
    max_chunk_size (int):
  """
  filepath = line.strip()

  if max_chunk_size and max_chunk_size > 0 and os.path.isfile(filepath) and os.path.getsize(filepath) > max_chunk_size:
    return _scan_large_file(
      filepath, scan_copyrights, scan_licenses, scan_emails, scan_urls,
      min_score, timeout, max_chunk_size,
    )

  result = {'file': filepath}
  result.update(_scan_target(
    filepath, scan_copyrights, scan_licenses, scan_emails, scan_urls,
    min_score, timeout=timeout,
  ))
  return result


def process_files(file_location, outputFile, scan_copyrights, scan_licenses, scan_emails, scan_urls, min_score, timeout=DEFAULT_TIMEOUT, max_chunk_size=DEFAULT_MAX_CHUNK_SIZE):
  """
  Processes the file containing the list of files to scan.
  Parameters:
    scan_copyrights (bool):
    scan_licenses (bool):
    scan_emails (bool):
    scan_urls (bool):
  """
  # Open the file containing the list of files to scan
  with open(file_location, "r") as locations:
    # Read and process each line
    with open(outputFile, "w") as json_file:
      json_file.write('[')
      first_iteration = True
      processed_count = 0
      for line in locations:
        if not line.strip():
          continue
        try:
          result = scan(
            line, scan_copyrights, scan_licenses, scan_emails, scan_urls,
            min_score, timeout=timeout, max_chunk_size=max_chunk_size,
          )

          if not first_iteration:  # Check if it's not the first result
            json_file.write(',\n')  # Add a comma to separate elements in the JSON array
          else:
            first_iteration = False

          json.dump(result, json_file)
          json_file.flush()
          processed_count += 1
          if processed_count % GC_INTERVAL_FILES == 0:
            _reclaim_memory()

        except Exception as e:
          print(f"An error occurred for file '{line.strip()}': {e}")
          continue
      json_file.write('\n]')

if __name__ == "__main__":
  parser = argparse.ArgumentParser(description="Process a file specified by its location.")
  parser.add_argument("-c", "--scan-copyrights", action="store_true", help="Scan for copyrights")
  parser.add_argument("-l", "--scan-licenses", action="store_true", help="Scan for licenses")
  parser.add_argument("-e", "--scan-emails", action="store_true", help="Scan for emails")
  parser.add_argument("-u", "--scan-urls", action="store_true", help="Scan for urls")
  parser.add_argument("-m", "--min-score", dest="min_score", type=int, default=0, help="Minimum score for a license to be included in the results")
  parser.add_argument("--timeout", dest="timeout", type=int, default=DEFAULT_TIMEOUT, help="Per file timeout in seconds (0 disables timeout)")
  parser.add_argument("--max-chunk-size", dest="max_chunk_size", type=int, default=DEFAULT_MAX_CHUNK_SIZE, help="Chunk size in bytes for large files (0 disables chunking)")
  parser.add_argument('file_location', type=str, help='Path to the file you want to process')
  parser.add_argument('outputFile', type=str, help='Path to the file you want save results to')

  args = parser.parse_args()
  scan_copyrights = args.scan_copyrights
  scan_licenses = args.scan_licenses
  scan_emails = args.scan_emails
  scan_urls = args.scan_urls
  min_score = args.min_score
  timeout = args.timeout
  max_chunk_size = args.max_chunk_size
  file_location = args.file_location
  outputFile = args.outputFile

  process_files(
    file_location, outputFile, scan_copyrights, scan_licenses, scan_emails,
    scan_urls, min_score, timeout=timeout, max_chunk_size=max_chunk_size,
  )
