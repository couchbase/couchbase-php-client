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

use Couchbase\DurabilityLevel;
use Couchbase\Exception\DocumentNotFoundException;
use Couchbase\Exception\PathNotFoundException;
use Couchbase\GetOptions;
use Couchbase\LookupGetSpec;
use Couchbase\MutateArrayAppendSpec;
use Couchbase\MutateArrayInsertSpec;
use Couchbase\MutateArrayPrependSpec;
use Couchbase\MutateInOptions;
use Couchbase\MutateInsertSpec;
use Couchbase\MutateUpsertSpec;
use Couchbase\StoreSemantics;
use Couchbase\UpsertOptions;

include_once __DIR__ . "/Helpers/CouchbaseTestCase.php";

class KeyValueMutateInTest extends Helpers\CouchbaseTestCase
{
    public function testSubdocumentMutateCanCreateDocument()
    {
        $id = $this->uniqueId("foo");
        $collection = $this->defaultCollection();

        $res = $collection->mutateIn(
            $id,
            [
                MutateUpsertSpec::build("foo", "bar"),
            ],
            MutateInOptions::build()->storeSemantics(StoreSemantics::UPSERT)
        );
        $this->assertNotNull($res->cas());
        $cas = $res->cas();

        $res = $collection->get($id);
        $this->assertEquals($cas, $res->cas());
        $this->assertEquals(["foo" => "bar"], $res->content());
    }

    public function testArrayOperationsFlattenArguments()
    {
        $id = $this->uniqueId("foo");
        $collection = $this->defaultCollection();

        $collection->upsert($id, ["foo" => [1, 2, 3]]);

        $collection->mutateIn($id, [MutateArrayAppendSpec::build("foo", [4])]);
        $res = $collection->get($id);
        $this->assertEquals(["foo" => [1, 2, 3, 4]], $res->content());

        $collection->mutateIn($id, [MutateArrayPrependSpec::build("foo", [0])]);
        $res = $collection->get($id);
        $this->assertEquals(["foo" => [0, 1, 2, 3, 4]], $res->content());

        $collection->mutateIn($id, [MutateArrayInsertSpec::build("foo[4]", [3.14])]);
        $res = $collection->get($id);
        $this->assertEquals(["foo" => [0, 1, 2, 3, 3.14, 4]], $res->content());
    }


    public function testArrayOperationsExpectsArrayAsValueArgument()
    {
        $this->expectException(TypeError::class);
        MutateArrayAppendSpec::build("foo", 4);
    }

    public function testSubdocumentMutatePreservesExpiry()
    {
        $this->skipIfUnsupported($this->version()->supportsPreserveExpiry());

        $id = $this->uniqueId("foo");
        $collection = $this->defaultCollection();

        $collection->upsert($id, ["foo" => "bar"], UpsertOptions::build()->expiry(100));
        $collection->mutateIn(
            $id,
            [MutateUpsertSpec::build("foo", "baz")],
            MutateInOptions::build()->preserveExpiry(true)
        );

        $res = $collection->get($id, GetOptions::build()->withExpiry(true));
        $this->assertEquals(["foo" => "baz"], $res->content());
        $this->assertNotNull($res->expiryTime());
    }

    public function testSubdocumentMutateRaisesExceptions()
    {
        $id = $this->uniqueId("foo");
        $collection = $this->defaultCollection();

        $collection->upsert($id, ["foo" => ["value" => 3.14]]);
        $this->expectException(PathNotFoundException::class);
        $collection->mutateIn($id, [MutateUpsertSpec::build("foo.bar.baz", 42)]);
    }

    public function testSubdocumentMutateRaisesExceptionIfDocumentDoesNotExist()
    {
        $collection = $this->defaultCollection();
        $this->expectException(DocumentNotFoundException::class);
        $collection->mutateIn($this->uniqueId("foo"), [MutateUpsertSpec::build("foo", 42)]);
    }

