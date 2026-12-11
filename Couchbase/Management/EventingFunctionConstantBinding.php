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
 * Constant binding for an Eventing function.
 *
 * @since 4.7.0
 */
class EventingFunctionConstantBinding
{
    private string $alias;
    private string $literal;

    /**
     * @param string $alias constant alias name
     * @param string $literal literal value bound to the alias
     *
     * @since 4.7.0
     */
    public function __construct(string $alias, string $literal)
    {
        $this->alias = $alias;
        $this->literal = $literal;
    }

    /**
     * Static helper to keep code more readable.
     *
     * @param string $alias constant alias name
     * @param string $literal literal value bound to the alias
     *
     * @return EventingFunctionConstantBinding
     * @since 4.7.0
     */
    public static function build(string $alias, string $literal): EventingFunctionConstantBinding
    {
        return new EventingFunctionConstantBinding($alias, $literal);
    }

    /**
     * Gets the constant alias name.
     *
     * @return string
     * @since 4.7.0
     */
    public function alias(): string
    {
        return $this->alias;
    }

    /**
     * Gets the literal value.
     *
     * @return string
     * @since 4.7.0
     */
    public function literal(): string
    {
        return $this->literal;
    }

    /**
     * Sets the constant alias name.
     *
     * @param string $alias
     * @return EventingFunctionConstantBinding
     * @since 4.7.0
     */
    public function setAlias(string $alias): EventingFunctionConstantBinding
    {
        $this->alias = $alias;
        return $this;
    }

    /**
     * Sets the literal value.
     *
     * @param string $literal
     * @return EventingFunctionConstantBinding
     * @since 4.7.0
     */
    public function setLiteral(string $literal): EventingFunctionConstantBinding
    {
        $this->literal = $literal;
        return $this;
    }

    /**
     * @internal
     * @param EventingFunctionConstantBinding $binding
     * @return array
     * @since 4.7.0
     */
    public static function export(EventingFunctionConstantBinding $binding): array
    {
        return [
            'alias' => $binding->alias,
            'literal' => $binding->literal,
        ];
    }

    /**
     * @internal
     * @param array $data
     * @return EventingFunctionConstantBinding
     * @since 4.7.0
     */
    public static function import(array $data): EventingFunctionConstantBinding
    {
        return new EventingFunctionConstantBinding($data['alias'], $data['literal']);
    }
}
