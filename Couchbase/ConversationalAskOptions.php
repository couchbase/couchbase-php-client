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

use Couchbase\Exception\InvalidArgumentException;

/**
 * Options for ConversationalQueryChatInterface::ask().
 *
 * @since 4.7.0
 */
class ConversationalAskOptions
{
    private ?string $hint = null;
    private ?bool $execute = null;
    private ?string $output = null;
    private ?string $scanConsistency = null;
    private ?MutationState $consistentWith = null;
    private ?int $scanWaitMilliseconds = null;
    private ?bool $useReplica = null;
    private ?string $clientContextId = null;
    private ?bool $metrics = null;
    private ?string $profile = null;
    private ?int $timeoutMilliseconds = null;
    /**
     * @var array<string, string>|null
     */
    private ?array $raw = null;
    private Transcoder $transcoder;
    private ?RequestSpan $parentSpan = null;

    /**
     * @since 4.7.0
     */
    public function __construct()
    {
        $this->transcoder = JsonTranscoder::getInstance();
    }

    /**
     * Static helper to keep code more readable.
     *
     * @return ConversationalAskOptions
     * @since 4.7.0
     */
    public static function build(): ConversationalAskOptions
    {
        return new ConversationalAskOptions();
    }

    /**
     * Sets an optional natural-language hint to guide SQL++ generation.
     *
     * @param string $hint additional prompt guidance
     *
     * @return ConversationalAskOptions
     * @since 4.7.0
     */
    public function hint(string $hint): ConversationalAskOptions
    {
        $this->hint = $hint;
        return $this;
    }

    /**
     * Sets whether the server should execute the generated SQL++ statement.
     *
     * @param bool $execute whether to execute the generated statement
     *
     * @return ConversationalAskOptions
     * @since 4.7.0
     */
    public function execute(bool $execute): ConversationalAskOptions
    {
        $this->execute = $execute;
        return $this;
    }

    /**
     * Sets the target output format for generated queries.
     *
     * @param string $output one of the ConversationalOutput constants
     *
     * @return ConversationalAskOptions
     * @see ConversationalOutput
     * @since 4.7.0
     */
    public function output(string $output): ConversationalAskOptions
    {
        $this->output = $output;
        return $this;
    }

    /**
     * Sets the scan consistency level, clearing any previously configured consistentWith state.
     *
     * @param string $consistencyLevel one of the QueryScanConsistency constants
     *
     * @return ConversationalAskOptions
     * @see QueryScanConsistency
     * @since 4.7.0
     */
    public function scanConsistency(string $consistencyLevel): ConversationalAskOptions
    {
        $this->scanConsistency = $consistencyLevel;
        $this->consistentWith = null;
        return $this;
    }

    /**
     * Sets the mutation state for read-your-own-writes consistency, clearing any previously configured scanConsistency.
     *
     * @param MutationState $state mutation state to achieve consistency with
     *
     * @return ConversationalAskOptions
     * @since 4.7.0
     */
    public function consistentWith(MutationState $state): ConversationalAskOptions
    {
        $this->consistentWith = $state;
        $this->scanConsistency = null;
        return $this;
    }

    /**
     * Sets the maximum time in milliseconds to wait for index scan consistency.
     *
     * @param int $milliseconds scan wait duration in milliseconds
     *
     * @return ConversationalAskOptions
     * @since 4.7.0
     */
    public function scanWait(int $milliseconds): ConversationalAskOptions
    {
        $this->scanWaitMilliseconds = $milliseconds;
        return $this;
    }

    /**
     * Sets whether the query engine may read from replica nodes for KV fetches.
     *
     * @param bool $useReplica whether to allow replica reads
     *
     * @return ConversationalAskOptions
     * @since 4.7.0
     */
    public function useReplica(bool $useReplica): ConversationalAskOptions
    {
        $this->useReplica = $useReplica;
        return $this;
    }

    /**
     * Sets the client context identifier for this turn.
     *
     * @param string $id client context identifier
     *
     * @return ConversationalAskOptions
     * @since 4.7.0
     */
    public function clientContextId(string $id): ConversationalAskOptions
    {
        $this->clientContextId = $id;
        return $this;
    }

    /**
     * Sets whether to return query execution metrics.
     *
     * @param bool $enabled whether metrics should be returned
     *
     * @return ConversationalAskOptions
     * @since 4.7.0
     */
    public function metrics(bool $enabled): ConversationalAskOptions
    {
        $this->metrics = $enabled;
        return $this;
    }

