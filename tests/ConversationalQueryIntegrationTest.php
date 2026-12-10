<?php

/**
 * Copyright 2026-Present Couchbase, Inc.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

declare(strict_types=1);

use Couchbase\ClusterInterface;
use Couchbase\CollectionInterface;
use Couchbase\ConversationalAskOptions;
use Couchbase\ConversationalBeginChatOptions;
use Couchbase\ConversationalKeyspace;
use Couchbase\ConversationalModelCredential;
use Couchbase\ConversationalModelOptions;
use Couchbase\ConversationalPauseOptions;
use Couchbase\ConversationalQueryChatHandle;
use Couchbase\ConversationalQueryInterface;
use Couchbase\ConversationalQueryOptions;
use Couchbase\Exception\BucketNotFoundException;
use Couchbase\Exception\ConversationalChatCurrentlyUnavailableException;
use Couchbase\Exception\CouchbaseException;
use Couchbase\Exception\DocumentNotFoundException;
use Couchbase\Exception\FeatureNotAvailableException;
use Couchbase\Exception\InternalServerFailureException;
use Couchbase\Exception\InvalidArgumentException;
use Couchbase\Exception\TimeoutException;
use Couchbase\Observability\ObservabilityConstants;
use Helpers\CouchbaseObservabilityTestCase;
use Helpers\Tracing\ParentSpanRequirement;

include_once __DIR__ . "/Helpers/CouchbaseObservabilityTestCase.php";

class ConversationalQueryIntegrationTest extends CouchbaseObservabilityTestCase
{
    private ClusterInterface $cluster;
    private CollectionInterface $collection;
    private ConversationalKeyspace $keyspace;

    public function setUp(): void
    {
        parent::setUp();
        $this->skipIfCaves();
        $this->skipIfProtostellar();

        $this->tracer()->reset();
        $this->meter()->reset();
        $this->cluster = $this->connectCluster();
        $this->collection = $this->cluster->bucket(self::env()->bucketName())->defaultCollection();
        $this->keyspace = ConversationalKeyspace::fromCollection($this->collection);
    }

    public function testChatOperationsFailWhenClusterLacksCapability(): void
    {
        if ($this->clusterSupportsConversationalQuery()) {
            $this->markTestSkipped("Cluster supports conversationalQuery");
        }

        $cq = $this->cluster->conversationalQuery();
        $this->wrapException(fn() => $cq->beginChat([$this->keyspace]), FeatureNotAvailableException::class);

        $handle = ConversationalQueryChatHandle::fromJson('{"chatId":"missing-cap","owner":null}');
        $chat = $cq->attachChat($handle);

        $this->wrapException(fn() => $chat->ask("count documents"), FeatureNotAvailableException::class);
        $this->wrapException(fn() => $chat->pause(), FeatureNotAvailableException::class);
        $this->wrapException(fn() => $chat->resume(), FeatureNotAvailableException::class);
        $this->wrapException(fn() => $chat->end(), FeatureNotAvailableException::class);
    }

    public function testChatLifecycleAgainstCluster(): void
    {
        if (!$this->clusterSupportsConversationalQuery()) {
            $this->markTestSkipped("Cluster does not advertise conversationalQuery");
        }

        $cq = $this->cluster->conversationalQuery();
        $queryMetadataExisted = $this->bucketExists("QUERY_METADATA");

        $this->tracer()->reset();
        $chat = $cq->beginChat([$this->keyspace]);
        $this->assertConversationalSpanRecorded(ObservabilityConstants::OP_CONVERSATIONAL_QUERY_BEGIN_CHAT);

        try {
            $handleJson = $chat->handle()->toJson();
            $parsedHandle = json_decode($handleJson, true);
            $this->assertNotNull($parsedHandle["owner"]);

            $reattached = $cq->attachChat(ConversationalQueryChatHandle::fromJson($handleJson));

            $this->tracer()->reset();
            $pauseMeta = $reattached->pause(ConversationalPauseOptions::build()->summarize(false));
            $this->assertEquals("success", $pauseMeta->status());
            $this->assertNull(json_decode($reattached->handle()->toJson(), true)["owner"]);
            $this->assertConversationalSpanRecorded(ObservabilityConstants::OP_CONVERSATIONAL_QUERY_PAUSE);

            $err = $this->wrapException(
                fn() => $reattached->ask("while paused"),
                ConversationalChatCurrentlyUnavailableException::class
            );
            $ctx = $err->getContext();
            $this->assertIsArray($ctx);
            $this->assertEquals("ask", $ctx["operation"]);
            $this->assertNotEmpty($ctx["chatId"]);

            $this->tracer()->reset();
            $resumeMeta = $reattached->resume();
            $this->assertEquals("success", $resumeMeta->status());
            $this->assertNotNull(json_decode($reattached->handle()->toJson(), true)["owner"]);
            $this->assertConversationalSpanRecorded(ObservabilityConstants::OP_CONVERSATIONAL_QUERY_RESUME);

            $this->tracer()->reset();
            $endMeta = $reattached->end();
            $this->assertEquals("success", $endMeta->status());
            $this->assertConversationalSpanRecorded(ObservabilityConstants::OP_CONVERSATIONAL_QUERY_END);
            $chat = null;

            $this->wrapException(fn() => $reattached->handle(), InvalidArgumentException::class);
            $this->wrapException(fn() => $reattached->ask("after end"), InvalidArgumentException::class);
            $this->wrapException(fn() => $reattached->pause(), InvalidArgumentException::class);
            $this->wrapException(fn() => $reattached->resume(), InvalidArgumentException::class);
            $this->wrapException(fn() => $reattached->end(), InvalidArgumentException::class);
        } finally {
            if ($chat !== null) {
                try {
                    $chat->end();
                } catch (\Throwable $ignored) {
                }
            }
            if (!$queryMetadataExisted) {
                $this->dropBucketIfPresent("QUERY_METADATA");
            }
        }
    }

    public function testOneShotAndAskWithMockLlm(): void
    {
        if (!$this->clusterSupportsConversationalQuery()) {
            $this->markTestSkipped("Cluster does not advertise conversationalQuery");
        }

        $sql = "SELECT 42 AS answer";
        $externalEndpoint = getenv("TEST_MOCK_LLM_ENDPOINT") ?: null;
        $mockProc = null;

        if ($externalEndpoint !== null) {
            $endpoint = $externalEndpoint;
            $parts = parse_url($endpoint);
            $portPart = isset($parts["port"]) ? ":" . $parts["port"] : "";
            $baseUrl = sprintf("%s://%s%s/", $parts["scheme"], $parts["host"], $portPart);
        } else {
            $mockHost = getenv("TEST_MOCK_LLM_HOST") ?: $this->localHostForCluster();
            [$mockProc, $port] = $this->startMockLlmServer($sql);
            $baseUrl = sprintf("http://%s:%d/", $mockHost, $port);
            $endpoint = $baseUrl . "v1/chat/completions";
        }

        $docId = $this->uniqueId("cq_sample");
        $this->collection->upsert($docId, ["name" => "php-cq-test"]);
        $reachable = true;

        try {
            $this->withCurlAllowlist(
                $baseUrl,
                function () use ($sql, $endpoint, $externalEndpoint, &$reachable) {
                    $model = ConversationalModelOptions::build()
                        ->provider("openai")
                        ->name("mock-model")
                        ->endpoint($endpoint)
                        ->moderation(false);
                    $credential = ConversationalModelCredential::apiKey("test-api-key");
                    $cq = $this->cluster->conversationalQuery();

                    if (!$this->waitForMockLlm($cq, $model, $credential)) {
                        if ($externalEndpoint !== null) {
                            $this->fail("Mock LLM endpoint {$endpoint} is not reachable by the cluster");
                        }
                        $reachable = false;
                        return;
                    }

                    // One-shot executed query
                    $this->tracer()->reset();
                    $res = $cq->query(
                        "return 42",
                        [$this->keyspace],
                        ConversationalQueryOptions::build()
                            ->model($model)
                            ->credential($credential)
                            ->metrics(true)
                    );

                    $this->assertEquals($sql, $res->generatedStatement());
                    $this->assertEquals([["answer" => 42]], $res->rows());
                    $this->assertTrue($res->metaData()->generatedStatementExecuted());
                    $this->assertNotNull($res->metaData()->requestTokens());
                    $this->assertNotNull($res->metaData()->naturalLanguageProcessingTime());
                    $this->assertGreaterThanOrEqual(0, $res->metaData()->naturalLanguageProcessingTime());
                    $this->assertConversationalSpanRecorded(ObservabilityConstants::OP_CONVERSATIONAL_QUERY);

                    // One-shot with execute=false
                    $noExec = $cq->query(
                        "return 42",
                        [$this->keyspace],
                        ConversationalQueryOptions::build()
                            ->model($model)
                            ->credential($credential)
                            ->execute(false)
                            ->metrics(true)
                    );

                    $this->assertEquals($sql, $noExec->generatedStatement());
                    $this->assertSame([], $noExec->rows());
                    $this->assertFalse($noExec->metaData()->generatedStatementExecuted());

                    // Chat ask with model and credential
                    $chat = $cq->beginChat(
                        [$this->keyspace],
                        ConversationalBeginChatOptions::build()
                            ->model($model)
                            ->credential($credential)
                    );
                    try {
                        $this->tracer()->reset();
                        $askRes = $chat->ask("return 42", ConversationalAskOptions::build()->metrics(true));

                        $this->assertEquals($sql, $askRes->generatedStatement());
                        $this->assertEquals([["answer" => 42]], $askRes->rows());
                        $this->assertTrue($askRes->metaData()->generatedStatementExecuted());
                        $this->assertNotNull($askRes->metaData()->requestTokens());
                        $this->assertConversationalSpanRecorded(ObservabilityConstants::OP_CONVERSATIONAL_QUERY_ASK);
                    } finally {
                        try {
                            $chat->end();
                        } catch (\Throwable $ignored) {
                        }
                    }
                }
            );
        } finally {
            try {
                $this->collection->remove($docId);
            } catch (DocumentNotFoundException $ignored) {
            }
            if ($mockProc !== null) {
                $this->stopMockLlmServer($mockProc);
            }
        }

        if (!$reachable) {
            $this->markTestSkipped("Cluster cannot reach local mock LLM at {$endpoint}");
        }
    }

    private function assertConversationalSpanRecorded(string $expectedName): void
    {
        $opSpans = $this->tracer()->getSpans($expectedName, ParentSpanRequirement::ROOT);
        $this->assertNotEmpty($opSpans, "Expected span {$expectedName}");
        $opSpan = $opSpans[0];

        $this->assertHttpOperationSpan(
            $opSpan,
            $expectedName,
            ObservabilityConstants::ATTR_VALUE_SERVICE_QUERY
        );

        foreach ($this->tracer()->getSpans() as $span) {
            $this->assertSpanNotHasTag($span, ObservabilityConstants::ATTR_QUERY_STATEMENT);
            $this->assertSpanNotHasTag($span, "db.statement");
        }
    }

    private function managementBaseUrl(): string
    {
        $conn = self::env()->connectionString();
        $parsed = parse_url($conn);
        $host = $parsed["host"] ?? "127.0.0.1";
        if (str_contains($host, ",")) {
            $host = explode(",", $host)[0];
        }
        $scheme = ($parsed["scheme"] ?? "couchbase") === "couchbases" ? "https" : "http";
        $port = $scheme === "https" ? 18091 : 8091;
        return sprintf("%s://%s:%d", $scheme, $host, $port);
    }

    private function localHostForCluster(): string
    {
        $parsed = parse_url($this->managementBaseUrl());
        $sock = @stream_socket_client(
            sprintf("tcp://%s:%d", $parsed["host"], $parsed["port"]),
            $errno,
            $errstr,
            2
        );
        if (is_resource($sock)) {
            $localName = stream_socket_get_name($sock, false);
            fclose($sock);
            if (is_string($localName)) {
                $pos = strrpos($localName, ":");
                if ($pos !== false) {
                    return substr($localName, 0, $pos);
                }
            }
        }
        return "127.0.0.1";
    }

    private function httpRequest(string $method, string $path, ?string $body = null): array
    {
        $url = $this->managementBaseUrl() . $path;
        $auth = base64_encode(self::env()->username() . ":" . self::env()->password());
        $headers = ["Authorization: Basic {$auth}"];
        if ($body !== null) {
            $headers[] = "Content-Type: application/json";
        }
        $opts = [
            "http" => [
                "method" => $method,
                "header" => implode("\r\n", $headers) . "\r\n",
                "content" => $body ?? "",
                "ignore_errors" => true,
                "timeout" => 10,
            ],
            "ssl" => [
                "verify_peer" => false,
                "verify_peer_name" => false,
            ],
        ];
        $context = stream_context_create($opts);
        $response = @file_get_contents($url, false, $context);
        $status = 0;
        if (isset($http_response_header[0]) && preg_match('{HTTP/\S*\s(\d{3})}', $http_response_header[0], $m)) {
            $status = (int) $m[1];
        }
        return [$status, is_string($response) ? $response : ""];
    }

    private function nodeServicesInfo(): ?array
    {
        [$status, $body] = $this->httpRequest("GET", "/pools/default/nodeServices");
        if ($status < 200 || $status >= 300) {
            return null;
        }
        $decoded = json_decode($body, true);
        return is_array($decoded) ? $decoded : null;
    }

    private function queryNodeCount(): int
    {
        $info = $this->nodeServicesInfo();
        if ($info === null || !isset($info["nodesExt"]) || !is_array($info["nodesExt"])) {
            return 1;
        }
        $count = 0;
        foreach ($info["nodesExt"] as $node) {
            if (isset($node["services"]["n1ql"]) || isset($node["services"]["n1qlSSL"])) {
                $count++;
            }
        }
        return $count > 0 ? $count : 1;
    }

    private function clusterSupportsConversationalQuery(): bool
    {
        $info = $this->nodeServicesInfo();
        $caps = $info["clusterCapabilities"]["n1ql"] ?? null;
        return is_array($caps) && in_array("conversationalQuery", $caps, true);
    }

    private function bucketExists(string $bucketName): bool
    {
        try {
            $this->cluster->buckets()->getBucket($bucketName);
            return true;
        } catch (BucketNotFoundException $e) {
            return false;
        }
    }

    private function dropBucketIfPresent(string $bucketName): void
    {
        try {
            $this->cluster->buckets()->dropBucket($bucketName);
        } catch (BucketNotFoundException $ignored) {
        }
    }

    private function withCurlAllowlist(string $url, callable $fn): void
    {
        [$status, $body] = $this->httpRequest("GET", "/settings/querySettings/curlWhitelist");
        if ($status < 200 || $status >= 300) {
            throw new RuntimeException("Failed to read curlWhitelist: HTTP {$status} {$body}");
        }
        $original = json_decode($body, true);
        $updated = $original;
        $allowed = is_array($original["allowed_urls"] ?? null) ? $original["allowed_urls"] : [];
        if (!in_array($url, $allowed, true)) {
            $allowed[] = $url;
        }
        $updated["allowed_urls"] = $allowed;

        $this->postAllowlist($updated);
        try {
            $fn();
        } finally {
            $this->postAllowlist($original);
        }
    }

    private function postAllowlist(array $payload): void
    {
        [$status, $body] = $this->httpRequest(
            "POST",
            "/settings/querySettings/curlWhitelist",
            json_encode($payload)
        );
        if ($status < 200 || $status >= 300) {
            throw new RuntimeException("Failed to update curlWhitelist: HTTP {$status} {$body}");
        }
    }

    private function waitForMockLlm(
        ConversationalQueryInterface $cq,
        ConversationalModelOptions $model,
        ConversationalModelCredential $credential
    ): bool
    {
        $deadline = microtime(true) + 20.0;
        $needed = 2 * $this->queryNodeCount();

        while (true) {
            try {
                for ($i = 0; $i < $needed; $i++) {
                    $cq->query(
                        "warm up",
                        [$this->keyspace],
                        ConversationalQueryOptions::build()
                            ->model($model)
                            ->credential($credential)
                            ->timeout(5000)
                    );
                }
                return true;
            } catch (TimeoutException | InternalServerFailureException $e) {
                if (microtime(true) >= $deadline) {
                    if ($this->isEndpointUnreachableError($e)) {
                        return false;
                    }
                    throw $e;
                }
                usleep(500_000);
            }
        }
    }

    private function isEndpointUnreachableError(CouchbaseException $error): bool
    {
        if ($error instanceof TimeoutException) {
            return true;
        }
        $haystack = $error->getMessage() . " " . json_encode($error->getContext());
        return (bool) preg_match('/dial tcp|connection refused|no route to host|i\/o timeout/i', $haystack);
    }

    private function startMockLlmServer(string $sqlStatement): array
    {
        $serverCode = <<<'PHP'
$sql = $argv[1];
$server = stream_socket_server("tcp://0.0.0.0:0", $errno, $errstr);
if (!$server) {
    fwrite(STDERR, "bind failed: $errstr\n");
    exit(1);
}
$name = stream_socket_get_name($server, false);
$port = substr($name, strrpos($name, ":") + 1);
fwrite(STDOUT, $port . "\n");
fflush(STDOUT);

$body = json_encode([
    "id" => "chatcmpl-php-test",
    "object" => "chat.completion",
    "created" => 0,
    "model" => "mock-model",
    "choices" => [
        [
            "index" => 0,
            "message" => ["role" => "assistant", "content" => "```sql\n" . $sql . "\n```"],
            "finish_reason" => "stop",
        ],
    ],
    "usage" => ["prompt_tokens" => 11, "completion_tokens" => 7, "total_tokens" => 18],
]);
$response = "HTTP/1.1 200 OK\r\n"
    . "Content-Type: application/json\r\n"
    . "Connection: close\r\n"
    . "Content-Length: " . strlen($body) . "\r\n\r\n"
    . $body;

while ($conn = @stream_socket_accept($server, -1)) {
    $headers = "";
    while (($line = fgets($conn)) !== false) {
        $headers .= $line;
        if ($line === "\r\n") {
            break;
        }
    }
    if (preg_match('/^Content-Length:\s*(\d+)/mi', $headers, $m)) {
        $remaining = (int) $m[1];
        while ($remaining > 0 && !feof($conn)) {
            $chunk = fread($conn, $remaining);
            if ($chunk === false || $chunk === "") {
                break;
            }
            $remaining -= strlen($chunk);
        }
    }
    fwrite($conn, $response);
    fclose($conn);
}
PHP;

        $descriptors = [
            0 => ["pipe", "r"],
            1 => ["pipe", "w"],
            2 => ["pipe", "w"],
        ];
        $proc = proc_open([PHP_BINARY, "-r", $serverCode, "--", $sqlStatement], $descriptors, $pipes);
        if (!is_resource($proc)) {
            throw new RuntimeException("Unable to start mock LLM server subprocess");
        }
        fclose($pipes[0]);
        stream_set_timeout($pipes[1], 5);
        $portLine = fgets($pipes[1]);
        if ($portLine === false || trim($portLine) === "") {
            $err = stream_get_contents($pipes[2]);
            fclose($pipes[1]);
            fclose($pipes[2]);
            proc_terminate($proc);
            proc_close($proc);
            throw new RuntimeException("Mock LLM server failed to report port: {$err}");
        }
        return [["proc" => $proc, "pipes" => [$pipes[1], $pipes[2]]], (int) trim($portLine)];
    }

    private function stopMockLlmServer(array $handle): void
    {
        proc_terminate($handle["proc"]);
        foreach ($handle["pipes"] as $pipe) {
            if (is_resource($pipe)) {
                fclose($pipe);
            }
        }
        proc_close($handle["proc"]);
    }
}
