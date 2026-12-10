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
 * Options for ConversationalQueryInterface::beginChat().
 *
 * @since 4.7.0
 */
class ConversationalBeginChatOptions
{
    private ?ConversationalModelOptions $model = null;
    private ?ConversationalModelCredential $credential = null;
    private ?int $inactivityTimeoutMilliseconds = null;
    private ?bool $useKnowledge = null;
    private ?int $timeoutMilliseconds = null;
    private ?RequestSpan $parentSpan = null;

    /**
     * Static helper to keep code more readable.
     *
     * @return ConversationalBeginChatOptions
     * @since 4.7.0
     */
    public static function build(): ConversationalBeginChatOptions
    {
        return new ConversationalBeginChatOptions();
    }

    /**
     * Sets model configuration for the chat.
     *
     * @param ConversationalModelOptions $model model configuration
     *
     * @return ConversationalBeginChatOptions
     * @since 4.7.0
     */
    public function model(ConversationalModelOptions $model): ConversationalBeginChatOptions
    {
        $this->model = $model;
        return $this;
    }

    /**
     * Sets model credentials for the chat.
     *
     * @param ConversationalModelCredential $credential model credentials
     *
     * @return ConversationalBeginChatOptions
     * @since 4.7.0
     */
    public function credential(ConversationalModelCredential $credential): ConversationalBeginChatOptions
    {
        $this->credential = $credential;
        return $this;
    }

    /**
     * Sets the server-side inactivity timeout for the chat in milliseconds.
     *
     * @param int $milliseconds inactivity timeout in milliseconds
     *
     * @return ConversationalBeginChatOptions
     * @since 4.7.0
     */
    public function inactivityTimeout(int $milliseconds): ConversationalBeginChatOptions
    {
        $this->inactivityTimeoutMilliseconds = $milliseconds;
        return $this;
    }

    /**
     * Sets whether the server may use knowledge-base context in this chat.
     *
     * @param bool $useKnowledge whether to use knowledge-base context
     *
     * @return ConversationalBeginChatOptions
     * @since 4.7.0
     */
    public function useKnowledge(bool $useKnowledge): ConversationalBeginChatOptions
    {
        $this->useKnowledge = $useKnowledge;
        return $this;
    }

    /**
     * Sets the operation timeout in milliseconds.
     *
     * @param int $milliseconds operation timeout in milliseconds
     *
     * @return ConversationalBeginChatOptions
     * @since 4.7.0
     */
    public function timeout(int $milliseconds): ConversationalBeginChatOptions
    {
        $this->timeoutMilliseconds = $milliseconds;
        return $this;
    }

    /**
     * Sets the parent tracing span.
     *
     * @param RequestSpan $parentSpan parent span
     *
     * @return ConversationalBeginChatOptions
     * @since 4.7.0
     */
    public function parentSpan(RequestSpan $parentSpan): ConversationalBeginChatOptions
    {
        $this->parentSpan = $parentSpan;
        return $this;
    }

    /**
     * @internal
     */
    public static function getParentSpan(?ConversationalBeginChatOptions $options): ?RequestSpan
    {
        return $options?->parentSpan;
    }

    /**
     * @internal
     */
    public static function export(?ConversationalBeginChatOptions $options): array
    {
        if ($options === null) {
            return [];
        }
        return [
            "model" => ConversationalModelOptions::export($options->model),
            "credential" => $options->credential?->export(),
            "inactivityTimeoutMilliseconds" => $options->inactivityTimeoutMilliseconds,
            "useKnowledge" => $options->useKnowledge,
            "timeoutMilliseconds" => $options->timeoutMilliseconds,
        ];
    }

    public function __debugInfo(): array
    {
        return [
            "model" => $this->model,
            "credential" => $this->credential,
            "inactivityTimeoutMilliseconds" => $this->inactivityTimeoutMilliseconds,
            "useKnowledge" => $this->useKnowledge,
            "timeoutMilliseconds" => $this->timeoutMilliseconds,
        ];
    }

    public function __toString(): string
    {
        $parts = [];
        if ($this->model !== null) {
            $parts[] = "model=" . (string) $this->model;
        }
        if ($this->credential !== null) {
            $parts[] = "credential=" . (string) $this->credential;
        }
        if ($this->inactivityTimeoutMilliseconds !== null) {
            $parts[] = "inactivityTimeoutMilliseconds=" . $this->inactivityTimeoutMilliseconds;
        }
        if ($this->useKnowledge !== null) {
            $parts[] = "useKnowledge=" . ($this->useKnowledge ? "true" : "false");
        }
        if ($this->timeoutMilliseconds !== null) {
            $parts[] = "timeoutMilliseconds=" . $this->timeoutMilliseconds;
        }
        return "ConversationalBeginChatOptions(" . implode(", ", $parts) . ")";
    }
}