    /**
     * Sets the query profile mode.
     *
     * @param string $mode one of the QueryProfile constants
     *
     * @return ConversationalAskOptions
     * @see QueryProfile
     * @since 4.7.0
     */
    public function profile(string $mode): ConversationalAskOptions
    {
        $this->profile = $mode;
        return $this;
    }

    /**
     * Sets the operation timeout in milliseconds.
     *
     * @param int $milliseconds operation timeout in milliseconds
     *
     * @return ConversationalAskOptions
     * @since 4.7.0
     */
    public function timeout(int $milliseconds): ConversationalAskOptions
    {
        $this->timeoutMilliseconds = $milliseconds;
        return $this;
    }

    /**
     * Sets an extra raw query parameter.
     *
     * @param string $key parameter name
     * @param mixed $value JSON-serializable parameter value
     *
     * @return ConversationalAskOptions
     * @throws InvalidArgumentException if the value cannot be JSON-encoded
     * @since 4.7.0
     */
    public function raw(string $key, mixed $value): ConversationalAskOptions
    {
        try {
            $encoded = json_encode($value, JSON_THROW_ON_ERROR);
        } catch (\JsonException $e) {
            throw new InvalidArgumentException(
                "Unable to JSON-encode raw option '{$key}': " . $e->getMessage(),
                0,
                $e
            );
        }
        if ($this->raw === null) {
            $this->raw = [];
        }
        $this->raw[$key] = $encoded;
        return $this;
    }

    /**
     * Associates a custom transcoder with the request.
     *
     * @param Transcoder $transcoder transcoder for decoding rows
     *
     * @return ConversationalAskOptions
     * @since 4.7.0
     */
    public function transcoder(Transcoder $transcoder): ConversationalAskOptions
    {
        $this->transcoder = $transcoder;
        return $this;
    }

    /**
     * Sets the parent tracing span.
     *
     * @param RequestSpan $parentSpan parent span
     *
     * @return ConversationalAskOptions
     * @since 4.7.0
     */
    public function parentSpan(RequestSpan $parentSpan): ConversationalAskOptions
    {
        $this->parentSpan = $parentSpan;
        return $this;
    }

    /**
     * @internal
     */
    public static function getParentSpan(?ConversationalAskOptions $options): ?RequestSpan
    {
        return $options?->parentSpan;
    }

    /**
     * Returns the associated transcoder.
     *
     * @param ConversationalAskOptions|null $options
     *
     * @return Transcoder
     * @since 4.7.0
     */
    public static function getTranscoder(?ConversationalAskOptions $options): Transcoder
    {
        if ($options === null) {
            return JsonTranscoder::getInstance();
        }
        return $options->transcoder;
    }

    /**
     * @internal
     */
    public static function export(?ConversationalAskOptions $options): array
    {
        if ($options === null) {
            return [];
        }
        return [
            "hint" => $options->hint,
            "execute" => $options->execute,
            "output" => $options->output,
            "scanConsistency" => $options->scanConsistency,
            "consistentWith" => $options->consistentWith?->export(),
            "scanWait" => $options->scanWaitMilliseconds,
            "useReplica" => $options->useReplica,
            "clientContextId" => $options->clientContextId,
            "metrics" => $options->metrics,
            "profile" => $options->profile,
            "timeoutMilliseconds" => $options->timeoutMilliseconds,
            "raw" => $options->raw,
        ];
    }

    public function __debugInfo(): array
    {
        $rawKeys = $this->raw === null ? null : array_fill_keys(array_keys($this->raw), "<redacted>");
        return [
            "hint" => $this->hint,
            "execute" => $this->execute,
            "output" => $this->output,
            "scanConsistency" => $this->scanConsistency,
            "consistentWith" => $this->consistentWith,
            "scanWaitMilliseconds" => $this->scanWaitMilliseconds,
            "useReplica" => $this->useReplica,
            "clientContextId" => $this->clientContextId,
            "metrics" => $this->metrics,
            "profile" => $this->profile,
            "timeoutMilliseconds" => $this->timeoutMilliseconds,
            "raw" => $rawKeys,
        ];
    }

    public function __toString(): string
    {
        $parts = [];
        if ($this->execute !== null) {
            $parts[] = "execute=" . ($this->execute ? "true" : "false");
        }
        if ($this->output !== null) {
            $parts[] = "output=" . $this->output;
        }
        if ($this->timeoutMilliseconds !== null) {
            $parts[] = "timeoutMilliseconds=" . $this->timeoutMilliseconds;
        }
        return "ConversationalAskOptions(" . implode(", ", $parts) . ")";
    }
}
