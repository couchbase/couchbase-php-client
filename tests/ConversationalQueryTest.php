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

use Couchbase\CollectionInterface;
use Couchbase\ConversationalAskOptions;
use Couchbase\ConversationalAttachChatOptions;
use Couchbase\ConversationalBeginChatOptions;
use Couchbase\ConversationalEndOptions;
use Couchbase\ConversationalKeyspace;
use Couchbase\ConversationalMetaData;
use Couchbase\ConversationalModelCredential;
use Couchbase\ConversationalModelOptions;
use Couchbase\ConversationalOutput;
use Couchbase\ConversationalPauseOptions;
use Couchbase\ConversationalQuery;
use Couchbase\ConversationalQueryChatHandle;
use Couchbase\ConversationalQueryChatInterface;
use Couchbase\ConversationalQueryOptions;
use Couchbase\ConversationalResult;
use Couchbase\ConversationalResumeOptions;
use Couchbase\ConversationalTokenUsage;
use Couchbase\Exception\ConversationalChatCurrentlyUnavailableException;
use Couchbase\Exception\CouchbaseException;
use Couchbase\Exception\FeatureNotAvailableException;
use Couchbase\Exception\InvalidArgumentException;
use Couchbase\Exception\RateLimitedException;
use Couchbase\JsonTranscoder;
use Couchbase\MutationResult;
use Couchbase\MutationState;
use Couchbase\NoopMeter;
use Couchbase\NoopTracer;
use Couchbase\Observability\ObservabilityContext;
use Couchbase\QueryProfile;
use Couchbase\QueryScanConsistency;
use Couchbase\QueryWarning;
use PHPUnit\Framework\TestCase;

include_once __DIR__ . "/Helpers/CouchbaseTestCase.php";

class ConversationalQueryTest extends TestCase
{
    public function testExceptionClassHierarchy(): void
    {
        $this->assertTrue(is_subclass_of(ConversationalChatCurrentlyUnavailableException::class, CouchbaseException::class));
        $this->assertTrue(is_subclass_of(RateLimitedException::class, CouchbaseException::class));
    }

    public function testKeyspaceConstructionAndFromCollection(): void
    {
        $ks = new ConversationalKeyspace("travel-sample", "inventory", "hotel");
        $this->assertEquals("travel-sample", $ks->bucketName());
        $this->assertEquals("inventory", $ks->scopeName());
        $this->assertEquals("hotel", $ks->collectionName());
        $this->assertEquals(
            [
                "bucketName" => "travel-sample",
                "scopeName" => "inventory",
                "collectionName" => "hotel",
            ],
            $ks->export()
        );

        $collection = $this->createMock(CollectionInterface::class);
        $collection->method("bucketName")->willReturn("tenant.eu");
        $collection->method("scopeName")->willReturn("_default");
        $collection->method("name")->willReturn("_default");

        $fromCollection = ConversationalKeyspace::fromCollection($collection);
        $this->assertEquals("tenant.eu", $fromCollection->bucketName());
        $this->assertEquals("_default", $fromCollection->scopeName());
        $this->assertEquals("_default", $fromCollection->collectionName());
    }

    public function testModelCredentialRedaction(): void
    {
        $secret = "super_secret_credential_value";

        $capella = ConversationalModelCredential::capella("user@example.com", $secret, "org-1");
        $capellaDebug = print_r($capella, true);
        $capellaStr = (string) $capella;
        $this->assertStringNotContainsString($secret, $capellaDebug);
        $this->assertStringNotContainsString($secret, $capellaStr);
        $this->assertStringContainsString("user@example.com", $capellaDebug);
        $this->assertStringContainsString("<redacted>", $capellaDebug);

        $apiKey = ConversationalModelCredential::apiKey($secret);
        $this->assertStringNotContainsString($secret, print_r($apiKey, true));
        $this->assertStringNotContainsString($secret, (string) $apiKey);

        $store = ConversationalModelCredential::credentialStore("my-store-cred");
        $this->assertStringContainsString("my-store-cred", print_r($store, true));
        $this->assertStringContainsString("my-store-cred", (string) $store);
    }

