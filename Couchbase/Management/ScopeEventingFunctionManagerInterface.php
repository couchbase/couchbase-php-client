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
 * Interface for scope-level Eventing function management.
 *
 * Requires Couchbase Server 7.1 or later.
 *
 * @since 4.7.0
 */
interface ScopeEventingFunctionManagerInterface
{
    public function upsertFunction(EventingFunction $function, ?UpsertFunctionOptions $options = null): void;

    public function dropFunction(string $name, ?DropFunctionOptions $options = null): void;

    public function deployFunction(string $name, ?DeployFunctionOptions $options = null): void;

    public function undeployFunction(string $name, ?UndeployFunctionOptions $options = null): void;

    public function pauseFunction(string $name, ?PauseFunctionOptions $options = null): void;

    public function resumeFunction(string $name, ?ResumeFunctionOptions $options = null): void;

    public function getFunction(string $name, ?GetFunctionOptions $options = null): EventingFunction;

    /**
     * @param GetAllFunctionsOptions|null $options
     * @return EventingFunction[]
     */
    public function getAllFunctions(?GetAllFunctionsOptions $options = null): array;

    public function functionsStatus(?FunctionsStatusOptions $options = null): EventingStatus;
}
