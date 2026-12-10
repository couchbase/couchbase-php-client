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

use Couchbase\Exception\PathInvalidException;
use Couchbase\Exception\PathMismatchException;
use Couchbase\Exception\PathNotFoundException;
use Couchbase\Exception\PathTooBigException;
use Couchbase\Exception\DocumentIrretrievableException;
use Couchbase\Exception\DocumentNotFoundException;
use Couchbase\LookupCountSpec;
use Couchbase\LookupExistsSpec;
use Couchbase\LookupGetFullSpec;
use Couchbase\LookupGetSpec;
use Couchbase\LookupInMacro;
use Couchbase\LookupInAllReplicasOptions;
use Couchbase\LookupInOptions;
use Couchbase\ReadPreference;
use Couchbase\UpsertOptions;
use Couchbase\DurabilityLevel;
use Couchbase\LookupInAnyReplicaOptions;

include_once __DIR__ . "/Helpers/CouchbaseTestCase.php";

class KeyValueLookupInTest extends Helpers\CouchbaseTestCase
{
    public function testSubdocumenLookupCanFetchExpiry()
    {
        $id = $this->uniqueId("foo");
        $collection = $this->defaultCollection();

        $res = $collection->upsert($id, ["foo" => "bar"]);
        $cas = $res->cas();

        $res = $collection->lookupIn(
            $id,
            [
                LookupGetFullSpec::build(),
            ],
            LookupInOptions::build()->withExpiry(true)
        );
        $this->assertNotNull($res->cas());
        $this->assertEquals($cas, $res->cas());
        $this->assertEquals(["foo" => "bar"], $res->content(0));
        $this->assertNull($res->expiryTime());

        $birthday = DateTime::createFromFormat(DateTimeInterface::ISO8601, "2027-04-07T00:00:00UTC");
        $collection->upsert($id, ["foo" => "bar"], UpsertOptions::build()->expiry($birthday));

        $res = $collection->lookupIn(
            $id,
            [
                LookupGetFullSpec::build(),
            ],
            LookupInOptions::build()->withExpiry(true)
        );
        $this->assertEquals($birthday, $res->expiryTime());
    }

    public function testSubdocumentLookupRaisesExceptionsOnlyOnAccessResultFields()
    {
        $id = $this->uniqueId("foo");
        $collection = $this->defaultCollection();

        $collection->upsert($id, ["foo" => ["value" => 3.14]]);

        $res = $collection->lookupIn(
            $id,
            [
                LookupGetSpec::build("foo.value"),
                LookupGetSpec::build("foo.bar"),
            ]
        );
        $this->assertEquals(3.14, $res->content(0));
        $this->assertEquals(3.14, $res->contentByPath("foo.value"));
        $this->assertFalse($res->exists(1));
        $this->assertFalse($res->existsByPath("foo.bar"));
        $this->expectException(PathNotFoundException::class);
        $this->assertEquals(3.14, $res->content(1));
    }

    public function testSubdocumentLookupPropagatesPathMismatchAndInvalidErrors()
    {
        $id = $this->uniqueId("foo");
        $collection = $this->defaultCollection();

        $collection->upsert($id, ["scalar" => 42, "present" => "yes"]);

        $res = $collection->lookupIn(
            $id,
            [
                LookupCountSpec::build("scalar"),
                LookupGetSpec::build("foo["),
                LookupExistsSpec::build("foo["),
                LookupExistsSpec::build("missing"),
                LookupExistsSpec::build("present"),
            ]
        );

        $cases = [
            [fn() => $res->content(0), PathMismatchException::class],
            [fn() => $res->contentByPath("scalar"), PathMismatchException::class],
            [fn() => $res->content(1), PathInvalidException::class],
            [fn() => $res->content(2), PathInvalidException::class],
            [fn() => $res->exists(2), PathInvalidException::class],
            [fn() => $res->existsByPath("foo["), PathInvalidException::class],
        ];
        foreach ($cases as [$call, $expected]) {
            try {
                $call();
                $this->fail("Expected $expected");
            } catch (Throwable $e) {
                $this->assertInstanceOf($expected, $e);
            }
        }

        $this->assertFalse($res->exists(3));
        $this->assertFalse($res->existsByPath("missing"));
        $this->assertFalse($res->content(3));
        $this->assertFalse($res->contentByPath("missing"));
        $this->assertTrue($res->exists(4));
        $this->assertTrue($res->existsByPath("present"));
        $this->assertTrue($res->content(4));
        $this->assertTrue($res->contentByPath("present"));
    }