    public function testModelOptionsAndEnclosingOptionsRedaction(): void
    {
        $secret = "secret_raw_model_value";
        $endpointUserSecret = "endpoint_user_secret";
        $endpointQuerySecret = "endpoint_query_secret";
        $endpoint = "https://user:{$endpointUserSecret}@example.invalid/v1?api_key={$endpointQuerySecret}";

        $model = ConversationalModelOptions::build()
            ->provider("openai")
            ->name("gpt-4")
            ->endpoint($endpoint)
            ->outputTokenLimit(256)
            ->moderation(false)
            ->raw("custom_secret", $secret)
            ->raw("extra", ["nested" => $secret]);

        $leaked = [$secret, $endpointUserSecret, $endpointQuerySecret, "example.invalid"];
        $modelDebug = print_r($model, true);
        $modelStr = (string) $model;
        foreach ($leaked as $value) {
            $this->assertStringNotContainsString($value, $modelDebug);
            $this->assertStringNotContainsString($value, $modelStr);
        }
        $this->assertStringContainsString("<redacted>", $modelDebug);
        $this->assertStringContainsString("custom_secret", $modelDebug);

        $unsetModel = ConversationalModelOptions::build()->provider("openai");
        $this->assertNull($unsetModel->__debugInfo()["endpoint"]);

        $queryOpts = ConversationalQueryOptions::build()
            ->model($model)
            ->credential(ConversationalModelCredential::apiKey($secret))
            ->raw("top_secret", $secret);
        foreach ($leaked as $value) {
            $this->assertStringNotContainsString($value, print_r($queryOpts, true));
            $this->assertStringNotContainsString($value, (string) $queryOpts);
        }

        $beginOpts = ConversationalBeginChatOptions::build()
            ->model($model)
            ->credential(ConversationalModelCredential::capella("u@example.com", $secret, "org"));
        foreach ($leaked as $value) {
            $this->assertStringNotContainsString($value, print_r($beginOpts, true));
            $this->assertStringNotContainsString($value, (string) $beginOpts);
        }

        $attachOpts = ConversationalAttachChatOptions::build()
            ->model($model)
            ->credential(ConversationalModelCredential::apiKey($secret));
        foreach ($leaked as $value) {
            $this->assertStringNotContainsString($value, print_r($attachOpts, true));
            $this->assertStringNotContainsString($value, (string) $attachOpts);
        }

        $askOpts = ConversationalAskOptions::build()->raw("ask_secret", $secret);
        $this->assertStringNotContainsString($secret, print_r($askOpts, true));
        $this->assertStringNotContainsString($secret, (string) $askOpts);
    }

    public function testStandaloneAutoloadingWithoutLoadingCluster(): void
    {
        $autoload = self::findAutoloadPath();
        $classes = [
            ConversationalQueryOptions::class,
            ConversationalKeyspace::class,
            ConversationalModelCredential::class,
            ConversationalModelOptions::class,
            ConversationalQueryChatHandle::class,
            ConversationalOutput::class,
            ConversationalChatCurrentlyUnavailableException::class,
            RateLimitedException::class,
        ];

        foreach ($classes as $cls) {
            $code = sprintf(
                'require %s; echo (class_exists(%s) || interface_exists(%s)) ? "OK" : "FAIL";',
                var_export($autoload, true),
                var_export($cls, true),
                var_export($cls, true)
            );
            $cmd = [PHP_BINARY, "-r", $code];
            $proc = proc_open($cmd, [1 => ["pipe", "w"], 2 => ["pipe", "w"]], $pipes);
            $this->assertIsResource($proc);
            $stdout = stream_get_contents($pipes[1]);
            $stderr = stream_get_contents($pipes[2]);
            fclose($pipes[1]);
            fclose($pipes[2]);
            $exitCode = proc_close($proc);

            $this->assertEquals(0, $exitCode, "Standalone autoload failed for {$cls}: {$stderr}");
            $this->assertEquals("OK", $stdout, "Unexpected output for {$cls}");
        }
    }

