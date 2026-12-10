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
 * Definition of a Couchbase Eventing function.
 *
 * Function scope is contextual to the manager used to access the function and is not a property
 * of this class.
 *
 * @since 4.7.0
 */
class EventingFunction
{
    private string $name;
    private string $code;
    private EventingFunctionKeyspace $metadataKeyspace;
    private EventingFunctionKeyspace $sourceKeyspace;
    private ?string $version = null;
    private ?bool $enforceSchema = null;
    private ?int $handlerUuid = null;
    private ?string $functionInstanceId = null;
    /**
     * @var EventingFunctionBucketBinding[]
     */
    private array $bucketBindings = [];
    /**
     * @var EventingFunctionUrlBinding[]
     */
    private array $urlBindings = [];
    /**
     * @var EventingFunctionConstantBinding[]
     */
    private array $constantBindings = [];
    private EventingFunctionSettings $settings;

    /**
     * @param string $name the function name
     * @param string $code JavaScript handler source code
     * @param EventingFunctionKeyspace $metadataKeyspace keyspace storing function execution metadata
     * @param EventingFunctionKeyspace $sourceKeyspace keyspace watched for document mutations
     * @param EventingFunctionSettings|null $settings optional function settings
     *
     * @since 4.7.0
     */
    public function __construct(
        string $name,
        string $code,
        EventingFunctionKeyspace $metadataKeyspace,
        EventingFunctionKeyspace $sourceKeyspace,
        ?EventingFunctionSettings $settings = null
    )
    {
        $this->name = $name;
        $this->code = $code;
        $this->metadataKeyspace = $metadataKeyspace;
        $this->sourceKeyspace = $sourceKeyspace;
        $this->settings = $settings ?? new EventingFunctionSettings();
    }

    /**
     * Static helper to keep code more readable.
     *
     * @param string $name the function name
     * @param string $code JavaScript handler source code
     * @param EventingFunctionKeyspace $metadataKeyspace keyspace storing function execution metadata
     * @param EventingFunctionKeyspace $sourceKeyspace keyspace watched for document mutations
     * @param EventingFunctionSettings|null $settings optional function settings
     *
     * @return EventingFunction
     * @since 4.7.0
     */
    public static function build(
        string $name,
        string $code,
        EventingFunctionKeyspace $metadataKeyspace,
        EventingFunctionKeyspace $sourceKeyspace,
        ?EventingFunctionSettings $settings = null
    ): EventingFunction
    {
        return new EventingFunction($name, $code, $metadataKeyspace, $sourceKeyspace, $settings);
    }

    /**
     * Gets the function name.
     *
     * @return string
     * @since 4.7.0
     */
    public function name(): string
    {
        return $this->name;
    }

    /**
     * Gets the handler JavaScript source code.
     *
     * @return string
     * @since 4.7.0
     */
    public function code(): string
    {
        return $this->code;
    }

    /**
     * Gets the metadata keyspace.
     *
     * @return EventingFunctionKeyspace
     * @since 4.7.0
     */
    public function metadataKeyspace(): EventingFunctionKeyspace
    {
        return $this->metadataKeyspace;
    }

    /**
     * Gets the source keyspace.
     *
     * @return EventingFunctionKeyspace
     * @since 4.7.0
     */
    public function sourceKeyspace(): EventingFunctionKeyspace
    {
        return $this->sourceKeyspace;
    }

    /**
     * Gets the server-populated function version.
     *
     * @return string|null
     * @since 4.7.0
     */
    public function version(): ?string
    {
        return $this->version;
    }

    /**
     * Whether strict schema enforcement is enabled.
     *
     * @return bool|null
     * @since 4.7.0
     */
    public function enforceSchema(): ?bool
    {
        return $this->enforceSchema;
    }

    /**
     * Gets the server-generated handler UUID.
     *
     * @return int|null
     * @since 4.7.0
     */
    public function handlerUuid(): ?int
    {
        return $this->handlerUuid;
    }

