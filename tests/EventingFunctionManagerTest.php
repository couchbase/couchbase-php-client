<?php

/**
 * Copyright 2014-Present Couchbase, Inc.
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

use Couchbase\Exception\BucketNotFoundException;
use Couchbase\Exception\CouchbaseException;
use Couchbase\Exception\EventingFunctionCompilationFailureException;
use Couchbase\Exception\EventingFunctionDeployedException;
use Couchbase\Exception\EventingFunctionIdenticalKeyspaceException;
use Couchbase\Exception\EventingFunctionNotDeployedException;
use Couchbase\Exception\EventingFunctionNotFoundException;
use Couchbase\Exception\EventingFunctionPausedException;
use Couchbase\Exception\InvalidArgumentException;
use Couchbase\Management\BucketSettings;
use Couchbase\Management\EventingFunction;
use Couchbase\Management\EventingFunctionBucketAccess;
use Couchbase\Management\EventingFunctionBucketBinding;
use Couchbase\Management\EventingFunctionConstantBinding;
use Couchbase\Management\EventingFunctionDeploymentStatus;
use Couchbase\Management\EventingFunctionKeyspace;
use Couchbase\Management\EventingFunctionManagerInterface;
use Couchbase\Management\EventingFunctionProcessingStatus;
use Couchbase\Management\EventingFunctionSettings;
use Couchbase\Management\EventingFunctionState;
use Couchbase\Management\EventingFunctionStatus;
use Couchbase\Management\EventingFunctionUrlAuthBasic;
use Couchbase\Management\EventingFunctionUrlAuthBearer;
use Couchbase\Management\EventingFunctionUrlAuthDigest;
use Couchbase\Management\EventingFunctionUrlBinding;
use Couchbase\Management\EventingFunctionUrlNoAuth;
use Couchbase\Management\ScopeEventingFunctionManagerInterface;
use Couchbase\ServiceType;

include_once __DIR__ . "/Helpers/CouchbaseTestCase.php";

class EventingFunctionManagerTest extends Helpers\CouchbaseTestCase
{
    private const VALID_SOURCE_CODE = <<<'JS'
function OnUpdate(doc, meta) {
    log("Doc created/updated", meta.id);
}

function OnDelete(meta, options) {
    log("Doc deleted/expired", meta.id);
}
JS;

    private function skipIfNoEventing(): void
    {
        $this->skipIfCaves();
        $this->skipIfProtostellar();
        $this->skipIfUnsupported($this->version()->supportsEventingFunctions());

        $cluster = $this->connectCluster();
        $ping = $cluster->ping([ServiceType::EVENTING]);
        if (empty($ping['services']['eventing'])) {
            $this->markTestSkipped("Eventing service is not available on this cluster");
        }
    }

    private function createMetadataBucket(): string
    {
        $bucketName = $this->uniqueId("evtmeta");
        $buckets = $this->connectCluster()->buckets();
        $buckets->createBucket(BucketSettings::build($bucketName)->setRamQuotaMb(256));
        $this->waitUntilBucketReady($bucketName);
        return $bucketName;
    }

    private function dropBucketQuietly(string $bucketName): void
    {
        try {
            $this->connectCluster()->buckets()->dropBucket($bucketName);
        } catch (CouchbaseException $ex) {
        }
    }

    private function eventingNodeCount(
        EventingFunctionManagerInterface|ScopeEventingFunctionManagerInterface $manager
    ): int
    {
        return max(1, $manager->functionsStatus()->numEventingNodes());
    }

    private function waitForFunctionPresent(
        EventingFunctionManagerInterface|ScopeEventingFunctionManagerInterface $manager,
        string $name
    ): EventingFunction
    {
        $nodes = $this->eventingNodeCount($manager);
        return $this->retryFor(
            30,
            500,
            function () use ($manager, $name, $nodes): EventingFunction {
                $fetched = null;
                for ($i = 0; $i < $nodes; $i++) {
                    $fetched = $manager->getFunction($name);
                }
                for ($i = 0; $i < $nodes; $i++) {
                    $names = array_map(
                        fn (EventingFunction $fn) => $fn->name(),
                        $manager->getAllFunctions()
                    );
                    if (!in_array($name, $names, true)) {
                        throw new RuntimeException("Function '$name' not yet visible in getAllFunctions()");
                    }
                }
                return $fetched;
            }
        );
    }

    private function waitForFunctionAbsent(
        EventingFunctionManagerInterface|ScopeEventingFunctionManagerInterface $manager,
        string $name
    ): void
    {
        $nodes = $this->eventingNodeCount($manager);
        $this->retryFor(
            30,
            500,
            function () use ($manager, $name, $nodes): bool {
                for ($i = 0; $i < $nodes; $i++) {
                    try {
                        $manager->getFunction($name);
                    } catch (EventingFunctionNotFoundException $ex) {
                        continue;
                    }
                    throw new RuntimeException("Function '$name' still exists after drop");
                }
                return true;
            }
        );
    }

    private function findFunctionState(
        EventingFunctionManagerInterface|ScopeEventingFunctionManagerInterface $manager,
        string $name
    ): ?EventingFunctionState
    {
        $status = $manager->functionsStatus();
        foreach ($status->functions() as $fn) {
            if ($fn->name() === $name) {
                return $fn;
            }
        }
        return null;
    }

    private function waitForFunctionStatus(
        EventingFunctionManagerInterface|ScopeEventingFunctionManagerInterface $manager,
        string $name,
        string $expectedStatus,
        int $timeoutSeconds = 180
    ): EventingFunctionState
    {
        $deadline = time() + $timeoutSeconds;
        $lastStatus = null;
        while (time() <= $deadline) {
            $state = $this->findFunctionState($manager, $name);
            if ($state !== null) {
                $lastStatus = $state->status();
                if ($lastStatus === $expectedStatus) {
                    return $state;
                }
            }
            usleep(500_000);
        }
        $this->fail(
            sprintf(
                "Timed out waiting for function '%s' to reach status '%s' (last status: %s)",
                $name,
                $expectedStatus,
                $lastStatus ?? 'absent'
            )
        );
    }

    private function cleanupFunction(
        EventingFunctionManagerInterface|ScopeEventingFunctionManagerInterface $manager,
        string $name
    ): void
    {
        $deadline = time() + 180;
        while (time() <= $deadline) {
            try {
                $manager->dropFunction($name);
                return;
            } catch (EventingFunctionNotFoundException $ex) {
                return;
            } catch (EventingFunctionNotDeployedException $ex) {
                if ($this->version()->isCheshireCat()) {
                    return;
                }
                usleep(500_000);
            } catch (EventingFunctionDeployedException $ex) {
                try {
                    $manager->undeployFunction($name);
                } catch (CouchbaseException $inner) {
                }
                usleep(1_000_000);
            } catch (CouchbaseException $ex) {
                usleep(1_000_000);
            }
        }
    }

    public function testClusterEventingFunctionErrorCases()
    {
        $this->skipIfNoEventing();

        $manager = $this->connectCluster()->eventingFunctions();
        $missingName = $this->uniqueId("missing");
        $sourceBucket = self::env()->bucketName();

        $this->wrapException(
            function () use ($manager, $missingName) {
                $manager->getFunction($missingName);
            },
            EventingFunctionNotFoundException::class
        );

        $expectedDropMissing = $this->version()->isCheshireCat()
            ? EventingFunctionNotDeployedException::class
            : EventingFunctionNotFoundException::class;
        $this->wrapException(
            function () use ($manager, $missingName) {
                $manager->dropFunction($missingName);
            },
            $expectedDropMissing
        );

        $expectedSameKeyspace = $this->version()->major() >= 8
            ? InvalidArgumentException::class
            : EventingFunctionIdenticalKeyspaceException::class;
        $this->wrapException(
            function () use ($manager, $sourceBucket) {
                $fn = EventingFunction::build(
                    $this->uniqueId("sameks"),
                    self::VALID_SOURCE_CODE,
                    EventingFunctionKeyspace::build($sourceBucket),
                    EventingFunctionKeyspace::build($sourceBucket)
                );
                $manager->upsertFunction($fn);
            },
            $expectedSameKeyspace
        );

        $missingBucketFnName = $this->uniqueId("nobucket");
        try {
            $this->wrapException(
                function () use ($manager, $missingBucketFnName, $sourceBucket) {
                    $fn = EventingFunction::build(
                        $missingBucketFnName,
                        self::VALID_SOURCE_CODE,
                        EventingFunctionKeyspace::build($this->uniqueId("missing_bucket")),
                        EventingFunctionKeyspace::build($sourceBucket)
                    );
                    $manager->upsertFunction($fn);
                    $this->waitForFunctionPresent($manager, $missingBucketFnName);
                    $manager->deployFunction($missingBucketFnName);
                },
                BucketNotFoundException::class
            );
        } finally {
            $this->cleanupFunction($manager, $missingBucketFnName);
        }

        $metaBucket = $this->createMetadataBucket();
        try {
            $this->wrapException(
                function () use ($manager, $metaBucket, $sourceBucket) {
                    $fn = EventingFunction::build(
                        $this->uniqueId("badjs"),
                        "function OnUpdate(doc, meta) { this is not valid javascript !!!",
                        EventingFunctionKeyspace::build($metaBucket),
                        EventingFunctionKeyspace::build($sourceBucket)
                    );
                    $manager->upsertFunction($fn);
                },
                EventingFunctionCompilationFailureException::class
            );
        } finally {
            $this->dropBucketQuietly($metaBucket);
        }
    }

    private function runLifecycle(
        EventingFunctionManagerInterface|ScopeEventingFunctionManagerInterface $manager
    ): void
    {
        $functionName = $this->uniqueId("evtfn");
        $sourceBucket = self::env()->bucketName();
        $metaBucket = $this->createMetadataBucket();

        try {
            $settings = EventingFunctionSettings::build()
                ->setDescription("PHP SDK eventing lifecycle test")
                ->setHandlerHeaders(["// generated by Couchbase PHP SDK"]);

            $function = EventingFunction::build(
                $functionName,
                self::VALID_SOURCE_CODE,
                EventingFunctionKeyspace::build($metaBucket),
                EventingFunctionKeyspace::build($sourceBucket),
                $settings
            )
                ->addConstantBinding(EventingFunctionConstantBinding::build("PI", "3.14"))
                ->addBucketBinding(
                    EventingFunctionBucketBinding::build(
                        "data",
                        EventingFunctionKeyspace::build($sourceBucket),
                        EventingFunctionBucketAccess::READ_WRITE
                    )
                )
                ->addUrlBinding(
                    EventingFunctionUrlBinding::build(
                        "https://couchbase.com",
                        "home",
                        EventingFunctionUrlNoAuth::build()
                    )
                )
                ->addUrlBinding(
                    EventingFunctionUrlBinding::build(
                        "https://basic.example.com",
                        "basic_api",
                        EventingFunctionUrlAuthBasic::build("user", "secret")
                    )
                )
                ->addUrlBinding(
                    EventingFunctionUrlBinding::build(
                        "https://digest.example.com",
                        "digest_api",
                        EventingFunctionUrlAuthDigest::build("duser", "dsecret")
                    )
                )
                ->addUrlBinding(
                    EventingFunctionUrlBinding::build(
                        "https://bearer.example.com",
                        "bearer_api",
                        EventingFunctionUrlAuthBearer::build("mytoken")
                    )
                );

            $manager->upsertFunction($function);

            $fetched = $this->waitForFunctionPresent($manager, $functionName);
            $this->assertEquals($functionName, $fetched->name());
            $this->assertEquals(self::VALID_SOURCE_CODE, $fetched->code());
            $this->assertEquals($sourceBucket, $fetched->sourceKeyspace()->bucket());
            $this->assertEquals($metaBucket, $fetched->metadataKeyspace()->bucket());
            $this->assertNotEmpty($fetched->version());

            $all = $manager->getAllFunctions();
            $found = null;
            foreach ($all as $fn) {
                if ($fn->name() === $functionName) {
                    $found = $fn;
                    break;
                }
            }
            $this->assertNotNull($found, "Expected function '$functionName' in getAllFunctions()");
            $this->assertEquals(
                EventingFunctionDeploymentStatus::UNDEPLOYED,
                $found->settings()->deploymentStatus()
            );
            $this->assertEquals(
                EventingFunctionProcessingStatus::PAUSED,
                $found->settings()->processingStatus()
            );
            $this->assertEquals(["// generated by Couchbase PHP SDK"], $found->settings()->handlerHeaders());
            $this->assertCount(1, $found->constantBindings());
            $this->assertEquals("PI", $found->constantBindings()[0]->alias());
            $this->assertEquals("3.14", $found->constantBindings()[0]->literal());
            $this->assertCount(1, $found->bucketBindings());
            $this->assertEquals("data", $found->bucketBindings()[0]->alias());
            $this->assertEquals($sourceBucket, $found->bucketBindings()[0]->keyspace()->bucket());
            $this->assertEquals(EventingFunctionBucketAccess::READ_WRITE, $found->bucketBindings()[0]->access());

            $urlsByAlias = [];
            foreach ($found->urlBindings() as $urlBinding) {
                $urlsByAlias[$urlBinding->alias()] = $urlBinding;
            }
            $this->assertArrayHasKey("home", $urlsByAlias);
            $this->assertInstanceOf(EventingFunctionUrlNoAuth::class, $urlsByAlias["home"]->auth());
            $this->assertArrayHasKey("basic_api", $urlsByAlias);
            $this->assertInstanceOf(EventingFunctionUrlAuthBasic::class, $urlsByAlias["basic_api"]->auth());
            $this->assertEquals("user", $urlsByAlias["basic_api"]->auth()->username());
            $this->assertNull($urlsByAlias["basic_api"]->auth()->password());
            $this->assertArrayHasKey("digest_api", $urlsByAlias);
            $this->assertInstanceOf(EventingFunctionUrlAuthDigest::class, $urlsByAlias["digest_api"]->auth());
            $this->assertEquals("duser", $urlsByAlias["digest_api"]->auth()->username());
            $this->assertNull($urlsByAlias["digest_api"]->auth()->password());
            $this->assertArrayHasKey("bearer_api", $urlsByAlias);
            $this->assertInstanceOf(EventingFunctionUrlAuthBearer::class, $urlsByAlias["bearer_api"]->auth());
            $this->assertNull($urlsByAlias["bearer_api"]->auth()->key());

            $status = $manager->functionsStatus();
            $this->assertGreaterThan(0, $status->numEventingNodes());
            $state = $this->findFunctionState($manager, $functionName);
            $this->assertNotNull($state);
            $this->assertEquals(EventingFunctionStatus::UNDEPLOYED, $state->status());
            $this->assertEquals(EventingFunctionDeploymentStatus::UNDEPLOYED, $state->deploymentStatus());
            $this->assertEquals(EventingFunctionProcessingStatus::PAUSED, $state->processingStatus());

            if ($this->version()->doesNotReturnErrorWhenEventingFunctionIsAlreadyInDesiredState()) {
                $manager->undeployFunction($functionName);
            } else {
                $this->wrapException(
                    function () use ($manager, $functionName) {
                        $manager->undeployFunction($functionName);
                    },
                    EventingFunctionNotDeployedException::class
                );
            }

            $manager->deployFunction($functionName);
            $this->waitForFunctionStatus($manager, $functionName, EventingFunctionStatus::DEPLOYED);

            $this->wrapException(
                function () use ($manager, $functionName) {
                    $manager->dropFunction($functionName);
                },
                EventingFunctionDeployedException::class
            );

            if ($this->version()->doesNotReturnErrorWhenEventingFunctionIsAlreadyInDesiredState()) {
                $manager->resumeFunction($functionName);
            } else {
                $this->wrapException(
                    function () use ($manager, $functionName) {
                        $manager->resumeFunction($functionName);
                    },
                    EventingFunctionDeployedException::class
                );
            }

            $manager->pauseFunction($functionName);
            $this->waitForFunctionStatus($manager, $functionName, EventingFunctionStatus::PAUSED);

            if ($this->version()->doesNotReturnErrorWhenEventingFunctionIsAlreadyInDesiredState()) {
                $manager->pauseFunction($functionName);
            } else {
                $this->wrapException(
                    function () use ($manager, $functionName) {
                        $manager->pauseFunction($functionName);
                    },
                    EventingFunctionPausedException::class
                );
            }

            $manager->resumeFunction($functionName);
            $this->waitForFunctionStatus($manager, $functionName, EventingFunctionStatus::DEPLOYED);

            $manager->undeployFunction($functionName);
            $this->waitForFunctionStatus($manager, $functionName, EventingFunctionStatus::UNDEPLOYED);

            $manager->dropFunction($functionName);

            $this->waitForFunctionAbsent($manager, $functionName);
        } finally {
            $this->cleanupFunction($manager, $functionName);
            $this->dropBucketQuietly($metaBucket);
        }
    }

    public function testClusterEventingFunctionLifecycle()
    {
        $this->skipIfNoEventing();

        $this->runLifecycle($this->connectCluster()->eventingFunctions());
    }

    public function testScopeEventingFunctionLifecycle()
    {
        $this->skipIfNoEventing();
        $this->skipIfUnsupported($this->version()->supportsScopedEventingFunctions());

        $scopeManager = $this->openBucket()->defaultScope()->eventingFunctions();
        $this->runLifecycle($scopeManager);
    }

    public function testScopeEventingFunctionFiltering()
    {
        $this->skipIfNoEventing();
        $this->skipIfUnsupported($this->version()->supportsScopedEventingFunctions());

        $clusterManager = $this->connectCluster()->eventingFunctions();
        $scopeManager = $this->openBucket()->defaultScope()->eventingFunctions();

        $adminFunctionName = $this->uniqueId("admin_fn");
        $scopedFunctionName = $this->uniqueId("scoped_fn");
        $sharedFunctionName = $this->uniqueId("shared_fn");
        $sourceBucket = self::env()->bucketName();
        $metaBucket = $this->createMetadataBucket();

        try {
            $makeFn = function (string $name, string $description) use ($metaBucket, $sourceBucket): EventingFunction {
                return EventingFunction::build(
                    $name,
                    self::VALID_SOURCE_CODE,
                    EventingFunctionKeyspace::build($metaBucket),
                    EventingFunctionKeyspace::build($sourceBucket),
                    EventingFunctionSettings::build()->setDescription($description)
                );
            };

            $clusterManager->upsertFunction($makeFn($adminFunctionName, "admin only"));
            $scopeManager->upsertFunction($makeFn($scopedFunctionName, "scope only"));
            $clusterManager->upsertFunction($makeFn($sharedFunctionName, "cluster copy"));
            $scopeManager->upsertFunction($makeFn($sharedFunctionName, "scoped copy"));

            $this->waitForFunctionPresent($clusterManager, $adminFunctionName);
            $this->waitForFunctionPresent($scopeManager, $scopedFunctionName);
            $this->waitForFunctionPresent($clusterManager, $sharedFunctionName);
            $this->waitForFunctionPresent($scopeManager, $sharedFunctionName);

            $this->assertEquals("cluster copy", $clusterManager->getFunction($sharedFunctionName)->settings()->description());
            $this->assertEquals("scoped copy", $scopeManager->getFunction($sharedFunctionName)->settings()->description());

            $this->wrapException(
                function () use ($scopeManager, $adminFunctionName) {
                    $scopeManager->getFunction($adminFunctionName);
                },
                EventingFunctionNotFoundException::class
            );
            $this->wrapException(
                function () use ($clusterManager, $scopedFunctionName) {
                    $clusterManager->getFunction($scopedFunctionName);
                },
                EventingFunctionNotFoundException::class
            );

            $clusterNames = array_map(
                fn (EventingFunction $fn) => $fn->name(),
                $clusterManager->getAllFunctions()
            );
            $this->assertContains($adminFunctionName, $clusterNames);
            $this->assertContains($sharedFunctionName, $clusterNames);
            $this->assertNotContains($scopedFunctionName, $clusterNames);

            $scopedNames = array_map(
                fn (EventingFunction $fn) => $fn->name(),
                $scopeManager->getAllFunctions()
            );
            $this->assertContains($scopedFunctionName, $scopedNames);
            $this->assertContains($sharedFunctionName, $scopedNames);
            $this->assertNotContains($adminFunctionName, $scopedNames);

            $clusterStatusNames = array_map(
                fn (EventingFunctionState $st) => $st->name(),
                $clusterManager->functionsStatus()->functions()
            );
            $this->assertContains($adminFunctionName, $clusterStatusNames);
            $this->assertContains($sharedFunctionName, $clusterStatusNames);
            $this->assertNotContains($scopedFunctionName, $clusterStatusNames);

            $scopedStatusNames = array_map(
                fn (EventingFunctionState $st) => $st->name(),
                $scopeManager->functionsStatus()->functions()
            );
            $this->assertContains($scopedFunctionName, $scopedStatusNames);
            $this->assertContains($sharedFunctionName, $scopedStatusNames);
            $this->assertNotContains($adminFunctionName, $scopedStatusNames);
        } finally {
            $this->cleanupFunction($clusterManager, $adminFunctionName);
            $this->cleanupFunction($scopeManager, $scopedFunctionName);
            $this->cleanupFunction($clusterManager, $sharedFunctionName);
            $this->cleanupFunction($scopeManager, $sharedFunctionName);
            $this->dropBucketQuietly($metaBucket);
        }
    }
}