    public function testOptionsBuildersAndConsistencyMutualExclusion(): void
    {
        $state = new MutationState();
        $state->add(
            new MutationResult(
                [
                    "id" => "doc-1",
                    "cas" => "1",
                    "mutationToken" => [
                        "bucketName" => "default",
                        "partitionId" => 1,
                        "partitionUuid" => "12345",
                        "sequenceNumber" => "67",
                    ],
                ]
            )
        );

        $queryOpts = ConversationalQueryOptions::build()
            ->scanConsistency(QueryScanConsistency::REQUEST_PLUS)
            ->metrics(true)
            ->output(ConversationalOutput::JS_UDF)
            ->useKnowledge(true)
            ->scanWait(1500)
            ->useReplica(true)
            ->clientContextId("ctx-1")
            ->profile(QueryProfile::TIMINGS)
            ->timeout(5000)
            ->raw("temperature", 0.5);

        $exported = ConversationalQueryOptions::export($queryOpts);
        $this->assertEquals(QueryScanConsistency::REQUEST_PLUS, $exported["scanConsistency"]);
        $this->assertNull($exported["consistentWith"]);
        $this->assertTrue($exported["metrics"]);
        $this->assertEquals(ConversationalOutput::JS_UDF, $exported["output"]);
        $this->assertTrue($exported["useKnowledge"]);
        $this->assertEquals(1500, $exported["scanWait"]);
        $this->assertTrue($exported["useReplica"]);
        $this->assertEquals("ctx-1", $exported["clientContextId"]);
        $this->assertEquals(QueryProfile::TIMINGS, $exported["profile"]);
        $this->assertEquals(5000, $exported["timeoutMilliseconds"]);
        $this->assertEquals("0.5", $exported["raw"]["temperature"]);

        $queryOpts->consistentWith($state);
        $exported = ConversationalQueryOptions::export($queryOpts);
        $this->assertNull($exported["scanConsistency"]);
        $this->assertIsArray($exported["consistentWith"]);

        $queryOpts->scanConsistency(QueryScanConsistency::NOT_BOUNDED);
        $exported = ConversationalQueryOptions::export($queryOpts);
        $this->assertEquals(QueryScanConsistency::NOT_BOUNDED, $exported["scanConsistency"]);
        $this->assertNull($exported["consistentWith"]);

        $askOpts = ConversationalAskOptions::build()
            ->hint("be brief")
            ->execute(false)
            ->output(ConversationalOutput::FTS_SQLPP)
            ->profile(QueryProfile::PHASES)
            ->scanConsistency(QueryScanConsistency::REQUEST_PLUS)
            ->consistentWith($state);
        $askExported = ConversationalAskOptions::export($askOpts);
        $this->assertEquals("be brief", $askExported["hint"]);
        $this->assertFalse($askExported["execute"]);
        $this->assertEquals(ConversationalOutput::FTS_SQLPP, $askExported["output"]);
        $this->assertEquals(QueryProfile::PHASES, $askExported["profile"]);
        $this->assertNull($askExported["scanConsistency"]);
        $this->assertIsArray($askExported["consistentWith"]);

        $beginExported = ConversationalBeginChatOptions::export(
            ConversationalBeginChatOptions::build()
                ->inactivityTimeout(1001)
                ->useKnowledge(true)
                ->timeout(5000)
        );
        $this->assertEquals(1001, $beginExported["inactivityTimeoutMilliseconds"]);
        $this->assertTrue($beginExported["useKnowledge"]);
        $this->assertEquals(5000, $beginExported["timeoutMilliseconds"]);

        $pauseExported = ConversationalPauseOptions::export(
            ConversationalPauseOptions::build()->summarize(false)->timeout(2000)
        );
        $this->assertFalse($pauseExported["summarize"]);
        $this->assertEquals(2000, $pauseExported["timeoutMilliseconds"]);

        $resumeExported = ConversationalResumeOptions::export(
            ConversationalResumeOptions::build()->timeout(3000)
        );
        $this->assertEquals(3000, $resumeExported["timeoutMilliseconds"]);

        $endExported = ConversationalEndOptions::export(
            ConversationalEndOptions::build()->timeout(4000)
        );
        $this->assertEquals(4000, $endExported["timeoutMilliseconds"]);
    }

    public function testRawRejectsUnencodableJsonValues(): void
    {
        $this->expectException(InvalidArgumentException::class);
        ConversationalModelOptions::build()->raw("bad", NAN);
    }

