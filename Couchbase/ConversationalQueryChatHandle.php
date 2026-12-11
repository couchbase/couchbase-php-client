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
use Couchbase\Exception\InvalidArgumentException;

/**
 * Opaque, serializable snapshot of a Conversational Query chat's identity and routing state.
 *
 * @since 4.7.0
 */
class ConversationalQueryChatHandle
{
    private string $chatId;
    private ?string $owner;

    private function __construct(string $chatId, ?string $owner)
    {
        $this->chatId = $chatId;
        $this->owner = $owner;
    }

    /**
     * Deserializes a chat handle previously produced by toJson().
     *
     * @param string $json serialized handle JSON
     *
     * @return ConversationalQueryChatHandle
     * @throws InvalidArgumentException if the JSON is malformed or missing required fields
     * @throws CouchbaseException if the couchbase extension is not loaded
     * @since 4.7.0
     */
    public static function fromJson(string $json): ConversationalQueryChatHandle
    {
        self::requireExtension();
        $raw = \Couchbase\Extension\conversationalQueryHandleFromJson($json);
        return self::fromBackend($raw);
    }

    /**
     * Serializes this handle to an opaque JSON string suitable for persistence or transfer.
     *
     * @return string
     * @throws CouchbaseException if the couchbase extension is not loaded
     * @since 4.7.0
     */
    public function toJson(): string
    {
        self::requireExtension();
        return \Couchbase\Extension\conversationalQueryHandleToJson($this->chatId, $this->owner);
    }

    /**
     * @internal
     */
    public static function fromBackend(array $handle): ConversationalQueryChatHandle
    {
        $owner = array_key_exists("owner", $handle) ? $handle["owner"] : null;
        return new self($handle["chatId"], $owner);
    }

    /**
     * @internal
     */
    public function export(): array
    {
        return [
            "chatId" => $this->chatId,
            "owner" => $this->owner,
        ];
    }

    public function __debugInfo(): array
    {
        return [
            "chatId" => $this->chatId,
            "owner" => $this->owner,
        ];
    }

    public function __toString(): string
    {
        return sprintf(
            "ConversationalQueryChatHandle(chatId=%s, owner=%s)",
            $this->chatId,
            $this->owner ?? "null"
        );
    }

    /**
     * @throws CouchbaseException
     */
    private static function requireExtension(): void
    {
        if (!extension_loaded("couchbase")) {
            throw new CouchbaseException("Couchbase extension is not loaded");
        }
    }
}
