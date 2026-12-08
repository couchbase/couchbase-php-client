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

use Couchbase\ClusterState;
use Couchbase\Exception\InvalidArgumentException;
use Couchbase\Exception\UnambiguousTimeoutException;
use Couchbase\ServiceType;
use Couchbase\WaitUntilReadyOptions;

include_once __DIR__ . '/Helpers/CouchbaseTestCase.php';

class WaitUntilReadyTest extends Helpers\CouchbaseTestCase
{
    public function setUp(): void
    {
        parent::setUp();
        $this->skipIfProtostellar();
    }

    public function testWaitUntilReadyOptionsExport()
    {
        $this->assertSame([], WaitUntilReadyOptions::export(null));
        $this->assertSame(
            ['desiredState' => null, 'serviceTypes' => null],
            WaitUntilReadyOptions::export(WaitUntilReadyOptions::build())
        );

        $options = WaitUntilReadyOptions::build()
            ->desiredState(ClusterState::DEGRADED)
            ->serviceTypes([ServiceType::KEY_VALUE, ServiceType::QUERY]);

        $this->assertSame(
            [
                'desiredState' => ClusterState::DEGRADED,
                'serviceTypes' => [ServiceType::KEY_VALUE, ServiceType::QUERY],
            ],
            WaitUntilReadyOptions::export($options)
        );
    }

    public function testClusterWaitUntilReadyDefaults()
    {
        $cluster = $this->connectClusterUnique();
        $cluster->waitUntilReady(10_000);
        $this->addToAssertionCount(1);
    }

    public function testClusterWaitUntilReadyDegraded()
    {
        $cluster = $this->connectClusterUnique();
        $options = WaitUntilReadyOptions::build()->desiredState(ClusterState::DEGRADED);
        $cluster->waitUntilReady(10_000, $options);
        $this->addToAssertionCount(1);
    }

    public function testClusterWaitUntilReadySpecificServiceTypes()
    {
        $cluster = $this->connectClusterUnique();
        $options = WaitUntilReadyOptions::build()
            ->desiredState(ClusterState::ONLINE)
            ->serviceTypes([ServiceType::KEY_VALUE]);
        $cluster->waitUntilReady(10_000, $options);
        $this->addToAssertionCount(1);
    }

    public function testClusterWaitUntilReadyEmptyServiceTypes()
    {
        $cluster = $this->connectClusterUnique();
        $options = WaitUntilReadyOptions::build()->serviceTypes([]);
        $cluster->waitUntilReady(10_000, $options);
        $this->addToAssertionCount(1);
    }

    public function testBucketWaitUntilReadyDefaults()
    {
        $cluster = $this->connectClusterUnique();
        $bucket = $cluster->bucket($this->env()->bucketName());
        $bucket->waitUntilReady(10_000);
        $this->addToAssertionCount(1);
    }

    public function testBucketWaitUntilReadyDegraded()
    {
        $cluster = $this->connectClusterUnique();
        $bucket = $cluster->bucket($this->env()->bucketName());
        $options = WaitUntilReadyOptions::build()->desiredState(ClusterState::DEGRADED);
        $bucket->waitUntilReady(10_000, $options);
        $this->addToAssertionCount(1);
    }

    public function testBucketWaitUntilReadySpecificServiceTypes()
    {
        $cluster = $this->connectClusterUnique();
        $bucket = $cluster->bucket($this->env()->bucketName());
        $options = WaitUntilReadyOptions::build()
            ->desiredState(ClusterState::ONLINE)
            ->serviceTypes([ServiceType::KEY_VALUE]);
        $bucket->waitUntilReady(10_000, $options);
        $this->addToAssertionCount(1);
    }

    public function testClusterWaitUntilReadyOfflineThrowsInvalidArgument()
    {
        $cluster = $this->connectCluster();
        $options = WaitUntilReadyOptions::build()->desiredState(ClusterState::OFFLINE);

        $this->expectException(InvalidArgumentException::class);
        $cluster->waitUntilReady(5_000, $options);
    }

    public function testBucketWaitUntilReadyOfflineThrowsInvalidArgument()
    {
        $cluster = $this->connectCluster();
        $bucket = $cluster->bucket($this->env()->bucketName());
        $options = WaitUntilReadyOptions::build()->desiredState(ClusterState::OFFLINE);

        $this->expectException(InvalidArgumentException::class);
        $bucket->waitUntilReady(5_000, $options);
    }

    public function testClusterOfflinePrecedesNonPositiveTimeout()
    {
        $cluster = $this->connectCluster();
        $options = WaitUntilReadyOptions::build()->desiredState(ClusterState::OFFLINE);

        $this->expectException(InvalidArgumentException::class);
        $cluster->waitUntilReady(0, $options);
    }

