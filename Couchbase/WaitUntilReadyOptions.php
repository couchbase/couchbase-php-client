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

/**
 * Options for {@link Cluster::waitUntilReady()} and {@link Bucket::waitUntilReady()}.
 *
 * @since 4.7.0
 */
class WaitUntilReadyOptions
{
    private ?string $desiredState = null;
    private ?array $serviceTypes = null;

    /**
     * Static helper to keep code more readable.
     *
     * @return WaitUntilReadyOptions
     * @since 4.7.0
     */
    public static function build(): WaitUntilReadyOptions
    {
        return new WaitUntilReadyOptions();
    }

    /**
     * Sets the target state to wait for. Defaults to {@link ClusterState::ONLINE}.
     *
     * Passing {@link ClusterState::OFFLINE} or an unknown value throws InvalidArgumentException.
     *
     * @param string $state one of the {@link ClusterState} constants
     *
     * @return WaitUntilReadyOptions
     * @see ClusterState
     * @since 4.7.0
     */
    public function desiredState(string $state): WaitUntilReadyOptions
    {
        $this->desiredState = $state;
        return $this;
    }

    /**
     * Customizes the list of services to check. When omitted or empty, all services reported by the
     * topology are checked.
     *
     * @param array<string> $serviceTypes one or more {@link ServiceType} constants
     *
     * @return WaitUntilReadyOptions
     * @see ServiceType
     * @since 4.7.0
     */
    public function serviceTypes(array $serviceTypes): WaitUntilReadyOptions
    {
        $this->serviceTypes = $serviceTypes;
        return $this;
    }

    /**
     * @internal
     *
     * @param WaitUntilReadyOptions|null $options
     *
     * @return array
     * @since 4.7.0
     */
    public static function export(?WaitUntilReadyOptions $options): array
    {
        if ($options === null) {
            return [];
        }
        return [
            'desiredState' => $options->desiredState,
            'serviceTypes' => $options->serviceTypes,
        ];
    }
}
