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

use Couchbase\Exception\BucketNotFoundException;
use Couchbase\Exception\CollectionNotFoundException;
use Couchbase\Exception\EventingFunctionCompilationFailureException;
use Couchbase\Exception\EventingFunctionDeployedException;
use Couchbase\Exception\EventingFunctionIdenticalKeyspaceException;
use Couchbase\Exception\EventingFunctionNotBootstrappedException;
use Couchbase\Exception\EventingFunctionNotDeployedException;
use Couchbase\Exception\EventingFunctionNotFoundException;
use Couchbase\Exception\EventingFunctionPausedException;
use Couchbase\Observability\ObservabilityConstants;
use Couchbase\Observability\ObservabilityContext;
use Couchbase\Observability\ObservabilityHandler;

/**
 * Manages Eventing functions scoped to a specific bucket and scope.
 *
 * Requires Couchbase Server 7.1 or later.
 *
 * @since 4.7.0
 */
class ScopeEventingFunctionManager implements ScopeEventingFunctionManagerInterface
{
    /**
     * @var resource
     */
    private $core;

    private string $bucketName;
    private string $scopeName;
    private ObservabilityContext $observability;

    /**
     * @param resource $core
     * @param string $bucketName
     * @param string $scopeName
     * @param ObservabilityContext $observability
     *
     * @internal
     * @since 4.7.0
     */
    public function __construct($core, string $bucketName, string $scopeName, ObservabilityContext $observability)
    {
        $this->core = $core;
        $this->bucketName = $bucketName;
        $this->scopeName = $scopeName;
        $this->observability = ObservabilityContext::from(
            $observability,
            bucketName: $bucketName,
            scopeName: $scopeName,
            service: ObservabilityConstants::ATTR_VALUE_SERVICE_EVENTING
        );
    }

    /**
     * Inserts or updates an Eventing function in this manager's scope.
     *
     * @param EventingFunction $function
     * @param UpsertFunctionOptions|null $options
     *
     * @throws EventingFunctionCompilationFailureException
     * @throws CollectionNotFoundException
     * @throws BucketNotFoundException
     * @throws EventingFunctionIdenticalKeyspaceException
     * @since 4.7.0
     */
    public function upsertFunction(EventingFunction $function, ?UpsertFunctionOptions $options = null): void
    {
        $this->observability->recordOperation(
            ObservabilityConstants::OP_EM_UPSERT_FUNCTION,
            UpsertFunctionOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($function, $options) {
                \Couchbase\Extension\eventingUpsertFunction(
                    $this->core,
                    EventingFunction::export($function),
                    $this->withScope(UpsertFunctionOptions::export($options)),
                    $obsHandler->getCoreSpansArray()
                );
            }
        );
    }

    /**
     * Drops an Eventing function from this manager's scope.
     *
     * @param string $name
     * @param DropFunctionOptions|null $options
     *
     * @throws EventingFunctionNotFoundException
     * @throws EventingFunctionNotDeployedException
     * @throws EventingFunctionDeployedException
     * @since 4.7.0
     */
    public function dropFunction(string $name, ?DropFunctionOptions $options = null): void
    {
        $this->observability->recordOperation(
            ObservabilityConstants::OP_EM_DROP_FUNCTION,
            DropFunctionOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($name, $options) {
                \Couchbase\Extension\eventingDropFunction(
                    $this->core,
                    $name,
                    $this->withScope(DropFunctionOptions::export($options)),
                    $obsHandler->getCoreSpansArray()
                );
            }
        );
    }

    /**
     * Deploys an Eventing function in this manager's scope.
     *
     * @param string $name
     * @param DeployFunctionOptions|null $options
     *
     * @throws EventingFunctionNotFoundException
     * @throws EventingFunctionNotBootstrappedException
     * @since 4.7.0
     */
    public function deployFunction(string $name, ?DeployFunctionOptions $options = null): void
    {
        $this->observability->recordOperation(
            ObservabilityConstants::OP_EM_DEPLOY_FUNCTION,
            DeployFunctionOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($name, $options) {
                \Couchbase\Extension\eventingDeployFunction(
                    $this->core,
                    $name,
                    $this->withScope(DeployFunctionOptions::export($options)),
                    $obsHandler->getCoreSpansArray()
                );
            }
        );
    }