    public function testBucketOfflinePrecedesNonPositiveTimeout()
    {
        $cluster = $this->connectCluster();
        $bucket = $cluster->bucket($this->env()->bucketName());
        $options = WaitUntilReadyOptions::build()->desiredState(ClusterState::OFFLINE);

        $this->expectException(InvalidArgumentException::class);
        $bucket->waitUntilReady(-1, $options);
    }

    public function testClusterWaitUntilReadyZeroTimeoutThrowsUnambiguousTimeout()
    {
        $cluster = $this->connectCluster();

        $this->expectException(UnambiguousTimeoutException::class);
        $cluster->waitUntilReady(0);
    }

    public function testClusterWaitUntilReadyNegativeTimeoutThrowsUnambiguousTimeout()
    {
        $cluster = $this->connectCluster();

        $this->expectException(UnambiguousTimeoutException::class);
        $cluster->waitUntilReady(-1);
    }

    public function testBucketWaitUntilReadyZeroTimeoutThrowsUnambiguousTimeout()
    {
        $cluster = $this->connectCluster();
        $bucket = $cluster->bucket($this->env()->bucketName());

        $this->expectException(UnambiguousTimeoutException::class);
        $bucket->waitUntilReady(0);
    }

    public function testBucketWaitUntilReadyNegativeTimeoutThrowsUnambiguousTimeout()
    {
        $cluster = $this->connectCluster();
        $bucket = $cluster->bucket($this->env()->bucketName());

        $this->expectException(UnambiguousTimeoutException::class);
        $bucket->waitUntilReady(-1);
    }

    public function testClusterWaitUntilReadyInvalidDesiredStateThrowsInvalidArgument()
    {
        $cluster = $this->connectCluster();
        $options = WaitUntilReadyOptions::build()->desiredState('not_a_state');

        $this->expectException(InvalidArgumentException::class);
        $cluster->waitUntilReady(5_000, $options);
    }

    public function testBucketWaitUntilReadyInvalidDesiredStateThrowsInvalidArgument()
    {
        $cluster = $this->connectCluster();
        $bucket = $cluster->bucket($this->env()->bucketName());
        $options = WaitUntilReadyOptions::build()->desiredState('not_a_state');

        $this->expectException(InvalidArgumentException::class);
        $bucket->waitUntilReady(5_000, $options);
    }

    public function testClusterWaitUntilReadyInvalidServiceTypeThrowsInvalidArgument()
    {
        $cluster = $this->connectCluster();
        $options = WaitUntilReadyOptions::build()->serviceTypes(['not_a_service']);

        $this->expectException(InvalidArgumentException::class);
        $cluster->waitUntilReady(5_000, $options);
    }

    public function testBucketWaitUntilReadyInvalidServiceTypeThrowsInvalidArgument()
    {
        $cluster = $this->connectCluster();
        $bucket = $cluster->bucket($this->env()->bucketName());
        $options = WaitUntilReadyOptions::build()->serviceTypes(['not_a_service']);

        $this->expectException(InvalidArgumentException::class);
        $bucket->waitUntilReady(5_000, $options);
    }

    public function testClusterWaitUntilReadyUnavailableServiceTimesOut()
    {
        $cluster = $this->connectClusterUnique();
        $missingService = $this->findUnavailableService($cluster);
        if ($missingService === null) {
            $this->markTestSkipped('All known services are available on this cluster');
        }

        $options = WaitUntilReadyOptions::build()->serviceTypes([$missingService]);

        $this->expectException(UnambiguousTimeoutException::class);
        $cluster->waitUntilReady(500, $options);
    }

    public function testBucketWaitUntilReadyUnavailableServiceTimesOut()
    {
        $cluster = $this->connectClusterUnique();
        $missingService = $this->findUnavailableService($cluster);
        if ($missingService === null) {
            $this->markTestSkipped('All known services are available on this cluster');
        }

        $bucket = $cluster->bucket($this->env()->bucketName());
        $options = WaitUntilReadyOptions::build()->serviceTypes([$missingService]);

        $this->expectException(UnambiguousTimeoutException::class);
        $bucket->waitUntilReady(500, $options);
    }

    private function findUnavailableService($cluster): ?string
    {
        $ping = $cluster->ping();
        $available = $ping['services'] ?? [];
        $candidates = [
            ServiceType::EVENTING,
            ServiceType::ANALYTICS,
            ServiceType::SEARCH,
            ServiceType::QUERY,
            ServiceType::VIEWS,
        ];
        foreach ($candidates as $service) {
            if (empty($available[$service])) {
                return $service;
            }
        }
        return null;
    }
}
