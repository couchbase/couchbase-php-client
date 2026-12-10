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

use Couchbase\Exception\CouchbaseException;
use Couchbase\Exception\InvalidArgumentException;
use Couchbase\Exception\TimeoutException;
use Couchbase\Management\ScopeEventingFunctionManager;
use Couchbase\Management\ScopeEventingFunctionManagerInterface;
use Couchbase\Management\ScopeSearchIndexManager;
use Couchbase\Management\ScopeSearchIndexManagerInterface;
use Couchbase\Observability\ObservabilityConstants;
use Couchbase\Observability\ObservabilityHandler;
use Couchbase\Observability\ObservabilityContext;

/**
 * Scope is an object for providing access to collections.
 */
class Scope implements ScopeInterface
{
    private string $bucketName;
    private string $name;
    /**
     * @var resource
     */
    private $core;

    private ObservabilityContext $observability;

    /**
     * @param string $name
     * @param string $bucketName
     * @param resource $core
     * @param ObservabilityContext $observability
     *
     * @internal
     *
     * @since 4.0.0
     */
    public function __construct(string $name, string $bucketName, $core, ObservabilityContext $observability)
    {
        $this->name = $name;
        $this->bucketName = $bucketName;
        $this->core = $core;
        $this->observability = ObservabilityContext::from(
            $observability,
            bucketName: $bucketName,
            scopeName:$name
        );
    }

    /**
     * Returns the name of the scope.
     *
     * @return string
     * @since 4.0.0
     */
    public function name(): string
    {
        return $this->name;
    }

    /**
     * Returns a new Collection object representing the collection specified.
     *
     * @param string $name the name of the collection
     *
     * @return Collection
     * @since 4.0.0
     */
    public function collection(string $name): CollectionInterface
    {
        return new Collection($name, $this->name, $this->bucketName, $this->core, $this->observability);
    }

    /**
     * Executes a N1QL query against the cluster with scopeName set implicitly.
     *
     * @param string $statement the N1QL query statement to execute
     * @param QueryOptions|null $options the options to use when executing the query
     *
     * @return QueryResult
     * @throws TimeoutException
     * @throws CouchbaseException
     * @since 4.0.0
     */
    public function query(string $statement, ?QueryOptions $options = null): QueryResult
    {
        return $this->observability->recordOperation(
            ObservabilityConstants::OP_QUERY,
            QueryOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($statement, $options) {
                $obsHandler->addService(ObservabilityConstants::ATTR_VALUE_SERVICE_QUERY);
                $obsHandler->addQueryStatement($statement, $options);

                $result = \Couchbase\Extension\query(
                    $this->core,
                    $statement,
                    QueryOptions::export($options, $this->name, $this->bucketName),
                    $obsHandler->getCoreSpansArray()
                );

                return new QueryResult($result, QueryOptions::getTranscoder($options));
            }
        );
    }

    /**
     * Executes an analytics query against the cluster with scopeName set implicitly.
     *
     * @param string $statement the analytics query statement to execute
     * @param AnalyticsOptions|null $options the options to use when executing the query
     *
     * @return AnalyticsResult
     * @throws TimeoutException
     * @throws CouchbaseException
     * @since 4.0.0
     */
    public function analyticsQuery(string $statement, ?AnalyticsOptions $options = null): AnalyticsResult
    {
        return $this->observability->recordOperation(
            ObservabilityConstants::OP_ANALYTICS_QUERY,
            AnalyticsOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($statement, $options) {
                $obsHandler->addService(ObservabilityConstants::ATTR_VALUE_SERVICE_ANALYTICS);
                $obsHandler->addQueryStatement($statement, $options);

                $result = \Couchbase\Extension\analyticsQuery(
                    $this->core,
                    $statement,
                    AnalyticsOptions::export($options, $this->name, $this->bucketName),
                    $obsHandler->getCoreSpansArray()
                );

                return new AnalyticsResult($result, AnalyticsOptions::getTranscoder($options));
            }
        );
    }

    /**
     * Executes a search query against the full text search services.
     *
     * This can be used to perform a traditional FTS query, and/or a vector search.
     *
     * @param string $indexName the scope-level fts index to use for the search request
     * @param SearchRequest $request The search request to run
     * @param SearchOptions|null $options The options to use when executing the search request
     *
     * @return SearchResult
     * @throws InvalidArgumentException
     * @since 4.1.7
     */
    public function search(string $indexName, SearchRequest $request, ?SearchOptions $options = null): SearchResult
    {
        return $this->observability->recordOperation(
            ObservabilityConstants::OP_SEARCH_QUERY,
            SearchOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($indexName, $request, $options) {
                $obsHandler->addService(ObservabilityConstants::ATTR_VALUE_SERVICE_SEARCH);

                $exportedRequest = SearchRequest::export($request);
                $exportedOptions = SearchOptions::export($options);

                $exportedOptions['bucketName'] = $this->bucketName;
                $exportedOptions['scopeName'] = $this->name;

                $exportedOptions["showRequest"] = false;
                $query = $exportedRequest['searchQuery'];

                if (!$exportedRequest['vectorSearch']) {
                    $result = \Couchbase\Extension\searchQuery(
                        $this->core,
                        $indexName,
                        json_encode($query),
                        $exportedOptions,
                        $obsHandler->getCoreSpansArray()
                    );
                    return new SearchResult($result);
                }

                $vectorSearch = $exportedRequest['vectorSearch'];
                $result = \Couchbase\Extension\vectorSearch(
                    $this->core,
                    $indexName,
                    json_encode($query),
                    json_encode($vectorSearch),
                    $exportedOptions,
                    VectorSearchOptions::export($vectorSearch->options()),
                    $obsHandler->getCoreSpansArray()
                );
                return new SearchResult($result);
            }
        );
    }

    /**
     * Provides access to search index management services at the scope level
     *
     * @return ScopeSearchIndexManagerInterface
     *
     * @since 4.1.7
     */
    public function searchIndexes(): ScopeSearchIndexManagerInterface
    {
        return new ScopeSearchIndexManager($this->core, $this->bucketName, $this->name, $this->observability);
    }

    /**
     * Provides access to Eventing function management services at the scope level.
     *
     * Requires Couchbase Server 7.1 or later.
     *
     * @return ScopeEventingFunctionManagerInterface
     * @since 4.7.0
     */
    public function eventingFunctions(): ScopeEventingFunctionManagerInterface
    {
        return new ScopeEventingFunctionManager($this->core, $this->bucketName, $this->name, $this->observability);
    }
}