    public function testChatHandleJsonRoundTripAndValidation(): void
    {
        $handle = ConversationalQueryChatHandle::fromJson(
            '{"chatId":"chat-123","owner":"node-uuid-1","unrecognized":true}'
        );
        $this->assertEquals(
            ["chatId" => "chat-123", "owner" => "node-uuid-1"],
            json_decode($handle->toJson(), true)
        );

        $paused = ConversationalQueryChatHandle::fromJson('{"chatId":"chat-456","owner":null}');
        $this->assertEquals(
            ["chatId" => "chat-456", "owner" => null],
            json_decode($paused->toJson(), true)
        );

        $invalidInputs = [
            "not json",
            "{}",
            '{"owner":"node-uuid-1"}',
            '{"chatId":"chat-123"}',
            '{"chatId":"chat-123","owner":1}',
            '{"chatId":123,"owner":null}',
            "[]",
        ];

        foreach ($invalidInputs as $bad) {
            try {
                ConversationalQueryChatHandle::fromJson($bad);
                $this->fail("Expected InvalidArgumentException for handle JSON: {$bad}");
            } catch (InvalidArgumentException $e) {
                $this->assertInstanceOf(InvalidArgumentException::class, $e);
            }
        }
    }

    public function testAttachChatLocalValidationAndSnapshotIsolation(): void
    {
        $obs = new ObservabilityContext(null, new NoopTracer(), new NoopMeter());
        $cq = new ConversationalQuery(null, $obs);
        $handle = ConversationalQueryChatHandle::fromJson('{"chatId":"chat-1","owner":"node-1"}');

        $chat = $cq->attachChat($handle);
        $this->assertInstanceOf(ConversationalQueryChatInterface::class, $chat);
        $this->assertEquals($handle->toJson(), $chat->handle()->toJson());

        $emptyId = ConversationalQueryChatHandle::fromJson('{"chatId":"","owner":null}');
        try {
            $cq->attachChat($emptyId);
            $this->fail("Expected InvalidArgumentException for empty chatId");
        } catch (InvalidArgumentException $e) {
            $this->assertInstanceOf(InvalidArgumentException::class, $e);
        }

        foreach (["cred_id", "api_key"] as $forbidden) {
            $model = ConversationalModelOptions::build()
                ->provider("openai")
                ->name("gpt-4")
                ->raw($forbidden, "v");
            try {
                $cq->attachChat($handle, ConversationalAttachChatOptions::build()->model($model));
                $this->fail("Expected InvalidArgumentException for forbidden raw key {$forbidden}");
            } catch (InvalidArgumentException $e) {
                $this->assertInstanceOf(InvalidArgumentException::class, $e);
            }
        }

        $capella = ConversationalModelCredential::capella("user@example.com", "pw-secret", "org");
        $badModels = [
            ConversationalModelOptions::build()->provider("openai")->name("gpt-4")->endpoint("https://example.invalid"),
            ConversationalModelOptions::build()->provider("openai")->name("gpt-4")->outputTokenLimit(128),
            ConversationalModelOptions::build()->provider("openai")->name("gpt-4")->moderation(false),
            ConversationalModelOptions::build()->provider("openai")->name("gpt-4")->raw("k", 1),
        ];
        foreach ($badModels as $badModel) {
            try {
                $cq->attachChat(
                    $handle,
                    ConversationalAttachChatOptions::build()->model($badModel)->credential($capella)
                );
                $this->fail("Expected InvalidArgumentException for Capella-incompatible model options");
            } catch (InvalidArgumentException $e) {
                $this->assertInstanceOf(InvalidArgumentException::class, $e);
            }
        }

        $okModel = ConversationalModelOptions::build()->provider("openai")->name("gpt-4");
        $attachOpts = ConversationalAttachChatOptions::build()->model($okModel)->credential($capella);
        $attached = $cq->attachChat($handle, $attachOpts);
        $this->assertEquals($handle->toJson(), $attached->handle()->toJson());
        $this->assertStringNotContainsString("pw-secret", print_r($attached, true));
        $this->assertStringNotContainsString("pw-secret", (string) $attached);

        // Mutating model/options after attachChat does not affect the attached chat snapshot.
        $okModel->endpoint("https://mutated.invalid");
        $this->assertEquals($handle->toJson(), $attached->handle()->toJson());

        // Empty or non-keyspace lists fail locally before reaching core.
        foreach ([[], ["not-a-keyspace"]] as $badKeyspaces) {
            try {
                $cq->query("count hotels", $badKeyspaces);
                $this->fail("Expected InvalidArgumentException for invalid keyspaces in query()");
            } catch (InvalidArgumentException $e) {
                $this->assertInstanceOf(InvalidArgumentException::class, $e);
            }
            try {
                $cq->beginChat($badKeyspaces);
                $this->fail("Expected InvalidArgumentException for invalid keyspaces in beginChat()");
            } catch (InvalidArgumentException $e) {
                $this->assertInstanceOf(InvalidArgumentException::class, $e);
            }
        }
    }

