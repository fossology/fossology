<?php
/*
 SPDX-FileCopyrightText: © 2024 Siemens AG
 Author:

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Util;

use Fossology\Lib\Exceptions\HttpClientException;
use GuzzleHttp\Client;
use GuzzleHttp\Exception\GuzzleException;
use GuzzleHttp\Exception\RequestException;

class HttpUtils
{
  /**
   * Build the FOSSology User-Agent string with configured version when available.
   * @param array $SysConf SysConf array
   * @return string FOSSology User-Agent string, falling back to "fossology"
   */
  public static function getUserAgent(array $SysConf = []): string
  {
    $version = '';
    if (isset($SysConf['BUILD']['VERSION']) && is_scalar($SysConf['BUILD']['VERSION'])) {
      $rawVersion = preg_replace('/[\x00-\x1F\x7F]+/', '', (string) $SysConf['BUILD']['VERSION']);
      if (is_string($rawVersion)) {
        $sanitized = preg_replace('/\s+/', '-', trim($rawVersion));
        if (is_string($sanitized)) {
          $version = $sanitized;
        }
      }
    }

    if ($version !== '' && strtolower($version) !== 'unknown') {
      return 'fossology/' . $version;
    }

    return 'fossology';
  }

  /**
   * Extract HTTP, HTTPS, and no-proxy settings from SysConf.
   * @param array $SysConf SysConf array
   * @return array Proxy configuration array
   */
  public static function getProxyConfig(array $SysConf = []): array
  {
    $proxy = [];
    if (!isset($SysConf['FOSSOLOGY']) || !is_array($SysConf['FOSSOLOGY'])) {
      return $proxy;
    }

    $fossologyConf = $SysConf['FOSSOLOGY'];
    foreach (['http_proxy' => 'http', 'https_proxy' => 'https'] as $confKey => $proxyKey) {
      if (array_key_exists($confKey, $fossologyConf) && is_scalar($fossologyConf[$confKey])) {
        $value = trim((string) $fossologyConf[$confKey]);
        if ($value !== '') {
          $proxy[$proxyKey] = $value;
        }
      }
    }

    if (array_key_exists('no_proxy', $fossologyConf) && is_scalar($fossologyConf['no_proxy'])) {
      $noProxy = array_values(array_filter(
        array_map('trim', explode(',', (string) $fossologyConf['no_proxy'])),
        'strlen'
      ));
      if (!empty($noProxy)) {
        $proxy['no'] = $noProxy;
      }
    }

    return $proxy;
  }

  /**
   * Create a preconfigured Guzzle Client.
   * @param array $SysConf SysConf array
   * @param string $baseUri Base URI of the client. Leave empty if not needed.
   * @param string $token Authentication token. Leave empty if not needed.
   * @param array $options Additional Guzzle client options (merged over defaults,
   *        while preserving default User-Agent and Bearer Authorization headers)
   * @return Client Guzzle Client configured with User-Agent, proxy, and headers
   */
  public static function getGuzzleClient(array $SysConf, string $baseUri = "", string $token = "", array $options = [])
  {
    $defaultHeaders = ['User-Agent' => self::getUserAgent($SysConf)];
    if (!empty($token)) {
      $defaultHeaders['Authorization'] = 'Bearer ' . $token;
    }

    $customHeaders = [];
    if (array_key_exists('headers', $options)) {
      if (is_array($options['headers'])) {
        foreach ($options['headers'] as $name => $value) {
          $lowerName = strtolower((string) $name);
          if ($lowerName === 'user-agent') {
            continue;
          }
          if (!empty($token) && $lowerName === 'authorization') {
            continue;
          }
          $customHeaders[$name] = $value;
        }
      }
      unset($options['headers']);
    }

    $headers = array_merge($customHeaders, $defaultHeaders);

    $config = [
      'http_errors' => false,
      'proxy' => self::getProxyConfig($SysConf),
      'headers' => $headers,
    ];
    if ($baseUri !== '') {
      $config['base_uri'] = $baseUri;
    }

    return new Client(array_merge($config, $options));
  }

  /**
   * Checks the health status of the license database by sending a GET request to a specified health endpoint.
   * Returns a boolean result indicating whether the database is reachable and healthy.
   * Implements error handling for HTTP request failures.
   *
   * @return bool True if the database health check succeeds with an HTTP 200 response, false otherwise.
   */
  public static function checkLicenseDBHealth(string $getHealth, $guzzleClient)
  {
    try {
      $response = $guzzleClient->get($getHealth);
      if ($response->getStatusCode() === 200) {
        return true;
      }
    } catch (RequestException|GuzzleException $e) {
      return false;
    }

    return false;
  }

  /**
   * Processes an HTTP response and handles it based on the status code.
   *
   * This function evaluates the HTTP response status code and performs the following:
   * - For a 200 status code, it decodes the JSON response body and validates the data.
   * - For other status codes, it throws exceptions with appropriate error messages.
   *
   * @param \Psr\Http\Message\ResponseInterface $response The HTTP response object to process.
   *
   * @return mixed Decoded JSON data from the response body if the status code is 200.
   *
   * @throws HttpClientException If the response contains errors, invalid JSON, or unexpected status codes.
   */
  public static function processHttpResponse($response)
  {
    $statusCode = $response->getStatusCode();
    switch ($statusCode) {
      case 200:
        $data = json_decode($response->getBody()->getContents());
        if ($data === null) {
          if (json_last_error() !== JSON_ERROR_NONE) {
            throw new HttpClientException("Error decoding JSON: " . json_last_error_msg());
          }
          throw new HttpClientException("No Data Found");
        }
        if (empty($data)) {
            throw new HttpClientException("There is no Data Present in the Database");
        }
        return $data;
      case 401:
        throw new HttpClientException("Unauthorized access. Please check your credentials or token.");
      case 403:
        throw new HttpClientException("Access forbidden. You may not have the necessary permissions.");
      case 404:
        throw new HttpClientException("Resource not found. The requested URL may be incorrect.");
      case 500:
        throw new HttpClientException("Internal Server Error. Please try again later.");
      default:
        throw new HttpClientException("Unexpected status code: $statusCode");
    }
  }
}
