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
 * Options for ConversationalQueryChatInterface::resume().
 *
 * @since 4.7.0
 */
class ConversationalResumeOptions
{
    private ?int $timeoutMilliseconds = null;
    private ?RequestSpan $parentSpan = null;

    /**
     * Static helper to keep code more readable.
     *
     * @return ConversationalResumeOptions
     * @since 4.7.0
     */
    public static function build(): ConversationalResumeOptions
    {
        return new ConversationalResumeOptions();
    }

    /**
     * Sets the operation timeout in milliseconds.
     *
     * @param int $milliseconds operation timeout in milliseconds
     *
     * @return ConversationalResumeOptions
     * @since 4.7.0
     */
    public function timeout(int $milliseconds): ConversationalResumeOptions
    {
        $this->timeoutMilliseconds = $milliseconds;
        return $this;
    }

    /**
     * Sets the parent tracing span.
     *
     * @param RequestSpan $parentSpan parent span
     *
     * @return ConversationalResumeOptions
     * @since 4.7.0
     */
    public function parentSpan(RequestSpan $parentSpan): ConversationalResumeOptions
    {
        $this->parentSpan = $parentSpan;
        return $this;
    }

    /**
     * @internal
     */
    public static function getParentSpan(?ConversationalResumeOptions $options): ?RequestSpan
    {
        return $options?->parentSpan;
    }

    /**
     * @internal
     */
    public static function export(?ConversationalResumeOptions $options): array
    {
        if ($options === null) {
            return [];
        }
        return [
            "timeoutMilliseconds" => $options->timeoutMilliseconds,
        ];
    }
}
