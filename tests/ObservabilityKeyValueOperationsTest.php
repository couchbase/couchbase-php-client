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

include_once __DIR__ . "/Helpers/CouchbaseObservabilityTestCase.php";

use Couchbase\GetOptions;
use Couchbase\UpsertOptions;
use Couchbase\InsertOptions;
use Couchbase\ReplaceOptions;
use Couchbase\RemoveOptions;
use Couchbase\ExistsOptions;
use Couchbase\TouchOptions;
use Couchbase\GetAndTouchOptions;
use Couchbase\GetAndLockOptions;
use Couchbase\UnlockOptions;
use Couchbase\LookupInOptions;
use Couchbase\LookupGetSpec;
use Couchbase\MutateInOptions;
use Couchbase\MutateUpsertSpec;
use Couchbase\DurabilityLevel;
use Couchbase\GetAllReplicasOptions;
use Couchbase\GetAnyReplicaOptions;
use Couchbase\GetReplicaOptions;
use Couchbase\GetReplicaStrategy;
use Couchbase\ReplicaIndex;
use Couchbase\LookupInAllReplicasOptions;
use Couchbase\LookupInAnyReplicaOptions;
use Helpers\Tracing\ParentSpanRequirement;
use Helpers\Tracing\TestSpan;

class ObservabilityKeyValueOperationsTest extends Helpers\CouchbaseObservabilityTestCase
{
    public const EXISTING_DOC_ID = "observability-kv-test";

    public function setUp(): void
    {
        parent::setUp();
        $this->defaultCollection()->upsert(self::EXISTING_DOC_ID, [ "foo" => "bar" ]);
        $this->tracer()->reset();
        $this->meter()->reset();
    }

    public function testGet()
    {
        $collection = $this->defaultCollection();
        $result = $collection->get(
            self::EXISTING_DOC_ID,
            GetOptions::build()
                ->parentSpan($this->parentSpan())
        );
        $this->assertEquals("bar", $result->content()["foo"]);

        $getSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan($getSpan, "get", $this->parentSpan());
        $this->assertEmpty($getSpan->getExceptions());
        $this->assertKvOperationMetrics(1, "get");
    }

    public function testGetDocumentNotFound()
    {
        $collection = $this->defaultCollection();
        $this->wrapException(
            function () use ($collection) {
                $collection->get(
                    "non-existing-id",
                    GetOptions::build()
                    ->parentSpan($this->parentSpan())
                );
            },
            Couchbase\Exception\DocumentNotFoundException::class
        );

        $getSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan($getSpan, "get", $this->parentSpan());
        $this->assertCount(1, $getSpan->getExceptions());
        $this->assertInstanceOf(Couchbase\Exception\DocumentNotFoundException::class, $getSpan->getExceptions()[0]);
        $this->assertKvOperationMetrics(1, "get", error: "DocumentNotFound");
    }

    public function testGetNoParentSpan()
    {
        $collection = $this->defaultCollection();
        $result = $collection->get(self::EXISTING_DOC_ID);
        $this->assertEquals("bar", $result->content()["foo"]);

        $getSpan = $this->tracer()->getSpans(null, ParentSpanRequirement::ROOT)[0];
        $this->assertKvOperationSpan($getSpan, "get");
        $this->assertKvOperationMetrics(1, "get");
    }

    public function testExists()
    {
        $collection = $this->defaultCollection();
        $result = $collection->exists(
            self::EXISTING_DOC_ID,
            ExistsOptions::build()
                ->parentSpan($this->parentSpan())
        );
        $this->assertTrue($result->exists());

        $existsSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan($existsSpan, "exists", $this->parentSpan());
        $this->assertKvOperationMetrics(1, "exists");
    }

    public function testRemove()
    {
        $collection = $this->defaultCollection();
        $collection->remove(
            self::EXISTING_DOC_ID,
            RemoveOptions::build()
                ->parentSpan($this->parentSpan())
        );

        $removeSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan($removeSpan, "remove", $this->parentSpan());
        $this->assertKvOperationMetrics(1, "remove");
    }