    public function testSubdocumentLookupPropagatesPathTooBigError()
    {
        $this->skipIfCaves();

        $id = $this->uniqueId("foo");
        $collection = $this->defaultCollection();

        $collection->upsert($id, ["foo" => "bar"]);

        $tooDeepPath = "a.b.c.d.e.f.g.h.i.j.k.l.m.n.o.p.q.r.s.t.u.v.w.x.y.z.0.1.2.3.4.5.6.7.8.9";
        $res = $collection->lookupIn(
            $id,
            [
                LookupGetSpec::build($tooDeepPath),
            ]
        );

        $this->expectException(PathTooBigException::class);
        $res->content(0);
    }

    public function testSubdocumentLookupAccessDeleted()
    {
        $this->assertNull(LookupInOptions::export(LookupInOptions::build())['accessDeleted']);
        $this->assertTrue(LookupInOptions::export(LookupInOptions::build()->accessDeleted(true))['accessDeleted']);
        $this->assertFalse(LookupInOptions::export(LookupInOptions::build()->accessDeleted(false))['accessDeleted']);

        $id = $this->uniqueId("access-deleted");
        $collection = $this->defaultCollection();

        $collection->upsert($id, ["foo" => "bar"]);
        $collection->remove($id);

        try {
            $collection->lookupIn($id, [LookupGetSpec::build(LookupInMacro::DOCUMENT, true)]);
            $this->fail("Expected DocumentNotFoundException without accessDeleted");
        } catch (Throwable $e) {
            $this->assertInstanceOf(DocumentNotFoundException::class, $e);
        }

        $res = $collection->lookupIn(
            $id,
            [
                LookupExistsSpec::build(LookupInMacro::DOCUMENT, true),
                LookupGetSpec::build(LookupInMacro::DOCUMENT, true),
                LookupCountSpec::build(LookupInMacro::DOCUMENT, true),
            ],
            LookupInOptions::build()->accessDeleted(true)
        );
        $this->assertTrue($res->exists(0));
        $this->assertIsArray($res->content(1));
        $this->assertGreaterThan(0, $res->content(2));
    }

    public function testLookupInAllReplicasThrowsDocumentNotFoundExceptionForMissingId()
    {
        $this->skipIfUnsupported($this->version()->supportsSubdocReadReplica());
        $this->skipIfReplicasAreNotConfigured();

        $id = $this->uniqueId();
        $collection = $this->defaultCollection();
        $this->expectException(DocumentNotFoundException::class);
        $collection->lookupInAllReplicas(
            $id,
            [
                LookupGetSpec::build("not.exist")
            ]
        );
    }

    public function testLookupInAllReplicasWithSelectedServerGroup()
    {
        $this->skipIfUnsupported($this->version()->supportsServerGroupReplicaReads());
        $this->skipIfReplicasAreNotConfigured();

        $id = $this->uniqueId();
        $collection = $this->defaultCollection();

        $collection->upsert($id, ["answer" => 42]);

        $opts = LookupInAllReplicasOptions::build()->readPreference(ReadPreference::SELECTED_SERVER_GROUP);

        $this->expectException(DocumentIrretrievableException::class);
        $collection->lookupInAllReplicas(
            $id,
            [
                LookupGetSpec::build("answer")
            ],
            $opts
        );
    }

