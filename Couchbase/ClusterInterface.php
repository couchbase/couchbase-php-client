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

namespace Couchbase;

use Couchbase\Management\BucketManagerInterface;
use Couchbase\Management\QueryIndexManagerInterface;
use Couchbase\Management\UserManagerInterface;
use Couchbase\Management\AnalyticsIndexManagerInterface;
use Couchbase\Management\EventingFunctionManagerInterface;
use Couchbase\Management\SearchIndexManagerInterface;

interface ClusterInterface
{
    public function bucket(string $name): BucketInterface;

    public function query(string $statement, ?QueryOptions $options = null): QueryResult;

    public function conversationalQuery(): ConversationalQueryInterface;

    public function analyticsQuery(string $statement, ?AnalyticsOptions $options = null): AnalyticsResult;

    public function searchQuery(string $indexName, SearchQuery $query, ?SearchOptions $options = null): SearchResult;

    public function setAuthenticator(Authenticator $authenticator): void;

    public function disconnect(): void;

    public function waitUntilReady(int $timeoutMilliseconds, ?WaitUntilReadyOptions $options = null): void;

    public function buckets(): BucketManagerInterface;

    public function users(): UserManagerInterface;

    public function analyticsIndexes(): AnalyticsIndexManagerInterface;

    public function queryIndexes(): QueryIndexManagerInterface;

    public function searchIndexes(): SearchIndexManagerInterface;

    public function eventingFunctions(): EventingFunctionManagerInterface;
}