    /**
     * Gets the server-generated function instance ID.
     *
     * @return string|null
     * @since 4.7.0
     */
    public function functionInstanceId(): ?string
    {
        return $this->functionInstanceId;
    }

    /**
     * Gets the bucket bindings.
     *
     * @return EventingFunctionBucketBinding[]
     * @since 4.7.0
     */
    public function bucketBindings(): array
    {
        return $this->bucketBindings;
    }

    /**
     * Gets the URL bindings.
     *
     * @return EventingFunctionUrlBinding[]
     * @since 4.7.0
     */
    public function urlBindings(): array
    {
        return $this->urlBindings;
    }

    /**
     * Gets the constant bindings.
     *
     * @return EventingFunctionConstantBinding[]
     * @since 4.7.0
     */
    public function constantBindings(): array
    {
        return $this->constantBindings;
    }

    /**
     * Gets the function settings.
     *
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function settings(): EventingFunctionSettings
    {
        return $this->settings;
    }

    /**
     * Sets the function name.
     *
     * @param string $name
     * @return EventingFunction
     * @since 4.7.0
     */
    public function setName(string $name): EventingFunction
    {
        $this->name = $name;
        return $this;
    }

    /**
     * Sets the handler JavaScript source code.
     *
     * @param string $code
     * @return EventingFunction
     * @since 4.7.0
     */
    public function setCode(string $code): EventingFunction
    {
        $this->code = $code;
        return $this;
    }

    /**
     * Sets the metadata keyspace.
     *
     * @param EventingFunctionKeyspace $metadataKeyspace
     * @return EventingFunction
     * @since 4.7.0
     */
    public function setMetadataKeyspace(EventingFunctionKeyspace $metadataKeyspace): EventingFunction
    {
        $this->metadataKeyspace = $metadataKeyspace;
        return $this;
    }

    /**
     * Sets the source keyspace.
     *
     * @param EventingFunctionKeyspace $sourceKeyspace
     * @return EventingFunction
     * @since 4.7.0
     */
    public function setSourceKeyspace(EventingFunctionKeyspace $sourceKeyspace): EventingFunction
    {
        $this->sourceKeyspace = $sourceKeyspace;
        return $this;
    }

    /**
     * Sets whether strict schema enforcement is enabled.
     *
     * @param bool $enforceSchema
     * @return EventingFunction
     * @since 4.7.0
     */
    public function setEnforceSchema(bool $enforceSchema): EventingFunction
    {
        $this->enforceSchema = $enforceSchema;
        return $this;
    }

    /**
     * Replaces the list of bucket bindings.
     *
     * @param EventingFunctionBucketBinding[] $bucketBindings
     * @return EventingFunction
     * @since 4.7.0
     */
    public function setBucketBindings(array $bucketBindings): EventingFunction
    {
        $this->bucketBindings = array_values($bucketBindings);
        return $this;
    }

    /**
     * Appends a bucket binding.
     *
     * @param EventingFunctionBucketBinding $binding
     * @return EventingFunction
     * @since 4.7.0
     */
    public function addBucketBinding(EventingFunctionBucketBinding $binding): EventingFunction
    {
        $this->bucketBindings[] = $binding;
        return $this;
    }

    /**
     * Replaces the list of URL bindings.
     *
     * @param EventingFunctionUrlBinding[] $urlBindings
     * @return EventingFunction
     * @since 4.7.0
     */
    public function setUrlBindings(array $urlBindings): EventingFunction
    {
        $this->urlBindings = array_values($urlBindings);
        return $this;
    }

    /**
     * Appends a URL binding.
     *
     * @param EventingFunctionUrlBinding $binding
     * @return EventingFunction
     * @since 4.7.0
     */
    public function addUrlBinding(EventingFunctionUrlBinding $binding): EventingFunction
    {
        $this->urlBindings[] = $binding;
        return $this;
    }

