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
 * Credentials for the LLM backing a Conversational Query request or chat.
 *
 * @since 4.7.0
 */
class ConversationalModelCredential
{
    private const TYPE_CAPELLA = "capella";
    private const TYPE_CREDENTIAL_STORE = "credentialStore";
    private const TYPE_API_KEY = "apiKey";

    private string $type;
    private ?string $email = null;
    private ?string $password = null;
    private ?string $organizationId = null;
    private ?string $credentialName = null;
    private ?string $key = null;

    private function __construct(string $type)
    {
        $this->type = $type;
    }

    /**
     * Authenticates with Capella credentials.
     *
     * @param string $email Capella account email
     * @param string $password Capella account password
     * @param string $organizationId Capella organization identifier
     *
     * @return ConversationalModelCredential
     * @since 4.7.0
     */
    public static function capella(
        string $email,
        string $password,
        string $organizationId
    ): ConversationalModelCredential
    {
        $cred = new self(self::TYPE_CAPELLA);
        $cred->email = $email;
        $cred->password = $password;
        $cred->organizationId = $organizationId;
        return $cred;
    }

    /**
     * Authenticates using a named entry in the Query credential store.
     *
     * @param string $credentialName name of the credential in the store
     *
     * @return ConversationalModelCredential
     * @since 4.7.0
     */
    public static function credentialStore(string $credentialName): ConversationalModelCredential
    {
        $cred = new self(self::TYPE_CREDENTIAL_STORE);
        $cred->credentialName = $credentialName;
        return $cred;
    }

    /**
     * Authenticates with a raw API key for the configured model provider.
     *
     * @param string $key provider API key
     *
     * @return ConversationalModelCredential
     * @since 4.7.0
     */
    public static function apiKey(string $key): ConversationalModelCredential
    {
        $cred = new self(self::TYPE_API_KEY);
        $cred->key = $key;
        return $cred;
    }

    /**
     * @internal
     */
    public function export(): array
    {
        switch ($this->type) {
            case self::TYPE_CAPELLA:
                return [
                    "type" => self::TYPE_CAPELLA,
                    "email" => $this->email,
                    "password" => $this->password,
                    "organizationId" => $this->organizationId,
                ];
            case self::TYPE_CREDENTIAL_STORE:
                return [
                    "type" => self::TYPE_CREDENTIAL_STORE,
                    "credentialName" => $this->credentialName,
                ];
            default:
                return [
                    "type" => self::TYPE_API_KEY,
                    "key" => $this->key,
                ];
        }
    }

    public function __debugInfo(): array
    {
        switch ($this->type) {
            case self::TYPE_CAPELLA:
                return [
                    "type" => self::TYPE_CAPELLA,
                    "email" => $this->email,
                    "password" => "<redacted>",
                    "organizationId" => $this->organizationId,
                ];
            case self::TYPE_CREDENTIAL_STORE:
                return [
                    "type" => self::TYPE_CREDENTIAL_STORE,
                    "credentialName" => $this->credentialName,
                ];
            default:
                return [
                    "type" => self::TYPE_API_KEY,
                    "key" => "<redacted>",
                ];
        }
    }

    public function __toString(): string
    {
        switch ($this->type) {
            case self::TYPE_CAPELLA:
                return sprintf(
                    "ConversationalModelCredential(type=capella, email=%s, password=<redacted>, organizationId=%s)",
                    $this->email ?? "",
                    $this->organizationId ?? ""
                );
            case self::TYPE_CREDENTIAL_STORE:
                return sprintf(
                    "ConversationalModelCredential(type=credentialStore, credentialName=%s)",
                    $this->credentialName ?? ""
                );
            default:
                return "ConversationalModelCredential(type=apiKey, key=<redacted>)";
        }
    }
}