    public function testUpsert()
    {
        $collection = $this->defaultCollection();
        $collection->upsert(
            self::EXISTING_DOC_ID,
            ["foo" => "baz"],
            UpsertOptions::build()
                ->parentSpan($this->parentSpan())
        );

        $upsertSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan($upsertSpan, "upsert", $this->parentSpan());
        $this->assertHasRequestEncodingSpan($upsertSpan);
        $this->assertKvOperationMetrics(1, "upsert");
    }

    public function testInsert()
    {
        $collection = $this->defaultCollection();
        $id = $this->uniqueId();
        $collection->insert(
            $id,
            ["foo" => "bar"],
            InsertOptions::build()
                ->parentSpan($this->parentSpan())
        );

        $insertSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan($insertSpan, "insert", $this->parentSpan());
        $this->assertHasRequestEncodingSpan($insertSpan);
        $this->assertKvOperationMetrics(1, "insert");
    }

    public function testReplace()
    {
        $collection = $this->defaultCollection();
        $collection->replace(
            self::EXISTING_DOC_ID,
            ["foo" => "baz"],
            ReplaceOptions::build()
                ->parentSpan($this->parentSpan())
        );

        $replaceSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan($replaceSpan, "replace", $this->parentSpan());
        $this->assertHasRequestEncodingSpan($replaceSpan);
        $this->assertKvOperationMetrics(1, "replace");
    }

    public function testTouch()
    {
        $collection = $this->defaultCollection();
        $collection->touch(
            self::EXISTING_DOC_ID,
            10,
            TouchOptions::build()
                ->parentSpan($this->parentSpan())
        );

        $touchSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan($touchSpan, "touch", $this->parentSpan());
        $this->assertKvOperationMetrics(1, "touch");
    }

    public function testGetAndTouch()
    {
        $collection = $this->defaultCollection();
        $result = $collection->getAndTouch(
            self::EXISTING_DOC_ID,
            10,
            GetAndTouchOptions::build()
                ->parentSpan($this->parentSpan())
        );
        $this->assertEquals("bar", $result->content()["foo"]);

        $getAndTouchSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan($getAndTouchSpan, "get_and_touch", $this->parentSpan());
        $this->assertKvOperationMetrics(1, "get_and_touch");
    }

    public function testGetAndLockUnlock()
    {
        $collection = $this->defaultCollection();
        $result = $collection->getAndLock(
            self::EXISTING_DOC_ID,
            5,
            GetAndLockOptions::build()
                ->parentSpan($this->parentSpan())
        );
        $this->assertEquals("bar", $result->content()["foo"]);

        $cas = $result->cas();

        $collection->unlock(
            self::EXISTING_DOC_ID,
            $cas,
            UnlockOptions::build()
                ->parentSpan($this->parentSpan())
        );

        $getAndLockSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan($getAndLockSpan, "get_and_lock", $this->parentSpan());
        $this->assertKvOperationMetrics(1, "get_and_lock");

        $unlockSpan = $this->tracer()->getSpans(null, $this->parentSpan())[1];
        $this->assertKvOperationSpan($unlockSpan, "unlock", $this->parentSpan());
        $this->assertKvOperationMetrics(1, "unlock");
    }

    public function testLookupIn()
    {
        $collection = $this->defaultCollection();
        $result = $collection->lookupIn(
            self::EXISTING_DOC_ID,
            [LookupGetSpec::build("foo")],
            LookupInOptions::build()
                ->parentSpan($this->parentSpan())
        );
        $this->assertEquals("bar", $result->content(0));

        $lookupInSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan($lookupInSpan, "lookup_in", $this->parentSpan());
        $this->assertKvOperationMetrics(1, "lookup_in");
    }

    public function testMutateIn()
    {
        $collection = $this->defaultCollection();
        $collection->mutateIn(
            self::EXISTING_DOC_ID,
            [MutateUpsertSpec::build("baz", "qux")],
            MutateInOptions::build()
                ->parentSpan($this->parentSpan())
        );

        $mutateInSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan($mutateInSpan, "mutate_in", $this->parentSpan());
        $this->assertHasRequestEncodingSpan($mutateInSpan);
        $this->assertKvOperationMetrics(1, "mutate_in");
    }