    /**
     * Replaces the list of constant bindings.
     *
     * @param EventingFunctionConstantBinding[] $constantBindings
     * @return EventingFunction
     * @since 4.7.0
     */
    public function setConstantBindings(array $constantBindings): EventingFunction
    {
        $this->constantBindings = array_values($constantBindings);
        return $this;
    }

    /**
     * Appends a constant binding.
     *
     * @param EventingFunctionConstantBinding $binding
     * @return EventingFunction
     * @since 4.7.0
     */
    public function addConstantBinding(EventingFunctionConstantBinding $binding): EventingFunction
    {
        $this->constantBindings[] = $binding;
        return $this;
    }

    /**
     * Sets the function settings.
     *
     * @param EventingFunctionSettings $settings
     * @return EventingFunction
     * @since 4.7.0
     */
    public function setSettings(EventingFunctionSettings $settings): EventingFunction
    {
        $this->settings = $settings;
        return $this;
    }

    /**
     * @internal
     * @param EventingFunction $function
     * @return array
     * @since 4.7.0
     */
    public static function export(EventingFunction $function): array
    {
        $exported = [
            'name' => $function->name,
            'code' => $function->code,
            'metadataKeyspace' => EventingFunctionKeyspace::export($function->metadataKeyspace),
            'sourceKeyspace' => EventingFunctionKeyspace::export($function->sourceKeyspace),
            'bucketBindings' => array_map(
                [EventingFunctionBucketBinding::class, 'export'],
                $function->bucketBindings
            ),
            'urlBindings' => array_map(
                [EventingFunctionUrlBinding::class, 'export'],
                $function->urlBindings
            ),
            'constantBindings' => array_map(
                [EventingFunctionConstantBinding::class, 'export'],
                $function->constantBindings
            ),
            'settings' => EventingFunctionSettings::export($function->settings),
        ];

        if ($function->version !== null) {
            $exported['version'] = $function->version;
        }
        if ($function->enforceSchema !== null) {
            $exported['enforceSchema'] = $function->enforceSchema;
        }
        if ($function->handlerUuid !== null) {
            $exported['handlerUuid'] = $function->handlerUuid;
        }
        if ($function->functionInstanceId !== null) {
            $exported['functionInstanceId'] = $function->functionInstanceId;
        }

        return $exported;
    }

    /**
     * @internal
     * @param array $data
     * @return EventingFunction
     * @since 4.7.0
     */
    public static function import(array $data): EventingFunction
    {
        $function = new EventingFunction(
            $data['name'],
            $data['code'],
            EventingFunctionKeyspace::import($data['metadataKeyspace']),
            EventingFunctionKeyspace::import($data['sourceKeyspace']),
            EventingFunctionSettings::import($data['settings'] ?? [])
        );

        if (array_key_exists('version', $data)) {
            $function->version = $data['version'];
        }
        if (array_key_exists('enforceSchema', $data)) {
            $function->enforceSchema = (bool) $data['enforceSchema'];
        }
        if (array_key_exists('handlerUuid', $data)) {
            $function->handlerUuid = (int) $data['handlerUuid'];
        }
        if (array_key_exists('functionInstanceId', $data)) {
            $function->functionInstanceId = $data['functionInstanceId'];
        }
        if (array_key_exists('bucketBindings', $data)) {
            $function->bucketBindings = array_map(
                [EventingFunctionBucketBinding::class, 'import'],
                $data['bucketBindings']
            );
        }
        if (array_key_exists('urlBindings', $data)) {
            $function->urlBindings = array_map(
                [EventingFunctionUrlBinding::class, 'import'],
                $data['urlBindings']
            );
        }
        if (array_key_exists('constantBindings', $data)) {
            $function->constantBindings = array_map(
                [EventingFunctionConstantBinding::class, 'import'],
                $data['constantBindings']
            );
        }

        return $function;
    }
}
