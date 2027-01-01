<?php
/*
 SPDX-FileCopyrightText: © 2026 Fossology contributors

 SPDX-License-Identifier: GPL-2.0-only
*/

namespace Fossology\Lib\Util;

use GuzzleHttp\Exception\ClientException;
use GuzzleHttp\Handler\MockHandler;
use GuzzleHttp\HandlerStack;
use GuzzleHttp\Middleware;
use GuzzleHttp\Psr7\Response;
use League\OAuth2\Client\Provider\GenericProvider;
use PHPUnit\Framework\TestCase;

class HttpUtilsTest extends TestCase
{
  public function testGetUserAgentDefaultsWithoutSysConf() : void
  {
    $this->assertSame('fossology', HttpUtils::getUserAgent([]));
  }

  public function testGetUserAgentIgnoresUnknownBlankAndMalformedVersions() : void
  {
    $this->assertSame('fossology', HttpUtils::getUserAgent([
      'BUILD' => ['VERSION' => 'unknown']
    ]));
    $this->assertSame('fossology', HttpUtils::getUserAgent([
      'BUILD' => ['VERSION' => 'UNKNOWN']
    ]));
    $this->assertSame('fossology', HttpUtils::getUserAgent([
      'BUILD' => ['VERSION' => "  \r\n "]
    ]));
    $this->assertSame('fossology', HttpUtils::getUserAgent([
      'BUILD' => ['VERSION' => ['invalid']]
    ]));
  }

  public function testGetUserAgentIncludesSanitizedVersionAndExcludesEmail() : void
  {
    $this->assertSame('fossology/4.4.0', HttpUtils::getUserAgent([
      'BUILD' => ['VERSION' => " 4.4.0\r\n "]
    ]));
    $this->assertSame('fossology/4.4.0-beta', HttpUtils::getUserAgent([
      'BUILD' => ['VERSION' => '4.4.0   beta']
    ]));
    $this->assertSame(
      'fossology/4.4.0',
      HttpUtils::getUserAgent([
        'BUILD' => ['VERSION' => '4.4.0'],
        'SYSCONFIG' => ['SupportEmailAddr' => 'admin@example.org']
      ])
    );
  }

  public function testGetProxyConfigExtractsHttpHttpsAndNoProxy() : void
  {
    $this->assertSame(
      [
        'http' => 'http://proxy:8080',
        'https' => 'https://proxy:8443',
        'no' => ['localhost', '127.0.0.1']
      ],
      HttpUtils::getProxyConfig([
        'FOSSOLOGY' => [
          'http_proxy' => ' http://proxy:8080 ',
          'https_proxy' => ' https://proxy:8443 ',
          'no_proxy' => 'localhost, 127.0.0.1'
        ]
      ])
    );
  }

  public function testGetProxyConfigHandlesMissingMalformedAndWhitespaceValues() : void
  {
    $this->assertSame([], HttpUtils::getProxyConfig([]));
    $this->assertSame([], HttpUtils::getProxyConfig([
      'FOSSOLOGY' => 'invalid'
    ]));
    $this->assertSame(
      [
        'https' => 'https://proxy:8443',
        'no' => ['localhost', '127.0.0.1', '.internal']
      ],
      HttpUtils::getProxyConfig([
        'FOSSOLOGY' => [
          'http_proxy' => '   ',
          'https_proxy' => ' https://proxy:8443 ',
          'no_proxy' => 'localhost, 127.0.0.1, , .internal'
        ]
      ])
    );
  }

  public function testGetGuzzleClientPreservesDefaultsWithCustomHeadersAndOptions() : void
  {
    $history = [];
    $stack = HandlerStack::create(new MockHandler([new Response(200, [], 'ok')]));
    $stack->push(Middleware::history($history));

    $sysConf = [
      'BUILD' => ['VERSION' => '4.4.0'],
      'FOSSOLOGY' => [
        'http_proxy' => 'http://proxy:8080',
        'no_proxy' => 'localhost, 127.0.0.1'
      ]
    ];

    $client = HttpUtils::getGuzzleClient(
      $sysConf,
      'https://example.org/api/',
      'secret-token',
      [
        'handler' => $stack,
        'timeout' => 42,
        'headers' => [
          'User-Agent' => 'override-attempt',
          'user-agent' => 'lowercase-override',
          'Authorization' => 'Basic invalid',
          'authorization' => 'Basic lower',
          'X-Custom' => 'custom-value'
        ]
      ]
    );
    $response = $client->get('v1/items', ['headers' => ['Accept' => 'application/json']]);

    $this->assertSame(200, $response->getStatusCode());
    $this->assertCount(1, $history);
    $request = $history[0]['request'];
    $this->assertSame('fossology/4.4.0', $request->getHeaderLine('User-Agent'));
    $this->assertSame('Bearer secret-token', $request->getHeaderLine('Authorization'));
    $this->assertSame('custom-value', $request->getHeaderLine('X-Custom'));
    $this->assertSame('application/json', $request->getHeaderLine('Accept'));
    $this->assertSame('https://example.org/api/v1/items', (string) $request->getUri());
    $this->assertSame(
      ['http' => 'http://proxy:8080', 'no' => ['localhost', '127.0.0.1']],
      $history[0]['options']['proxy']
    );
    $this->assertSame(42, $history[0]['options']['timeout']);
    $this->assertFalse($history[0]['options']['http_errors']);
  }

