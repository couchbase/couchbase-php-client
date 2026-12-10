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
 * Bearer token authentication for an Eventing URL binding.
 *
 * @since 4.7.0
 */
class EventingFunctionUrlAuthBearer implements EventingFunctionUrlAuth
{
    private ?string $key;

    /**
     * @param string|null $key bearer token key
     *
     * @since 4.7.0
     */
    public function __construct(?string $key = null)
    {
        $this->key = $key;
    }

    /**
     * Static helper to keep code more readable.
     *
     * @param string|null $key bearer token key
     *
     * @return EventingFunctionUrlAuthBearer
     * @since 4.7.0
     */
    public static function build(?string $key = null): EventingFunctionUrlAuthBearer
    {
        return new EventingFunctionUrlAuthBearer($key);
    }

    /**
     * Gets the bearer token key, or null when masked/omitted in server responses.
     *
     * @return string|null
     * @since 4.7.0
     */
    public function key(): ?string
    {
        return $this->key;
    }

    /**
     * Sets the bearer token key.
     *
     * @param string|null $key
     * @return EventingFunctionUrlAuthBearer
     * @since 4.7.0
     */
    public function setKey(?string $key): EventingFunctionUrlAuthBearer
    {
        $this->key = $key;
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
            'authType' => 'bearer',
        ];
        if ($this->key !== null) {
            $exported['bearerKey'] = $this->key;
        }
        return $exported;
    }
}
