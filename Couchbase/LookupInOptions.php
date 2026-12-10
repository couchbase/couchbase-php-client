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

namespace Couchbase;

class LookupInOptions
{
    private Transcoder $transcoder;
    private ?int $timeoutMilliseconds = null;
    private ?string $retryStrategy = null;
    private ?bool $withExpiry = null;
    private ?bool $accessDeleted = null;
    private ?RequestSpan $parentSpan = null;

    /**
     * @since 4.0.0
     */
    public function __construct()
    {
        $this->transcoder = JsonTranscoder::getInstance();
    }

    /**
     * Static helper to keep code more readable
     *
     * @return LookupInOptions
     * @since 4.0.0
     */
    public static function build(): LookupInOptions
    {
        return new LookupInOptions();
    }

    /**
     * Sets the operation timeout in milliseconds.
     *
     * @param int $milliseconds the operation timeout to apply
     *
     * @return LookupInOptions
     * @since 4.0.0
     */
    public function timeout(int $milliseconds): LookupInOptions
    {
        $this->timeoutMilliseconds = $milliseconds;
        return $this;
    }

    /**
     * Selects how the operation retries, for example on a locked document. An unknown value makes
     * the operation throw InvalidArgumentException.
     *
     * @param string $strategy one of the {@link RetryStrategy} constants
     *
     * @return LookupInOptions
     * @see RetryStrategy
     * @since 4.6.0
     */
    public function retryStrategy(string $strategy): LookupInOptions
    {
        $this->retryStrategy = $strategy;
        return $this;
    }

    /**
     * Sets whether to include document expiry with the document content.
     *
     * When used this option will add one extra subdocument path into
     * the LookupIn operation. This can cause the set of subdocument paths
     * to exceed the maximum number (16) of paths allowed in a subdocument
     * operation.
     *
     * @param bool $fetchExpiry whether to include document expiry
     *
     * @return LookupInOptions
     * @since 4.0.0
     */
    public function withExpiry(bool $fetchExpiry): LookupInOptions
    {
        $this->withExpiry = $fetchExpiry;
        return $this;
    }

    /**
     * For internal use only: sets whether to allow accessing XATTRs of a deleted document.
     *
     * @internal
     *
     * @param bool $accessDeleted whether to access deleted documents
     *
     * @return LookupInOptions
     * @since 4.7.0
     */
    public function accessDeleted(bool $accessDeleted): LookupInOptions
    {
        $this->accessDeleted = $accessDeleted;
        return $this;
    }

    /**
     * @internal
     * @return bool
     * @since 4.0.0
     */
    public function needToFetchExpiry(): bool
    {
        if ($this->withExpiry == null) {
            return false;
        }
        return $this->withExpiry;
    }

    /**
     * Associate custom transcoder with the request.
     *
     * @param Transcoder $transcoder
     *
     * @return LookupInOptions
     * @since 4.0.0
     */
    public function transcoder(Transcoder $transcoder): LookupInOptions
    {
        $this->transcoder = $transcoder;
        return $this;
    }

    /**
     * Sets the parent span.
     *
     * @param RequestSpan $parentSpan the parent span
     *
     * @return LookupInOptions
     * @since 4.5.0
     */
    public function parentSpan(RequestSpan $parentSpan): LookupInOptions
    {
        $this->parentSpan = $parentSpan;
        return $this;
    }

    /**
     * @internal
     */
    public static function getParentSpan(?LookupInOptions $options): ?RequestSpan
    {
        return $options?->parentSpan;
    }

    /**
     * Returns associated transcoder.
     *
     * @param LookupInOptions|null $options
     *
     * @return Transcoder
     * @since 4.0.0
     */
    public static function getTranscoder(?LookupInOptions $options): Transcoder
    {
        if ($options == null) {
            return JsonTranscoder::getInstance();
        }
        return $options->transcoder;
    }

    /**
     * @internal
     *
     * @param LookupInOptions|null $options
     *
     * @return array
     * @since 4.0.0
     */
    public static function export(?LookupInOptions $options): array
    {
        if ($options == null) {
            return [];
        }
        return [
            'timeoutMilliseconds' => $options->timeoutMilliseconds,
            'retryStrategy' => $options->retryStrategy,
            'accessDeleted' => $options->accessDeleted,
        ];
    }
}