  public function testGetGuzzleClientWithoutBaseUriAndWithHttpErrorsOverride() : void
  {
    $history = [];
    $stack = HandlerStack::create(new MockHandler([new Response(404)]));
    $stack->push(Middleware::history($history));

    $client = HttpUtils::getGuzzleClient([], '', '', [
      'handler' => $stack,
      'http_errors' => true,
      'headers' => ['Authorization' => 'Basic allowed-without-token']
    ]);

    try {
      $client->get('https://example.org/missing');
      $this->fail('Expected ClientException when http_errors is enabled');
    } catch (ClientException $e) {
      $this->assertSame(404, $e->getResponse()->getStatusCode());
    }

    $this->assertCount(1, $history);
    $this->assertSame('fossology', $history[0]['request']->getHeaderLine('User-Agent'));
    $this->assertSame(
      'Basic allowed-without-token',
      $history[0]['request']->getHeaderLine('Authorization')
    );
    $this->assertSame([], $history[0]['options']['proxy']);
  }

  public function testGetGuzzleClientIgnoresMalformedNonArrayHeadersAndKeepsOptions() : void
  {
    $history = [];
    $stack = HandlerStack::create(new MockHandler([new Response(200, [], 'ok')]));
    $stack->push(Middleware::history($history));

    $client = HttpUtils::getGuzzleClient(
      ['BUILD' => ['VERSION' => '4.4.0']],
      '',
      'secret-token',
      [
        'handler' => $stack,
        'timeout' => 15,
        'connect_timeout' => 5,
        'headers' => 'not-an-array'
      ]
    );
    $response = $client->get('https://example.org/status', [
      'headers' => ['Accept' => 'application/json']
    ]);

    $this->assertSame(200, $response->getStatusCode());
    $this->assertCount(1, $history);
    $request = $history[0]['request'];
    $this->assertSame('fossology/4.4.0', $request->getHeaderLine('User-Agent'));
    $this->assertSame('Bearer secret-token', $request->getHeaderLine('Authorization'));
    $this->assertSame('application/json', $request->getHeaderLine('Accept'));
    $this->assertSame(15, $history[0]['options']['timeout']);
    $this->assertSame(5, $history[0]['options']['connect_timeout']);
  }

  public function testCheckLicenseDBHealth() : void
  {
    $stack = HandlerStack::create(new MockHandler([
      new Response(200),
      new Response(500)
    ]));
    $client = HttpUtils::getGuzzleClient([], '', '', ['handler' => $stack]);

    $this->assertTrue(HttpUtils::checkLicenseDBHealth('https://example.org/health', $client));
    $this->assertFalse(HttpUtils::checkLicenseDBHealth('https://example.org/health', $client));
  }

  public function testGenericProviderUsesHttpUtilsClientForOAuthRequests() : void
  {
    $history = [];
    $stack = HandlerStack::create(new MockHandler([
      new Response(200, ['Content-Type' => 'application/json'], json_encode([
        'access_token' => 'oauth-token',
        'token_type' => 'Bearer'
      ])),
      new Response(200, ['Content-Type' => 'application/json'], json_encode([
        'id' => 'user@example.org'
      ]))
    ]));
    $stack->push(Middleware::history($history));

    $sysConf = [
      'BUILD' => ['VERSION' => '4.4.0'],
      'FOSSOLOGY' => [
        'http_proxy' => 'http://proxy:8080',
        'no_proxy' => 'localhost'
      ]
    ];

    $provider = new GenericProvider([
      'clientId' => 'client-id',
      'clientSecret' => 'client-secret',
      'redirectUri' => 'https://fossology.example.org/repo/',
      'urlAuthorize' => 'https://idp.example.org/auth',
      'urlAccessToken' => 'https://idp.example.org/token',
      'urlResourceOwnerDetails' => 'https://idp.example.org/userinfo'
    ], [
      'httpClient' => HttpUtils::getGuzzleClient(
        $sysConf,
        '',
        '',
        ['http_errors' => true, 'handler' => $stack]
      )
    ]);

    $accessToken = $provider->getAccessToken('authorization_code', ['code' => 'auth-code']);
    $resourceOwner = $provider->getResourceOwner($accessToken);

    $this->assertSame('user@example.org', $resourceOwner->getId());
    $this->assertCount(2, $history);
    foreach ($history as $entry) {
      $this->assertSame('fossology/4.4.0', $entry['request']->getHeaderLine('User-Agent'));
      $this->assertSame(
        ['http' => 'http://proxy:8080', 'no' => ['localhost']],
        $entry['options']['proxy']
      );
    }
  }
}