    public function testInsertWithDurabilityMajority()
    {
        $this->skipIfReplicasAreNotConfigured();

        $collection = $this->defaultCollection();
        $id = $this->uniqueId();
        $collection->insert(
            $id,
            ["foo" => "bar"],
            InsertOptions::build()
                ->durabilityLevel(DurabilityLevel::MAJORITY, null)
                ->parentSpan($this->parentSpan())
        );

        $insertSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan($insertSpan, "insert", $this->parentSpan(), durability: DurabilityLevel::MAJORITY);
        $this->assertHasRequestEncodingSpan($insertSpan);
        $this->assertKvOperationMetrics(1, "insert");
    }

    public function testReplaceWithDurabilityMajorityAndPersistToActive()
    {
        $this->skipIfReplicasAreNotConfigured();

        $collection = $this->defaultCollection();
        $collection->replace(
            self::EXISTING_DOC_ID,
            ["foo" => "baz"],
            ReplaceOptions::build()
                ->durabilityLevel(DurabilityLevel::MAJORITY_AND_PERSIST_TO_ACTIVE, null)
                ->parentSpan($this->parentSpan())
        );

        $replaceSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan($replaceSpan, "replace", $this->parentSpan(), durability: DurabilityLevel::MAJORITY_AND_PERSIST_TO_ACTIVE);
        $this->assertHasRequestEncodingSpan($replaceSpan);
        $this->assertKvOperationMetrics(1, "replace");
    }

    public function testRemoveWithDurabilityPersistToMajority()
    {
        $this->skipIfReplicasAreNotConfigured();

        $collection = $this->defaultCollection();
        $collection->remove(
            self::EXISTING_DOC_ID,
            RemoveOptions::build()
                ->durabilityLevel(DurabilityLevel::PERSIST_TO_MAJORITY, null)
                ->parentSpan($this->parentSpan())
        );

        $removeSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan($removeSpan, "remove", $this->parentSpan(), durability: DurabilityLevel::PERSIST_TO_MAJORITY);
        $this->assertKvOperationMetrics(1, "remove");
    }

    public function testGetAllReplicas()
    {
        $collection = $this->defaultCollection();
        $results = $collection->getAllReplicas(
            self::EXISTING_DOC_ID,
            GetAllReplicasOptions::build()
                ->parentSpan($this->parentSpan())
        );
        $this->assertNotEmpty($results);

        $getAllReplicasSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $getCount = 0;
        $this->assertKvOperationSpan(
            $getAllReplicasSpan,
            "get_all_replicas",
            $this->parentSpan(),
            subopSpanValidator: function (TestSpan $childSpan) use ($getAllReplicasSpan, &$getCount) {
                if ($childSpan->getName() == "get") {
                    $this->assertKvOperationSpan($childSpan, "get", $getAllReplicasSpan);
                    $getCount++;
                } else {
                    $this->assertKvOperationSpan($childSpan, "get_replica", $getAllReplicasSpan);
                }
            }
        );
        $this->assertKvOperationMetrics(1, "get_all_replicas");
        $this->assertEquals(1, $getCount, "Expected exactly one 'get' operation span");
    }

    public function testGetAnyReplica()
    {
        $collection = $this->defaultCollection();
        $result = $collection->getAnyReplica(
            self::EXISTING_DOC_ID,
            GetAnyReplicaOptions::build()
                ->parentSpan($this->parentSpan())
        );

        $getAnyReplicaSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $getCount = 0;
        $this->assertKvOperationSpan(
            $getAnyReplicaSpan,
            "get_any_replica",
            $this->parentSpan(),
            subopSpanValidator: function (TestSpan $childSpan) use ($getAnyReplicaSpan, &$getCount) {
                if ($childSpan->getName() == "get") {
                    $this->assertKvOperationSpan($childSpan, "get", $getAnyReplicaSpan);
                    $getCount++;
                } else {
                    $this->assertKvOperationSpan($childSpan, "get_replica", $getAnyReplicaSpan);
                }
            }
        );
        $this->assertKvOperationMetrics(1, "get_any_replica");
        $this->assertEquals(1, $getCount, "Expected exactly one 'get' operation span");
    }

