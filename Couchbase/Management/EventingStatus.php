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
 * Status of Eventing functions returned by {@link EventingFunctionManager::functionsStatus()}.
 *
 * @since 4.7.0
 */
class EventingStatus
{
    private int $numEventingNodes;
    /**
     * @var EventingFunctionState[]
     */
    private array $functions;

    /**
     * @internal
     * @param int $numEventingNodes
     * @param EventingFunctionState[] $functions
     */
    private function __construct(int $numEventingNodes, array $functions)
    {
        $this->numEventingNodes = $numEventingNodes;
        $this->functions = $functions;
    }

    /**
     * Gets the number of Eventing service nodes on the cluster.
     *
     * @return int
     * @since 4.7.0
     */
    public function numEventingNodes(): int
    {
        return $this->numEventingNodes;
    }

    /**
     * Gets the runtime state for each function in the manager's scope.
     *
     * @return EventingFunctionState[]
     * @since 4.7.0
     */
    public function functions(): array
    {
        return $this->functions;
    }

    /**
     * @internal
     * @param array $data
     * @return EventingStatus
     * @since 4.7.0
     */
    public static function import(array $data): EventingStatus
    {
        $functions = [];
        foreach ($data['functions'] ?? [] as $fn) {
            $functions[] = EventingFunctionState::import($fn);
        }
        return new EventingStatus((int) ($data['numEventingNodes'] ?? 0), $functions);
    }
}