    /**
     * Undeploys an Eventing function in this manager's scope.
     *
     * @param string $name
     * @param UndeployFunctionOptions|null $options
     *
     * @throws EventingFunctionNotFoundException
     * @throws EventingFunctionNotDeployedException
     * @since 4.7.0
     */
    public function undeployFunction(string $name, ?UndeployFunctionOptions $options = null): void
    {
        $this->observability->recordOperation(
            ObservabilityConstants::OP_EM_UNDEPLOY_FUNCTION,
            UndeployFunctionOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($name, $options) {
                \Couchbase\Extension\eventingUndeployFunction(
                    $this->core,
                    $name,
                    $this->withScope(UndeployFunctionOptions::export($options)),
                    $obsHandler->getCoreSpansArray()
                );
            }
        );
    }

    /**
     * Pauses a deployed Eventing function in this manager's scope.
     *
     * @param string $name
     * @param PauseFunctionOptions|null $options
     *
     * @throws EventingFunctionNotFoundException
     * @throws EventingFunctionNotBootstrappedException
     * @throws EventingFunctionPausedException
     * @since 4.7.0
     */
    public function pauseFunction(string $name, ?PauseFunctionOptions $options = null): void
    {
        $this->observability->recordOperation(
            ObservabilityConstants::OP_EM_PAUSE_FUNCTION,
            PauseFunctionOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($name, $options) {
                \Couchbase\Extension\eventingPauseFunction(
                    $this->core,
                    $name,
                    $this->withScope(PauseFunctionOptions::export($options)),
                    $obsHandler->getCoreSpansArray()
                );
            }
        );
    }

    /**
     * Resumes a paused Eventing function in this manager's scope.
     *
     * @param string $name
     * @param ResumeFunctionOptions|null $options
     *
     * @throws EventingFunctionNotFoundException
     * @throws EventingFunctionNotDeployedException
     * @throws EventingFunctionDeployedException
     * @since 4.7.0
     */
    public function resumeFunction(string $name, ?ResumeFunctionOptions $options = null): void
    {
        $this->observability->recordOperation(
            ObservabilityConstants::OP_EM_RESUME_FUNCTION,
            ResumeFunctionOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($name, $options) {
                \Couchbase\Extension\eventingResumeFunction(
                    $this->core,
                    $name,
                    $this->withScope(ResumeFunctionOptions::export($options)),
                    $obsHandler->getCoreSpansArray()
                );
            }
        );
    }

    /**
     * Fetches an Eventing function by name from this manager's scope.
     *
     * @param string $name
     * @param GetFunctionOptions|null $options
     * @return EventingFunction
     *
     * @throws EventingFunctionNotFoundException
     * @since 4.7.0
     */
    public function getFunction(string $name, ?GetFunctionOptions $options = null): EventingFunction
    {
        return $this->observability->recordOperation(
            ObservabilityConstants::OP_EM_GET_FUNCTION,
            GetFunctionOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($name, $options) {
                $result = \Couchbase\Extension\eventingGetFunction(
                    $this->core,
                    $name,
                    $this->withScope(GetFunctionOptions::export($options)),
                    $obsHandler->getCoreSpansArray()
                );
                return EventingFunction::import($result);
            }
        );
    }

    /**
     * Fetches all Eventing functions belonging to this manager's scope.
     *
     * @param GetAllFunctionsOptions|null $options
     * @return EventingFunction[]
     * @since 4.7.0
     */
    public function getAllFunctions(?GetAllFunctionsOptions $options = null): array
    {
        return $this->observability->recordOperation(
            ObservabilityConstants::OP_EM_GET_ALL_FUNCTIONS,
            GetAllFunctionsOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($options) {
                $result = \Couchbase\Extension\eventingGetAllFunctions(
                    $this->core,
                    $this->withScope(GetAllFunctionsOptions::export($options)),
                    $obsHandler->getCoreSpansArray()
                );
                $functions = [];
                foreach ($result as $function) {
                    $functions[] = EventingFunction::import($function);
                }
                return $functions;
            }
        );
    }

    /**
     * Fetches the runtime status of all Eventing functions in this manager's scope.
     *
     * @param FunctionsStatusOptions|null $options
     * @return EventingStatus
     * @since 4.7.0
     */
    public function functionsStatus(?FunctionsStatusOptions $options = null): EventingStatus
    {
        return $this->observability->recordOperation(
            ObservabilityConstants::OP_EM_FUNCTIONS_STATUS,
            FunctionsStatusOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($options) {
                $result = \Couchbase\Extension\eventingGetStatus(
                    $this->core,
                    $this->withScope(FunctionsStatusOptions::export($options)),
                    $obsHandler->getCoreSpansArray()
                );
                return EventingStatus::import($result);
            }
        );
    }

    /**
     * Attaches the manager's bucket and scope to exported extension options.
     *
     * @param array $options
     * @return array
     */
    private function withScope(array $options): array
    {
        $options['bucketName'] = $this->bucketName;
        $options['scopeName'] = $this->scopeName;
        return $options;
    }
}
