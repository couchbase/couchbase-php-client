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
 * Options for ConversationalQueryInterface::attachChat().
 *
 * @since 4.7.0
 */
class ConversationalAttachChatOptions
{
    private ?ConversationalModelOptions $model = null;
    private ?ConversationalModelCredential $credential = null;

    /**
     * Static helper to keep code more readable.
     *
     * @return ConversationalAttachChatOptions
     * @since 4.7.0
     */
    public static function build(): ConversationalAttachChatOptions
    {
        return new ConversationalAttachChatOptions();
    }

    /**
     * Sets model configuration for the attached chat.
     *
     * @param ConversationalModelOptions $model model configuration
     *
     * @return ConversationalAttachChatOptions
     * @since 4.7.0
     */
    public function model(ConversationalModelOptions $model): ConversationalAttachChatOptions
    {
        $this->model = $model;
        return $this;
    }

    /**
     * Sets model credentials for the attached chat.
     *
     * @param ConversationalModelCredential $credential model credentials
     *
     * @return ConversationalAttachChatOptions
     * @since 4.7.0
     */
    public function credential(ConversationalModelCredential $credential): ConversationalAttachChatOptions
    {
        $this->credential = $credential;
        return $this;
    }

    /**
     * @internal
     */
    public static function export(?ConversationalAttachChatOptions $options): array
    {
        if ($options === null) {
            return [];
        }
        return [
            "model" => ConversationalModelOptions::export($options->model),
            "credential" => $options->credential?->export(),
        ];
    }

    public function __debugInfo(): array
    {
        return [
            "model" => $this->model,
            "credential" => $this->credential,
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
        return "ConversationalAttachChatOptions(" . implode(", ", $parts) . ")";
    }
}