    public function testResultMetadataTokenUsageAndQueryWarning(): void
    {
        $raw = [
            "generatedStatement" => "SELECT 1 AS x",
            "rows" => ['{"x":1}', '{"x":2}'],
            "meta" => [
                "status" => "success",
                "requestId" => "req-1",
                "clientContextId" => "ctx-1",
                "profile" => '{"phase":"exec"}',
                "metrics" => [
                    "elapsedTime" => 1000,
                    "executionTime" => 900,
                    "sortCount" => 0,
                    "resultCount" => 2,
                    "resultSize" => 16,
                    "mutationCount" => 0,
                    "errorCount" => 0,
                    "warningCount" => 1,
                ],
                "warnings" => [
                    ["code" => 5000, "message" => "sample warning"],
                ],
                "requestTokens" => [
                    "promptTokens" => 10,
                    "completionTokens" => 5,
                    "totalTokens" => 15,
                ],
                "chatTokens" => [
                    "promptTokens" => 20,
                    "completionTokens" => 10,
                    "totalTokens" => 30,
                ],
                "naturalLanguageProcessingTime" => 193,
                "generatedStatementExecuted" => true,
            ],
        ];

        $result = new ConversationalResult($raw, JsonTranscoder::getInstance());

        $this->assertEquals("SELECT 1 AS x", $result->generatedStatement());
        $meta = $result->metaData();
        $this->assertEquals("success", $meta->status());
        $this->assertEquals("req-1", $meta->requestId());
        $this->assertEquals("ctx-1", $meta->clientContextId());
        $this->assertEquals(["phase" => "exec"], $meta->profile());
        $this->assertEquals(1000, $meta->metrics()["elapsedTime"]);
        $this->assertCount(1, $meta->warnings());
        $this->assertInstanceOf(QueryWarning::class, $meta->warnings()[0]);
        $this->assertEquals(5000, $meta->warnings()[0]->code());
        $this->assertSame("sample warning", $meta->warnings()[0]->message());

        $reqTokens = $meta->requestTokens();
        $this->assertInstanceOf(ConversationalTokenUsage::class, $reqTokens);
        $this->assertEquals(10, $reqTokens->promptTokens());
        $this->assertEquals(5, $reqTokens->completionTokens());
        $this->assertEquals(15, $reqTokens->totalTokens());

        $chatTokens = $meta->chatTokens();
        $this->assertInstanceOf(ConversationalTokenUsage::class, $chatTokens);
        $this->assertEquals(20, $chatTokens->promptTokens());
        $this->assertEquals(10, $chatTokens->completionTokens());
        $this->assertEquals(30, $chatTokens->totalTokens());

        $this->assertEquals(193, $meta->naturalLanguageProcessingTime());
        $this->assertTrue($meta->generatedStatementExecuted());
        $this->assertEquals([["x" => 1], ["x" => 2]], $result->rows());

        $minimalMeta = new ConversationalMetaData(
            [
                "status" => "success",
                "requestId" => "req-2",
                "clientContextId" => "ctx-2",
            ]
        );
        $this->assertNull($minimalMeta->metrics());
        $this->assertNull($minimalMeta->profile());
        $this->assertNull($minimalMeta->requestTokens());
        $this->assertNull($minimalMeta->chatTokens());
        $this->assertNull($minimalMeta->naturalLanguageProcessingTime());
        $this->assertNull($minimalMeta->generatedStatementExecuted());
        $this->assertEquals([], $minimalMeta->warnings());
    }

    private static function findAutoloadPath(): string
    {
        $candidates = [__DIR__ . "/../Couchbase/autoload.php"];
        foreach (
            array_merge(
                glob(__DIR__ . "/../couchbase-*/") ?: [],
                glob(__DIR__ . "/../couchbase-*/couchbase-*/") ?: []
            ) as $dir
        ) {
            $candidates[] = $dir . "Couchbase/autoload.php";
        }
        foreach ($candidates as $path) {
            $resolved = realpath($path);
            if ($resolved !== false && is_file($resolved)) {
                return $resolved;
            }
        }
        throw new \RuntimeException("Unable to locate Couchbase/autoload.php");
    }
}
