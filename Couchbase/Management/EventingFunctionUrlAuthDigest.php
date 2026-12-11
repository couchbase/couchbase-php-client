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

namespace Couchbase\Management;

/**
 * HTTP Digest authentication for an Eventing URL binding.
 *
 * @since 4.7.0
 */
class EventingFunctionUrlAuthDigest implements EventingFunctionUrlAuth
{
    private string $username;
    private ?string $password;

    /**
     * @param string $username
     * @param string|null $password
     *
     * @since 4.7.0
     */
    public function __construct(string $username, ?string $password = null)
    {
        $this->username = $username;
        $this->password = $password;
    }

    /**
     * Static helper to keep code more readable.
     *
     * @param string $username
     * @param string|null $password
     *
     * @return EventingFunctionUrlAuthDigest
     * @since 4.7.0
     */
    public static function build(string $username, ?string $password = null): EventingFunctionUrlAuthDigest
    {
        return new EventingFunctionUrlAuthDigest($username, $password);
    }

    /**
     * Gets the username.
     *
     * @return string
     * @since 4.7.0
     */
    public function username(): string
    {
        return $this->username;
    }

    /**
     * Gets the password, or null when not present in server responses.
     *
     * @return string|null
     * @since 4.7.0
     */
    public function password(): ?string
    {
        return $this->password;
    }

    /**
     * Sets the username.
     *
     * @param string $username
     * @return EventingFunctionUrlAuthDigest
     * @since 4.7.0
     */
    public function setUsername(string $username): EventingFunctionUrlAuthDigest
    {
        $this->username = $username;
        return $this;
    }

    /**
     * Sets the password.
     *
     * @param string|null $password
     * @return EventingFunctionUrlAuthDigest
     * @since 4.7.0
     */
    public function setPassword(?string $password): EventingFunctionUrlAuthDigest
    {
        $this->password = $password;
        return $this;
    }

    /**
     * @internal
     * @return array
     * @since 4.7.0
     */
    public function export(): array
    {
        $exported = [
            'authType' => 'digest',
            'username' => $this->username,
        ];
        if ($this->password !== null) {
            $exported['password'] = $this->password;
        }
        return $exported;
    }
}
