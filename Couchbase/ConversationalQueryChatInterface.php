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
 * Represents a multi-turn Conversational Query chat.
 *
 * @since 4.7.0
 */
interface ConversationalQueryChatInterface
{
    /**
     * Submits a natural-language prompt within this chat.
     *
     * @param string $prompt natural-language prompt
     * @param ConversationalAskOptions|null $options custom options for this turn
     *
     * @return ConversationalResult
     * @since 4.7.0
     */
    public function ask(string $prompt, ?ConversationalAskOptions $options = null): ConversationalResult;

    /**
     * Pauses this chat and persists its server-side state.
     *
     * @param ConversationalPauseOptions|null $options custom options for pause
     *
     * @return ConversationalMetaData
     * @since 4.7.0
     */
    public function pause(?ConversationalPauseOptions $options = null): ConversationalMetaData;

    /**
     * Resumes this chat on a Query node.
     *
     * @param ConversationalResumeOptions|null $options custom options for resume
     *
     * @return ConversationalMetaData
     * @since 4.7.0
     */
    public function resume(?ConversationalResumeOptions $options = null): ConversationalMetaData;

    /**
     * Ends this live chat and closes this handle wrapper.
     *
     * @param ConversationalEndOptions|null $options custom options for end
     *
     * @return ConversationalMetaData
     * @since 4.7.0
     */
    public function end(?ConversationalEndOptions $options = null): ConversationalMetaData;

    /**
     * Returns an immutable snapshot of this chat's current handle.
     *
     * @return ConversationalQueryChatHandle
     * @since 4.7.0
     */
    public function handle(): ConversationalQueryChatHandle;
}