    public function testGetReplica()
    {
        $this->skipIfProtostellar();
        $this->skipIfReplicasAreNotConfigured();

        $collection = $this->defaultCollection();
        $collection->upsert(
            self::EXISTING_DOC_ID,
            ["foo" => "bar"],
            UpsertOptions::build()->durabilityLevel(DurabilityLevel::MAJORITY_AND_PERSIST_TO_ACTIVE)
        );
        sleep(1);
        $this->tracer()->reset();
        $this->meter()->reset();

        $collection->getReplica(
            self::EXISTING_DOC_ID,
            GetReplicaStrategy::fromIndex(ReplicaIndex::FIRST),
            GetReplicaOptions::build()
                ->parentSpan($this->parentSpan())
        );

        $getReplicaSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan($getReplicaSpan, "get_replica", $this->parentSpan());
        $this->assertKvOperationMetrics(1, "get_replica");
    }

    public function testLookupInAllReplicas()
    {
        $this->skipIfUnsupported($this->version()->supportsServerGroupReplicaReads());
        $this->skipIfReplicasAreNotConfigured();

        $collection = $this->defaultCollection();
        $results = $collection->lookupInAllReplicas(
            self::EXISTING_DOC_ID,
            [LookupGetSpec::build("foo")],
            LookupInAllReplicasOptions::build()
                ->parentSpan($this->parentSpan())
        );
        $this->assertNotEmpty($results);

        $lookupInCount = 0;
        $lookupInAllReplicasSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan(
            $lookupInAllReplicasSpan,
            "lookup_in_all_replicas",
            $this->parentSpan(),
            subopSpanValidator: function (TestSpan $childSpan) use ($lookupInAllReplicasSpan, &$lookupInCount) {
                if ($childSpan->getName() == "lookup_in") {
                    $lookupInCount++;
                    $this->assertKvOperationSpan($childSpan, "lookup_in", $lookupInAllReplicasSpan);
                } else {
                    $this->assertKvOperationSpan($childSpan, "lookup_in_replica", $lookupInAllReplicasSpan);
                }
            }
        );
        $this->assertKvOperationMetrics(1, "lookup_in_all_replicas");
        $this->assertEquals(1, $lookupInCount, "Expected exactly one 'lookup_in' operation span");
    }

    public function testLookupInAnyReplica()
    {
        $this->skipIfUnsupported($this->version()->supportsServerGroupReplicaReads());
        $this->skipIfReplicasAreNotConfigured();

        $collection = $this->defaultCollection();
        $result = $collection->lookupInAnyReplica(
            self::EXISTING_DOC_ID,
            [LookupGetSpec::build("foo")],
            LookupInAnyReplicaOptions::build()
                ->parentSpan($this->parentSpan())
        );

        $lookupInCount = 0;
        $lookupInAnyReplicaSpan = $this->tracer()->getSpans(null, $this->parentSpan())[0];
        $this->assertKvOperationSpan(
            $lookupInAnyReplicaSpan,
            "lookup_in_any_replica",
            $this->parentSpan(),
            subopSpanValidator: function (TestSpan $childSpan) use ($lookupInAnyReplicaSpan, &$lookupInCount) {
                if ($childSpan->getName() == "lookup_in") {
                    $lookupInCount++;
                    $this->assertKvOperationSpan($childSpan, "lookup_in", $lookupInAnyReplicaSpan);
                } else {
                    $this->assertKvOperationSpan($childSpan, "lookup_in_replica", $lookupInAnyReplicaSpan);
                }
            }
        );
        $this->assertKvOperationMetrics(1, "lookup_in_any_replica");
        $this->assertEquals(1, $lookupInCount, "Expected exactly one 'lookup_in' operation span");
    }
}
