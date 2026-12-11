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

use Couchbase\Exception\ConversationalChatCurrentlyUnavailableException;
use Couchbase\Exception\CouchbaseException;
use Couchbase\Exception\InvalidArgumentException;
use Couchbase\Exception\TimeoutException;
use Couchbase\Observability\ObservabilityConstants;
use Couchbase\Observability\ObservabilityContext;
use Couchbase\Observability\ObservabilityHandler;

/**
 * Represents a multi-turn Conversational Query chat.
 *
 * @since 4.7.0
 */
class ConversationalQueryChat implements ConversationalQueryChatInterface
{
    /**
     * @var resource
     */
    private $core;
    private ObservabilityContext $observability;
    /**
     * @var resource
     */
    private $chatState;

    /**
     * @internal
     *
     * @param resource $core
     * @param ObservabilityContext $observability
     * @param resource $chatState
     */
    public function __construct($core, ObservabilityContext $observability, $chatState)
    {
        $this->core = $core;
        $this->observability = $observability;
        $this->chatState = $chatState;
    }

    /**
     * Submits a natural-language prompt within this chat.
     *
     * @param string $prompt natural-language prompt
     * @param ConversationalAskOptions|null $options custom options for this turn
     *
     * @return ConversationalResult
     * @throws InvalidArgumentException
     * @throws ConversationalChatCurrentlyUnavailableException
     * @throws TimeoutException
     * @throws CouchbaseException
     * @since 4.7.0
     */
    public function ask(string $prompt, ?ConversationalAskOptions $options = null): ConversationalResult
    {
        return $this->observability->recordOperation(
            ObservabilityConstants::OP_CONVERSATIONAL_QUERY_ASK,
            ConversationalAskOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($prompt, $options) {
                $obsHandler->addService(ObservabilityConstants::ATTR_VALUE_SERVICE_QUERY);

                $result = \Couchbase\Extension\conversationalQueryAsk(
                    $this->core,
                    $this->chatState,
                    $prompt,
                    ConversationalAskOptions::export($options),
                    $obsHandler->getCoreSpansArray()
                );

                return new ConversationalResult($result, ConversationalAskOptions::getTranscoder($options));
            }
        );
    }

    /**
     * Pauses this chat and persists its server-side state.
     *
     * @param ConversationalPauseOptions|null $options custom options for pause
     *
     * @return ConversationalMetaData
     * @throws InvalidArgumentException
     * @throws ConversationalChatCurrentlyUnavailableException
     * @throws TimeoutException
     * @throws CouchbaseException
     * @since 4.7.0
     */
    public function pause(?ConversationalPauseOptions $options = null): ConversationalMetaData
    {
        return $this->observability->recordOperation(
            ObservabilityConstants::OP_CONVERSATIONAL_QUERY_PAUSE,
            ConversationalPauseOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($options) {
                $obsHandler->addService(ObservabilityConstants::ATTR_VALUE_SERVICE_QUERY);

                $meta = \Couchbase\Extension\conversationalQueryPause(
                    $this->core,
                    $this->chatState,
                    ConversationalPauseOptions::export($options),
                    $obsHandler->getCoreSpansArray()
                );

                return new ConversationalMetaData($meta);
            }
        );
    }

    /**
     * Resumes this chat on a Query node.
     *
     * @param ConversationalResumeOptions|null $options custom options for resume
     *
     * @return ConversationalMetaData
     * @throws InvalidArgumentException
     * @throws TimeoutException
     * @throws CouchbaseException
     * @since 4.7.0
     */
    public function resume(?ConversationalResumeOptions $options = null): ConversationalMetaData
    {
        return $this->observability->recordOperation(
            ObservabilityConstants::OP_CONVERSATIONAL_QUERY_RESUME,
            ConversationalResumeOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($options) {
                $obsHandler->addService(ObservabilityConstants::ATTR_VALUE_SERVICE_QUERY);

                $meta = \Couchbase\Extension\conversationalQueryResume(
                    $this->core,
                    $this->chatState,
                    ConversationalResumeOptions::export($options),
                    $obsHandler->getCoreSpansArray()
                );

                return new ConversationalMetaData($meta);
            }
        );
    }

    /**
     * Ends this live chat and closes this handle wrapper.
     *
     * @param ConversationalEndOptions|null $options custom options for end
     *
     * @return ConversationalMetaData
     * @throws InvalidArgumentException
     * @throws ConversationalChatCurrentlyUnavailableException
     * @throws TimeoutException
     * @throws CouchbaseException
     * @since 4.7.0
     */
    public function end(?ConversationalEndOptions $options = null): ConversationalMetaData
    {
        return $this->observability->recordOperation(
            ObservabilityConstants::OP_CONVERSATIONAL_QUERY_END,
            ConversationalEndOptions::getParentSpan($options),
            function (ObservabilityHandler $obsHandler) use ($options) {
                $obsHandler->addService(ObservabilityConstants::ATTR_VALUE_SERVICE_QUERY);

                $meta = \Couchbase\Extension\conversationalQueryEnd(
                    $this->core,
                    $this->chatState,
                    ConversationalEndOptions::export($options),
                    $obsHandler->getCoreSpansArray()
                );

                return new ConversationalMetaData($meta);
            }
        );
    }

    /**
     * Returns an immutable snapshot of this chat's current handle.
     *
     * @return ConversationalQueryChatHandle
     * @throws InvalidArgumentException if the chat has been ended
     * @since 4.7.0
     */
    public function handle(): ConversationalQueryChatHandle
    {
        $raw = \Couchbase\Extension\conversationalQueryChatHandle($this->chatState);
        return ConversationalQueryChatHandle::fromBackend($raw);
    }

    public function __debugInfo(): array
    {
        return [
            "type" => "ConversationalQueryChat",
        ];
    }

    public function __toString(): string
    {
        return "ConversationalQueryChat";
    }
}
