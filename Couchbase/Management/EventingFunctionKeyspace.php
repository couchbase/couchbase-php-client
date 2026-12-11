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

namespace Couchbase\Management;

/**
 * Keyspace identifying a bucket, optional scope, and optional collection for an Eventing function.
 *
 * @since 4.7.0
 */
class EventingFunctionKeyspace
{
    private string $bucket;
    private ?string $scope;
    private ?string $collection;

    /**
     * @param string $bucket the bucket name
     * @param string|null $scope optional scope name
     * @param string|null $collection optional collection name
     *
     * @since 4.7.0
     */
    public function __construct(string $bucket, ?string $scope = null, ?string $collection = null)
    {
        $this->bucket = $bucket;
        $this->scope = $scope;
        $this->collection = $collection;
    }

    /**
     * Static helper to keep code more readable.
     *
     * @param string $bucket the bucket name
     * @param string|null $scope optional scope name
     * @param string|null $collection optional collection name
     *
     * @return EventingFunctionKeyspace
     * @since 4.7.0
     */
    public static function build(string $bucket, ?string $scope = null, ?string $collection = null): EventingFunctionKeyspace
    {
        return new EventingFunctionKeyspace($bucket, $scope, $collection);
    }

    /**
     * Gets the bucket name.
     *
     * @return string
     * @since 4.7.0
     */
    public function bucket(): string
    {
        return $this->bucket;
    }

    /**
     * Gets the scope name.
     *
     * @return string|null
     * @since 4.7.0
     */
    public function scope(): ?string
    {
        return $this->scope;
    }

    /**
     * Gets the collection name.
     *
     * @return string|null
     * @since 4.7.0
     */
    public function collection(): ?string
    {
        return $this->collection;
    }

    /**
     * Sets the bucket name.
     *
     * @param string $bucket
     * @return EventingFunctionKeyspace
     * @since 4.7.0
     */
    public function setBucket(string $bucket): EventingFunctionKeyspace
    {
        $this->bucket = $bucket;
        return $this;
    }

    /**
     * Sets the scope name.
     *
     * @param string|null $scope
     * @return EventingFunctionKeyspace
     * @since 4.7.0
     */
    public function setScope(?string $scope): EventingFunctionKeyspace
    {
        $this->scope = $scope;
        return $this;
    }

    /**
     * Sets the collection name.
     *
     * @param string|null $collection
     * @return EventingFunctionKeyspace
     * @since 4.7.0
     */
    public function setCollection(?string $collection): EventingFunctionKeyspace
    {
        $this->collection = $collection;
        return $this;
    }

    /**
     * @internal
     * @param EventingFunctionKeyspace $keyspace
     * @return array
     * @since 4.7.0
     */
    public static function export(EventingFunctionKeyspace $keyspace): array
    {
        $exported = [
            'bucket' => $keyspace->bucket,
        ];
        if ($keyspace->scope !== null) {
            $exported['scope'] = $keyspace->scope;
        }
        if ($keyspace->collection !== null) {
            $exported['collection'] = $keyspace->collection;
        }
        return $exported;
    }

    /**
     * @internal
     * @param array $data
     * @return EventingFunctionKeyspace
     * @since 4.7.0
     */
    public static function import(array $data): EventingFunctionKeyspace
    {
        return new EventingFunctionKeyspace(
            $data['bucket'],
            $data['scope'] ?? null,
            $data['collection'] ?? null
        );
    }
}