    public function testMutateInDurabilityMajority()
    {
        $this->skipIfUnsupported($this->version()->supportsEnhancedDurability());

        $key = $this->uniqueId("mutatein-durability-majority");
        $collection = $this->defaultCollection();
        $collection->upsert($key, ["answer" => 42]);
        $opts = MutateInOptions::build()->durabilityLevel(DurabilityLevel::MAJORITY);
        $res = $collection->mutateIn(
            $key,
            [
                MutateUpsertSpec::build("foo", "bar"),
            ],
            $opts
        );
        $this->assertNotNull($res->cas());
    }

    public function testMutateInDurabilityMajorityAndPersist()
    {
        $this->skipIfUnsupported($this->version()->supportsEnhancedDurability());

        $key = $this->uniqueId("mutatein-durability-majority-and-persist");
        $collection = $this->defaultCollection();
        $collection->upsert($key, ["answer" => 42]);
        $opts = MutateInOptions::build()->durabilityLevel(DurabilityLevel::MAJORITY_AND_PERSIST_TO_ACTIVE);
        $res = $collection->mutateIn(
            $key,
            [
                MutateUpsertSpec::build("foo", "bar"),
            ],
            $opts
        );
        $this->assertNotNull($res->cas());
    }

    public function testMutateInDurabilityPersistToMajority()
    {
        $this->skipIfUnsupported($this->version()->supportsEnhancedDurability());

        $key = $this->uniqueId("mutatein-durability-persist-majority");
        $collection = $this->defaultCollection();
        $collection->upsert($key, ["answer" => 42]);
        $opts = MutateInOptions::build()->durabilityLevel(DurabilityLevel::PERSIST_TO_MAJORITY);
        $res = $collection->mutateIn(
            $key,
            [
                MutateUpsertSpec::build("foo", "bar"),
            ],
            $opts
        );
        $this->assertNotNull($res->cas());
    }

    public function testSubdocumentMutateExpandsMacros()
    {
        $id = $this->uniqueId("mutatein-macros");
        $collection = $this->defaultCollection();
        $collection->upsert($id, ["answer" => 42]);

        $collection->mutateIn(
            $id,
            [
                MutateInsertSpec::build("x.cas", '${Mutation.CAS}', true, true, true),
                MutateUpsertSpec::build("x.upserted_cas", '${Mutation.CAS}', true, true, true),
                MutateUpsertSpec::build("x.literal", '${Mutation.CAS}', true, true, false),
            ]
        );

        $lookup = $collection->lookupIn(
            $id,
            [
                LookupGetSpec::build("x.cas", true),
                LookupGetSpec::build("x.upserted_cas", true),
                LookupGetSpec::build("x.literal", true),
            ]
        );

        $this->assertNotEquals('${Mutation.CAS}', $lookup->content(0));
        $this->assertNotEquals('${Mutation.CAS}', $lookup->content(1));
        $this->assertEquals('${Mutation.CAS}', $lookup->content(2));

        if (!$this->env()->useCaves()) {
            $collection->mutateIn(
                $id,
                [
                    MutateInsertSpec::build("x.seqno", '${Mutation.seqno}', true, true, true),
                    MutateInsertSpec::build("x.crc32", '${Mutation.value_crc32c}', true, true, true),
                ]
            );
            $extra = $collection->lookupIn(
                $id,
                [
                    LookupGetSpec::build("x.seqno", true),
                    LookupGetSpec::build("x.crc32", true),
                ]
            );
            $this->assertNotEquals('${Mutation.seqno}', $extra->content(0));
            $this->assertNotEquals('${Mutation.value_crc32c}', $extra->content(1));
        }
    }

    public function testMutateInOptionsExportAccessDeleted()
    {
        $this->assertNull(MutateInOptions::export(MutateInOptions::build())['accessDeleted']);
        $this->assertTrue(MutateInOptions::export(MutateInOptions::build()->accessDeleted(true))['accessDeleted']);
        $this->assertFalse(MutateInOptions::export(MutateInOptions::build()->accessDeleted(false))['accessDeleted']);
    }
}
