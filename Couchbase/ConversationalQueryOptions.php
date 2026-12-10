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
 * Options for one-shot ConversationalQueryInterface::query().
 *
 * @since 4.7.0
 */
class ConversationalQueryOptions
{
    private ?ConversationalModelOptions $model = null;
    private ?ConversationalModelCredential $credential = null;
    private ?string $hint = null;
    private ?bool $execute = null;
    private ?string $output = null;
    private ?bool $useKnowledge = null;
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
     * @return ConversationalQueryOptions
     * @since 4.7.0
     */
    public static function build(): ConversationalQueryOptions
    {
        return new ConversationalQueryOptions();
    }

    /**
     * Sets model configuration for this query.
     *
     * @param ConversationalModelOptions $model model configuration
     *
     * @return ConversationalQueryOptions
     * @since 4.7.0
     */
    public function model(ConversationalModelOptions $model): ConversationalQueryOptions
    {
        $this->model = $model;
        return $this;
    }

    /**
     * Sets model credentials for this query.
     *
     * @param ConversationalModelCredential $credential model credentials
     *
     * @return ConversationalQueryOptions
     * @since 4.7.0
     */
    public function credential(ConversationalModelCredential $credential): ConversationalQueryOptions
    {
        $this->credential = $credential;
        return $this;
    }

    /**
     * Sets an optional natural-language hint to guide SQL++ generation.
     *
     * @param string $hint additional prompt guidance
     *
     * @return ConversationalQueryOptions
     * @since 4.7.0
     */
    public function hint(string $hint): ConversationalQueryOptions
    {
        $this->hint = $hint;
        return $this;
    }

    /**
     * Sets whether the server should execute the generated SQL++ statement.
     *
     * @param bool $execute whether to execute the generated statement
     *
     * @return ConversationalQueryOptions
     * @since 4.7.0
     */
    public function execute(bool $execute): ConversationalQueryOptions
    {
        $this->execute = $execute;
        return $this;
    }

    /**
     * Sets the target output format for generated queries.
     *
     * @param string $output one of the ConversationalOutput constants
     *
     * @return ConversationalQueryOptions
     * @see ConversationalOutput
     * @since 4.7.0
     */
    public function output(string $output): ConversationalQueryOptions
    {
        $this->output = $output;
        return $this;
    }

    /**
     * Sets whether the server may use knowledge-base context when generating queries.
     *
     * @param bool $useKnowledge whether to use knowledge-base context
     *
     * @return ConversationalQueryOptions
     * @since 4.7.0
     */
    public function useKnowledge(bool $useKnowledge): ConversationalQueryOptions
    {
        $this->useKnowledge = $useKnowledge;
        return $this;
    }

    /**
     * Sets the scan consistency level, clearing any previously configured consistentWith state.
     *
     * @param string $consistencyLevel one of the QueryScanConsistency constants
     *
     * @return ConversationalQueryOptions
     * @see QueryScanConsistency
     * @since 4.7.0
     */
    public function scanConsistency(string $consistencyLevel): ConversationalQueryOptions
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
     * @return ConversationalQueryOptions
     * @since 4.7.0
     */
    public function consistentWith(MutationState $state): ConversationalQueryOptions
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
     * @return ConversationalQueryOptions
     * @since 4.7.0
     */
    public function scanWait(int $milliseconds): ConversationalQueryOptions
    {
        $this->scanWaitMilliseconds = $milliseconds;
        return $this;
    }

    /**
     * Sets whether the query engine may read from replica nodes for KV fetches.
     *
     * @param bool $useReplica whether to allow replica reads
     *
     * @return ConversationalQueryOptions
     * @since 4.7.0
     */
    public function useReplica(bool $useReplica): ConversationalQueryOptions
    {
        $this->useReplica = $useReplica;
        return $this;
    }

    /**
     * Sets the client context identifier for this query.
     *
     * @param string $id client context identifier
     *
     * @return ConversationalQueryOptions
     * @since 4.7.0
     */
    public function clientContextId(string $id): ConversationalQueryOptions
    {
        $this->clientContextId = $id;
        return $this;
    }

    /**
     * Sets whether to return query execution metrics.
     *
     * @param bool $enabled whether metrics should be returned
     *
     * @return ConversationalQueryOptions
     * @since 4.7.0
     */
    public function metrics(bool $enabled): ConversationalQueryOptions
    {
        $this->metrics = $enabled;
        return $this;
    }

    /**
     * Sets the query profile mode.
     *
     * @param string $mode one of the QueryProfile constants
     *
     * @return ConversationalQueryOptions
     * @see QueryProfile
     * @since 4.7.0
     */
    public function profile(string $mode): ConversationalQueryOptions
    {
        $this->profile = $mode;
        return $this;
    }

    /**
     * Sets the operation timeout in milliseconds.
     *
     * @param int $milliseconds operation timeout in milliseconds
     *
     * @return ConversationalQueryOptions
     * @since 4.7.0
     */
    public function timeout(int $milliseconds): ConversationalQueryOptions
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
     * @return ConversationalQueryOptions
     * @throws InvalidArgumentException if the value cannot be JSON-encoded
     * @since 4.7.0
     */
    public function raw(string $key, mixed $value): ConversationalQueryOptions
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
     * @return ConversationalQueryOptions
     * @since 4.7.0
     */
    public function transcoder(Transcoder $transcoder): ConversationalQueryOptions
    {
        $this->transcoder = $transcoder;
        return $this;
    }

    /**
     * Sets the parent tracing span.
     *
     * @param RequestSpan $parentSpan parent span
     *
     * @return ConversationalQueryOptions
     * @since 4.7.0
     */
    public function parentSpan(RequestSpan $parentSpan): ConversationalQueryOptions
    {
        $this->parentSpan = $parentSpan;
        return $this;
    }

    /**
     * @internal
     */
    public static function getParentSpan(?ConversationalQueryOptions $options): ?RequestSpan
    {
        return $options?->parentSpan;
    }

    /**
     * Returns the associated transcoder.
     *
     * @param ConversationalQueryOptions|null $options
     *
     * @return Transcoder
     * @since 4.7.0
     */
    public static function getTranscoder(?ConversationalQueryOptions $options): Transcoder
    {
        if ($options === null) {
            return JsonTranscoder::getInstance();
        }
        return $options->transcoder;
    }

    /**
     * @internal
     */
    public static function export(?ConversationalQueryOptions $options): array
    {
        if ($options === null) {
            return [];
        }
        return [
            "model" => ConversationalModelOptions::export($options->model),
            "credential" => $options->credential?->export(),
            "hint" => $options->hint,
            "execute" => $options->execute,
            "output" => $options->output,
            "useKnowledge" => $options->useKnowledge,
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
            "model" => $this->model,
            "credential" => $this->credential,
            "hint" => $this->hint,
            "execute" => $this->execute,
            "output" => $this->output,
            "useKnowledge" => $this->useKnowledge,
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
        if ($this->model !== null) {
            $parts[] = "model=" . (string) $this->model;
        }
        if ($this->credential !== null) {
            $parts[] = "credential=" . (string) $this->credential;
        }
        if ($this->execute !== null) {
            $parts[] = "execute=" . ($this->execute ? "true" : "false");
        }
        if ($this->output !== null) {
            $parts[] = "output=" . $this->output;
        }
        if ($this->timeoutMilliseconds !== null) {
            $parts[] = "timeoutMilliseconds=" . $this->timeoutMilliseconds;
        }
        return "ConversationalQueryOptions(" . implode(", ", $parts) . ")";
    }
}
