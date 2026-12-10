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
 * Entry point for Conversational Query operations obtained from ClusterInterface::conversationalQuery().
 *
 * @since 4.7.0
 */
interface ConversationalQueryInterface
{
    /**
     * Executes a one-shot natural-language query.
     *
     * @param string $prompt natural-language prompt
     * @param array $keyspaces non-empty list of ConversationalKeyspace instances
     * @param ConversationalQueryOptions|null $options custom options for this query
     *
     * @return ConversationalResult
     * @since 4.7.0
     */
    public function query(
        string $prompt,
        array $keyspaces,
        ?ConversationalQueryOptions $options = null
    ): ConversationalResult;

    /**
     * Starts a new multi-turn chat on a Query node.
     *
     * @param array $keyspaces non-empty list of ConversationalKeyspace instances
     * @param ConversationalBeginChatOptions|null $options custom options for beginning the chat
     *
     * @return ConversationalQueryChatInterface
     * @since 4.7.0
     */
    public function beginChat(
        array $keyspaces,
        ?ConversationalBeginChatOptions $options = null
    ): ConversationalQueryChatInterface;

    /**
     * Attaches to an existing chat using a saved ConversationalQueryChatHandle.
     *
     * This is a local operation and performs no server I/O.
     *
     * @param ConversationalQueryChatHandle $handle chat handle snapshot
     * @param ConversationalAttachChatOptions|null $options model and credential options
     *
     * @return ConversationalQueryChatInterface
     * @since 4.7.0
     */
    public function attachChat(
        ConversationalQueryChatHandle $handle,
        ?ConversationalAttachChatOptions $options = null
    ): ConversationalQueryChatInterface;
}