    public function testLookupInAnyReplicaThrowsIrretrievableExceptionForMissingId()
    {
        $this->skipIfUnsupported($this->version()->supportsSubdocReadReplica());
        $this->skipIfReplicasAreNotConfigured();

        $id = $this->uniqueId();
        $collection = $this->defaultCollection();
        $this->expectException(DocumentIrretrievableException::class);
        $collection->lookupInAnyReplica(
            $id,
            [
            LookupGetSpec::build("not.exist")
            ]
        );
    }

    public function testLookupInAnyReplicaWithSelectedServerGroup()
    {
        $this->skipIfUnsupported($this->version()->supportsServerGroupReplicaReads());
        $this->skipIfReplicasAreNotConfigured();

        $id = $this->uniqueId();
        $collection = $this->defaultCollection();

        $collection->upsert($id, ["answer" => 42]);

        $opts = LookupInAnyReplicaOptions::build()->readPreference(ReadPreference::SELECTED_SERVER_GROUP);

        $this->expectException(DocumentIrretrievableException::class);
        $collection->lookupInAnyReplica(
            $id,
            [
                LookupGetSpec::build("answer")
            ],
            $opts
        );
    }

    public function testSubdocumentLookupAnyReplicaCanFetchExpiry()
    {
        $this->skipIfUnsupported($this->version()->supportsSubdocReadReplica());
        $this->skipIfReplicasAreNotConfigured();

        $id = $this->uniqueId("foo");
        $collection = $this->defaultCollection();

        $options = UpsertOptions::build()
            ->durabilityLevel(DurabilityLevel::MAJORITY_AND_PERSIST_TO_ACTIVE);
        $res = $collection->upsert($id, ["foo" => "bar"], $options);
        $cas = $res->cas();

        $res = $collection->lookupInAnyReplica(
            $id,
            [
                LookupGetFullSpec::build(),
            ],
            LookupInAnyReplicaOptions::build()->withExpiry(true)
        );
        $this->assertNotNull($res->cas());
        $this->assertEquals($cas, $res->cas());
        $this->assertEquals(["foo" => "bar"], $res->content(0));
        $this->assertNull($res->expiryTime());

        $birthday = DateTime::createFromFormat(DateTimeInterface::ISO8601, "2027-04-07T00:00:00UTC");
        $options = UpsertOptions::build()
            ->expiry($birthday)
            ->durabilityLevel(DurabilityLevel::MAJORITY_AND_PERSIST_TO_ACTIVE);
        $collection->upsert($id, ["foo" => "bar"], $options);


        $deadline = time() + 5; /* 5 seconds from now */
        $success = false;
        while ($deadline > time()) {
            $res = $collection->lookupInAnyReplica(
                $id,
                [
                    LookupGetFullSpec::build(),
                ],
                LookupInAnyReplicaOptions::build()->withExpiry(true)
            );
            if ($res->expiryTime() == $birthday) {
                $success = true;
                break;
            }
            sleep(1);
        }
        $this->assertTrue($success);
    }

    public function testSubdocumentLookupAllReplicas()
    {
        $this->skipIfUnsupported($this->version()->supportsSubdocReadReplica());
        $this->skipIfReplicasAreNotConfigured();

        $id = $this->uniqueId();
        $collection = $this->defaultCollection();
        $options = UpsertOptions::build()
            ->durabilityLevel(DurabilityLevel::MAJORITY_AND_PERSIST_TO_ACTIVE);
        $res = $collection->upsert($id, ["answer" => 42], $options);
        $cas = $res->cas();
        $this->assertNotNull($cas);
        $results = $collection->lookupInAllReplicas(
            $id,
            [
                LookupGetSpec::build("answer")
            ],
        );
        $this->assertGreaterThanOrEqual(1, count($results));
        $seenActiveVersion = false;
        foreach ($results as $res) {
            $this->assertEquals(42, $res->contentByPath("answer"));
            if (!$res->isReplica()) {
                $seenActiveVersion = true;
            }
        }
        $this->assertTrue($seenActiveVersion);
    }
}
