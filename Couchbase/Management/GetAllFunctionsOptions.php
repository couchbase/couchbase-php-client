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

use Couchbase\RequestSpan;

/**
 * @since 4.7.0
 */
class GetAllFunctionsOptions
{
    private ?int $timeoutMilliseconds = null;
    private ?RequestSpan $parentSpan = null;

    /**
     * Static helper to keep code more readable.
     *
     * @return GetAllFunctionsOptions
     * @since 4.7.0
     */
    public static function build(): GetAllFunctionsOptions
    {
        return new GetAllFunctionsOptions();
    }

    /**
     * Sets the operation timeout in milliseconds.
     *
     * @param int $milliseconds the operation timeout to apply
     * @return GetAllFunctionsOptions
     * @since 4.7.0
     */
    public function timeout(int $milliseconds): GetAllFunctionsOptions
    {
        $this->timeoutMilliseconds = $milliseconds;
        return $this;
    }

    /**
     * Sets the parent span.
     *
     * @param RequestSpan $parentSpan the parent span
     * @return GetAllFunctionsOptions
     * @since 4.7.0
     */
    public function parentSpan(RequestSpan $parentSpan): GetAllFunctionsOptions
    {
        $this->parentSpan = $parentSpan;
        return $this;
    }

    /**
     * @internal
     */
    public static function getParentSpan(?GetAllFunctionsOptions $options): ?RequestSpan
    {
        return $options?->parentSpan;
    }

    /**
     * @internal
     * @param GetAllFunctionsOptions|null $options
     * @return array
     * @since 4.7.0
     */
    public static function export(?GetAllFunctionsOptions $options): array
    {
        if ($options === null) {
            return [];
        }
        return [
            'timeoutMilliseconds' => $options->timeoutMilliseconds,
        ];
    }
}
