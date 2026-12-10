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

namespace Couchbase;

/**
 * Identifies a collection keyspace passed to Conversational Query operations.
 *
 * @since 4.7.0
 */
class ConversationalKeyspace
{
    private string $bucketName;
    private string $scopeName;
    private string $collectionName;

    /**
     * @param string $bucketName bucket name
     * @param string $scopeName scope name
     * @param string $collectionName collection name
     *
     * @since 4.7.0
     */
    public function __construct(string $bucketName, string $scopeName, string $collectionName)
    {
        $this->bucketName = $bucketName;
        $this->scopeName = $scopeName;
        $this->collectionName = $collectionName;
    }

    /**
     * Creates a keyspace from an existing Collection.
     *
     * @param CollectionInterface $collection target collection
     *
     * @return ConversationalKeyspace
     * @since 4.7.0
     */
    public static function fromCollection(CollectionInterface $collection): ConversationalKeyspace
    {
        return new ConversationalKeyspace(
            $collection->bucketName(),
            $collection->scopeName(),
            $collection->name()
        );
    }

    public function bucketName(): string
    {
        return $this->bucketName;
    }

    public function scopeName(): string
    {
        return $this->scopeName;
    }

    public function collectionName(): string
    {
        return $this->collectionName;
    }

    /**
     * @internal
     */
    public function export(): array
    {
        return [
            'bucketName' => $this->bucketName,
            'scopeName' => $this->scopeName,
            'collectionName' => $this->collectionName,
        ];
    }
}
