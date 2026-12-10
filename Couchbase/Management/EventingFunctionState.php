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
 * Runtime state of a single Eventing function.
 *
 * @since 4.7.0
 */
class EventingFunctionState
{
    private const KNOWN_STATUSES = [
        EventingFunctionStatus::UNDEPLOYED,
        EventingFunctionStatus::DEPLOYING,
        EventingFunctionStatus::DEPLOYED,
        EventingFunctionStatus::UNDEPLOYING,
        EventingFunctionStatus::PAUSED,
        EventingFunctionStatus::PAUSING,
        EventingFunctionStatus::RESUMING,
    ];

    private string $name;
    private string $status;
    private int $numBootstrappingNodes;
    private int $numDeployedNodes;
    private string $deploymentStatus;
    private string $processingStatus;

    /**
     * @internal
     */
    private function __construct(
        string $name,
        string $status,
        int $numBootstrappingNodes,
        int $numDeployedNodes,
        string $deploymentStatus,
        string $processingStatus
    )
    {
        $this->name = $name;
        $this->status = $status;
        $this->numBootstrappingNodes = $numBootstrappingNodes;
        $this->numDeployedNodes = $numDeployedNodes;
        $this->deploymentStatus = $deploymentStatus;
        $this->processingStatus = $processingStatus;
    }

    /**
     * Gets the name of the Eventing function.
     *
     * @return string
     * @since 4.7.0
     */
    public function name(): string
    {
        return $this->name;
    }

    /**
     * Gets the composite status of the Eventing function.
     *
     * @return string
     * @see EventingFunctionStatus
     * @since 4.7.0
     */
    public function status(): string
    {
        return $this->status;
    }

    /**
     * Gets the number of nodes currently bootstrapping this function.
     *
     * @return int
     * @since 4.7.0
     */
    public function numBootstrappingNodes(): int
    {
        return $this->numBootstrappingNodes;
    }

    /**
     * Gets the number of nodes where this function is deployed.
     *
     * @return int
     * @since 4.7.0
     */
    public function numDeployedNodes(): int
    {
        return $this->numDeployedNodes;
    }

    /**
     * Gets the deployment status.
     *
     * @return string
     * @see EventingFunctionDeploymentStatus
     * @since 4.7.0
     */
    public function deploymentStatus(): string
    {
        return $this->deploymentStatus;
    }

    /**
     * Gets the processing status.
     *
     * @return string
     * @see EventingFunctionProcessingStatus
     * @since 4.7.0
     */
    public function processingStatus(): string
    {
        return $this->processingStatus;
    }

    /**
     * @internal
     * @param array $data
     * @return EventingFunctionState
     * @since 4.7.0
     */
    public static function import(array $data): EventingFunctionState
    {
        $rawStatus = $data['status'] ?? EventingFunctionStatus::UNKNOWN;
        $status = in_array($rawStatus, self::KNOWN_STATUSES, true)
            ? $rawStatus
            : EventingFunctionStatus::UNKNOWN;

        return new EventingFunctionState(
            $data['name'],
            $status,
            (int) ($data['numBootstrappingNodes'] ?? 0),
            (int) ($data['numDeployedNodes'] ?? 0),
            $data['deploymentStatus'] ?? EventingFunctionDeploymentStatus::UNDEPLOYED,
            $data['processingStatus'] ?? EventingFunctionProcessingStatus::PAUSED
        );
    }
}
