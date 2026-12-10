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
 * Bucket binding for an Eventing function.
 *
 * @since 4.7.0
 */
class EventingFunctionBucketBinding
{
    private string $alias;
    private EventingFunctionKeyspace $keyspace;
    private string $access;

    /**
     * @param string $alias symbolic name used in handler code
     * @param EventingFunctionKeyspace $keyspace target keyspace
     * @param string $access access mode, see {@link EventingFunctionBucketAccess}
     *
     * @since 4.7.0
     */
    public function __construct(
        string $alias,
        EventingFunctionKeyspace $keyspace,
        string $access = EventingFunctionBucketAccess::READ_WRITE
    )
    {
        $this->alias = $alias;
        $this->keyspace = $keyspace;
        $this->access = $access;
    }

    /**
     * Static helper to keep code more readable.
     *
     * @param string $alias symbolic name used in handler code
     * @param EventingFunctionKeyspace $keyspace target keyspace
     * @param string $access access mode, see {@link EventingFunctionBucketAccess}
     *
     * @return EventingFunctionBucketBinding
     * @since 4.7.0
     */
    public static function build(
        string $alias,
        EventingFunctionKeyspace $keyspace,
        string $access = EventingFunctionBucketAccess::READ_WRITE
    ): EventingFunctionBucketBinding
    {
        return new EventingFunctionBucketBinding($alias, $keyspace, $access);
    }

    /**
     * Gets the binding alias.
     *
     * @return string
     * @since 4.7.0
     */
    public function alias(): string
    {
        return $this->alias;
    }

    /**
     * Gets the bound keyspace.
     *
     * @return EventingFunctionKeyspace
     * @since 4.7.0
     */
    public function keyspace(): EventingFunctionKeyspace
    {
        return $this->keyspace;
    }

    /**
     * Gets the access mode.
     *
     * @return string
     * @see EventingFunctionBucketAccess
     * @since 4.7.0
     */
    public function access(): string
    {
        return $this->access;
    }

    /**
     * Sets the binding alias.
     *
     * @param string $alias
     * @return EventingFunctionBucketBinding
     * @since 4.7.0
     */
    public function setAlias(string $alias): EventingFunctionBucketBinding
    {
        $this->alias = $alias;
        return $this;
    }

    /**
     * Sets the bound keyspace.
     *
     * @param EventingFunctionKeyspace $keyspace
     * @return EventingFunctionBucketBinding
     * @since 4.7.0
     */
    public function setKeyspace(EventingFunctionKeyspace $keyspace): EventingFunctionBucketBinding
    {
        $this->keyspace = $keyspace;
        return $this;
    }

    /**
     * Sets the access mode.
     *
     * @param string $access
     * @return EventingFunctionBucketBinding
     * @see EventingFunctionBucketAccess
     * @since 4.7.0
     */
    public function setAccess(string $access): EventingFunctionBucketBinding
    {
        $this->access = $access;
        return $this;
    }

    /**
     * @internal
     * @param EventingFunctionBucketBinding $binding
     * @return array
     * @since 4.7.0
     */
    public static function export(EventingFunctionBucketBinding $binding): array
    {
        return [
            'alias' => $binding->alias,
            'keyspace' => EventingFunctionKeyspace::export($binding->keyspace),
            'access' => $binding->access,
        ];
    }

    /**
     * @internal
     * @param array $data
     * @return EventingFunctionBucketBinding
     * @since 4.7.0
     */
    public static function import(array $data): EventingFunctionBucketBinding
    {
        return new EventingFunctionBucketBinding(
            $data['alias'],
            EventingFunctionKeyspace::import($data['keyspace']),
            $data['access'] ?? EventingFunctionBucketAccess::READ_WRITE
        );
    }
}
