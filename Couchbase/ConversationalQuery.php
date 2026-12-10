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

use Couchbase\Exception\CouchbaseException;
use Couchbase\Exception\FeatureNotAvailableException;
use Couchbase\Exception\InvalidArgumentException;
use Couchbase\Exception\TimeoutException;
use Couchbase\Observability\ObservabilityConstants;
use Couchbase\Observability\ObservabilityContext;
use Couchbase\Observability\ObservabilityHandler;

/**
 * Entry point for Conversational Query operations obtained from ClusterInterface::conversationalQuery().
 *
 * @since 4.7.0
 */
class ConversationalQuery implements ConversationalQueryInterface
{
    /**
     * @var resource
     */
    private $core;
    private ObservabilityContext $observability;

    /**
     * @internal
     *
     * @param resource $core
     * @param ObservabilityContext $observability
     */
    public function __construct($core, ObservabilityContext $observability)
    {
        $this->core = $core;
        $this->observability = $observability;
    }

    /**
     * Executes a one-shot natural-language query.
     *
     * @param string $prompt natural-language prompt
     * @param array $keyspaces non-empty list of ConversationalKeyspace instances
     * @param ConversationalQueryOptions|null $options custom options for this query
     *
     * @return ConversationalResult
     * @throws InvalidArgumentException
     * @throws FeatureNotAvailableException
     * @throws TimeoutException
     * @throws CouchbaseException
     * @since 4.7.0
     */
    public function query(
        string $prompt,
        array $keyspaces,
        ?ConversationalQueryOptions $options = null
    ): ConversationalResult
    {
        return $this->observability->recordOperation(
            ObservabilityConstants::OP_CONVERSATIONAL_QUERY,
            ConversationalQueryOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($prompt, $keyspaces, $options) {
                $obsHandler->addService(ObservabilityConstants::ATTR_VALUE_SERVICE_QUERY);

                $result = \Couchbase\Extension\conversationalQuery(
                    $this->core,
                    $prompt,
                    self::exportKeyspaces($keyspaces),
                    ConversationalQueryOptions::export($options),
                    $obsHandler->getCoreSpansArray()
                );

                return new ConversationalResult($result, ConversationalQueryOptions::getTranscoder($options));
            }
        );
    }

    /**
     * Starts a new multi-turn chat on a Query node.
     *
     * @param array $keyspaces non-empty list of ConversationalKeyspace instances
     * @param ConversationalBeginChatOptions|null $options custom options for beginning the chat
     *
     * @return ConversationalQueryChatInterface
     * @throws InvalidArgumentException
     * @throws FeatureNotAvailableException
     * @throws TimeoutException
     * @throws CouchbaseException
     * @since 4.7.0
     */
    public function beginChat(
        array $keyspaces,
        ?ConversationalBeginChatOptions $options = null
    ): ConversationalQueryChatInterface
    {
        return $this->observability->recordOperation(
            ObservabilityConstants::OP_CONVERSATIONAL_QUERY_BEGIN_CHAT,
            ConversationalBeginChatOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($keyspaces, $options) {
                $obsHandler->addService(ObservabilityConstants::ATTR_VALUE_SERVICE_QUERY);

                $chatState = \Couchbase\Extension\conversationalQueryBeginChat(
                    $this->core,
                    self::exportKeyspaces($keyspaces),
                    ConversationalBeginChatOptions::export($options),
                    $obsHandler->getCoreSpansArray()
                );

                return new ConversationalQueryChat($this->core, $this->observability, $chatState);
            }
        );
    }

    /**
     * Attaches to an existing chat using a saved ConversationalQueryChatHandle.
     *
     * This is a local operation and performs no server I/O.
     *
     * @param ConversationalQueryChatHandle $handle chat handle snapshot
     * @param ConversationalAttachChatOptions|null $options model and credential options
     *
     * @return ConversationalQueryChatInterface
     * @throws InvalidArgumentException
     * @since 4.7.0
     */
    public function attachChat(
        ConversationalQueryChatHandle $handle,
        ?ConversationalAttachChatOptions $options = null
    ): ConversationalQueryChatInterface
    {
        $chatState = \Couchbase\Extension\conversationalQueryAttachChat(
            $handle->export(),
            ConversationalAttachChatOptions::export($options)
        );
        return new ConversationalQueryChat($this->core, $this->observability, $chatState);
    }

    /**
     * @param array $keyspaces
     *
     * @return array
     * @throws InvalidArgumentException
     */
    private static function exportKeyspaces(array $keyspaces): array
    {
        if (count($keyspaces) === 0) {
            throw new InvalidArgumentException("keyspaces must not be empty");
        }
        $exported = [];
        foreach ($keyspaces as $keyspace) {
            if (!($keyspace instanceof ConversationalKeyspace)) {
                throw new InvalidArgumentException("each keyspace must be an instance of ConversationalKeyspace");
            }
            $exported[] = $keyspace->export();
        }
        return $exported;
    }
}
