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
 * Metadata returned by a Conversational Query or chat lifecycle operation.
 *
 * @since 4.7.0
 */
class ConversationalMetaData
{
    private string $status;
    private string $requestId;
    private string $clientContextId;
    private ?string $profile = null;
    /**
     * @var QueryWarning[]
     */
    private array $warnings;
    private ?array $metrics = null;
    private ?ConversationalTokenUsage $requestTokens = null;
    private ?ConversationalTokenUsage $chatTokens = null;
    private ?int $naturalLanguageProcessingTime = null;
    private ?bool $generatedStatementExecuted = null;

    /**
     * @internal
     *
     * @param array $meta
     */
    public function __construct(array $meta)
    {
        $this->status = $meta["status"];
        $this->requestId = $meta["requestId"];
        $this->clientContextId = $meta["clientContextId"];
        if (array_key_exists("profile", $meta) && $meta["profile"] !== null) {
            $this->profile = $meta["profile"];
        }
        $this->warnings = [];
        if (array_key_exists("warnings", $meta) && is_array($meta["warnings"])) {
            foreach ($meta["warnings"] as $warning) {
                $this->warnings[] = new QueryWarning($warning);
            }
        }
        if (array_key_exists("metrics", $meta) && is_array($meta["metrics"])) {
            $this->metrics = $meta["metrics"];
        }
        if (array_key_exists("requestTokens", $meta) && is_array($meta["requestTokens"])) {
            $this->requestTokens = new ConversationalTokenUsage($meta["requestTokens"]);
        }
        if (array_key_exists("chatTokens", $meta) && is_array($meta["chatTokens"])) {
            $this->chatTokens = new ConversationalTokenUsage($meta["chatTokens"]);
        }
        if (
            array_key_exists("naturalLanguageProcessingTime", $meta)
            && $meta["naturalLanguageProcessingTime"] !== null
        ) {
            $this->naturalLanguageProcessingTime = (int) $meta["naturalLanguageProcessingTime"];
        }
        if (
            array_key_exists("generatedStatementExecuted", $meta)
            && $meta["generatedStatementExecuted"] !== null
        ) {
            $this->generatedStatementExecuted = (bool) $meta["generatedStatementExecuted"];
        }
    }

    /**
     * Returns the query execution status.
     *
     * @return string
     * @since 4.7.0
     */
    public function status(): string
    {
        return $this->status;
    }

    /**
     * Returns the server-assigned request identifier.
     *
     * @return string
     * @since 4.7.0
     */
    public function requestId(): string
    {
        return $this->requestId;
    }

    /**
     * Returns the client context identifier associated with the request.
     *
     * @return string
     * @since 4.7.0
     */
    public function clientContextId(): string
    {
        return $this->clientContextId;
    }

    /**
     * Returns any warnings reported by the server.
     *
     * @return QueryWarning[]
     * @since 4.7.0
     */
    public function warnings(): array
    {
        return $this->warnings;
    }

    /**
     * Returns query execution metrics when provided by the server, or null otherwise.
     *
     * @return array|null
     * @since 4.7.0
     */
    public function metrics(): ?array
    {
        return $this->metrics;
    }

    /**
     * Returns the query profile if enabled and provided by the server.
     *
     * @return array|null
     * @since 4.7.0
     */
    public function profile(): ?array
    {
        if ($this->profile === null) {
            return null;
        }
        return json_decode($this->profile, true);
    }

    /**
     * Returns token usage for this request, if reported by the server.
     *
     * @return ConversationalTokenUsage|null
     * @since 4.7.0
     */
    public function requestTokens(): ?ConversationalTokenUsage
    {
        return $this->requestTokens;
    }

    /**
     * Returns cumulative token usage for the chat, if reported by the server.
     *
     * @return ConversationalTokenUsage|null
     * @since 4.7.0
     */
    public function chatTokens(): ?ConversationalTokenUsage
    {
        return $this->chatTokens;
    }

    /**
     * Returns time spent in natural-language processing in milliseconds, if reported.
     *
     * @return int|null
     * @since 4.7.0
     */
    public function naturalLanguageProcessingTime(): ?int
    {
        return $this->naturalLanguageProcessingTime;
    }

    /**
     * Returns whether the generated statement was executed by the server, if reported.
     *
     * @return bool|null
     * @since 4.7.0
     */
    public function generatedStatementExecuted(): ?bool
    {
        return $this->generatedStatementExecuted;
    }
}
