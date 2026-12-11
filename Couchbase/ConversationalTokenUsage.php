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
 * Token counters reported by a Conversational Query response.
 *
 * @since 4.7.0
 */
class ConversationalTokenUsage
{
    private ?int $promptTokens = null;
    private ?int $completionTokens = null;
    private ?int $totalTokens = null;

    /**
     * @internal
     *
     * @param array $usage
     */
    public function __construct(array $usage)
    {
        if (array_key_exists("promptTokens", $usage)) {
            $this->promptTokens = $usage["promptTokens"];
        }
        if (array_key_exists("completionTokens", $usage)) {
            $this->completionTokens = $usage["completionTokens"];
        }
        if (array_key_exists("totalTokens", $usage)) {
            $this->totalTokens = $usage["totalTokens"];
        }
    }

    public function promptTokens(): ?int
    {
        return $this->promptTokens;
    }

    public function completionTokens(): ?int
    {
        return $this->completionTokens;
    }

    public function totalTokens(): ?int
    {
        return $this->totalTokens;
    }
}
