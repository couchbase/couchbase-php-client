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
 * URL binding for an Eventing function.
 *
 * @since 4.7.0
 */
class EventingFunctionUrlBinding
{
    private string $hostname;
    private string $alias;
    private EventingFunctionUrlAuth $auth;
    private bool $allowCookies;
    private bool $validateSslCertificate;

    /**
     * @param string $hostname target URL hostname
     * @param string $alias symbolic name used in handler code
     * @param EventingFunctionUrlAuth|null $auth authentication configuration (defaults to no-auth)
     * @param bool $allowCookies whether HTTP cookies are allowed
     * @param bool $validateSslCertificate whether to validate TLS certificates
     *
     * @since 4.7.0
     */
    public function __construct(
        string $hostname,
        string $alias,
        ?EventingFunctionUrlAuth $auth = null,
        bool $allowCookies = false,
        bool $validateSslCertificate = true
    )
    {
        $this->hostname = $hostname;
        $this->alias = $alias;
        $this->auth = $auth ?? new EventingFunctionUrlNoAuth();
        $this->allowCookies = $allowCookies;
        $this->validateSslCertificate = $validateSslCertificate;
    }

    /**
     * Static helper to keep code more readable.
     *
     * @param string $hostname target URL hostname
     * @param string $alias symbolic name used in handler code
     * @param EventingFunctionUrlAuth|null $auth authentication configuration (defaults to no-auth)
     * @param bool $allowCookies whether HTTP cookies are allowed
     * @param bool $validateSslCertificate whether to validate TLS certificates
     *
     * @return EventingFunctionUrlBinding
     * @since 4.7.0
     */
    public static function build(
        string $hostname,
        string $alias,
        ?EventingFunctionUrlAuth $auth = null,
        bool $allowCookies = false,
        bool $validateSslCertificate = true
    ): EventingFunctionUrlBinding
    {
        return new EventingFunctionUrlBinding($hostname, $alias, $auth, $allowCookies, $validateSslCertificate);
    }

    /**
     * Gets the target URL hostname.
     *
     * @return string
     * @since 4.7.0
     */
    public function hostname(): string
    {
        return $this->hostname;
    }

    /**
     * Gets the binding alias.
     *
     * @return string
     * @since 4.7.0
     */
    public function alias(): string
    {
        return $this->alias;
    }

    /**
     * Gets the authentication configuration.
     *
     * @return EventingFunctionUrlAuth
     * @since 4.7.0
     */
    public function auth(): EventingFunctionUrlAuth
    {
        return $this->auth;
    }

    /**
     * Whether HTTP cookies are allowed.
     *
     * @return bool
     * @since 4.7.0
     */
    public function allowCookies(): bool
    {
        return $this->allowCookies;
    }

    /**
     * Whether TLS certificates are validated.
     *
     * @return bool
     * @since 4.7.0
     */
    public function validateSslCertificate(): bool
    {
        return $this->validateSslCertificate;
    }

    /**
     * Sets the target URL hostname.
     *
     * @param string $hostname
     * @return EventingFunctionUrlBinding
     * @since 4.7.0
     */
    public function setHostname(string $hostname): EventingFunctionUrlBinding
    {
        $this->hostname = $hostname;
        return $this;
    }

    /**
     * Sets the binding alias.
     *
     * @param string $alias
     * @return EventingFunctionUrlBinding
     * @since 4.7.0
     */
    public function setAlias(string $alias): EventingFunctionUrlBinding
    {
        $this->alias = $alias;
        return $this;
    }

    /**
     * Sets the authentication configuration.
     *
     * @param EventingFunctionUrlAuth $auth
     * @return EventingFunctionUrlBinding
     * @since 4.7.0
     */
    public function setAuth(EventingFunctionUrlAuth $auth): EventingFunctionUrlBinding
    {
        $this->auth = $auth;
        return $this;
    }

    /**
     * Sets whether HTTP cookies are allowed.
     *
     * @param bool $allowCookies
     * @return EventingFunctionUrlBinding
     * @since 4.7.0
     */
    public function setAllowCookies(bool $allowCookies): EventingFunctionUrlBinding
    {
        $this->allowCookies = $allowCookies;
        return $this;
    }

    /**
     * Sets whether TLS certificates are validated.
     *
     * @param bool $validateSslCertificate
     * @return EventingFunctionUrlBinding
     * @since 4.7.0
     */
    public function setValidateSslCertificate(bool $validateSslCertificate): EventingFunctionUrlBinding
    {
        $this->validateSslCertificate = $validateSslCertificate;
        return $this;
    }

    /**
     * @internal
     * @param EventingFunctionUrlBinding $binding
     * @return array
     * @since 4.7.0
     */
    public static function export(EventingFunctionUrlBinding $binding): array
    {
        return [
            'hostname' => $binding->hostname,
            'alias' => $binding->alias,
            'auth' => $binding->auth->export(),
            'allowCookies' => $binding->allowCookies,
            'validateSslCertificate' => $binding->validateSslCertificate,
        ];
    }

    /**
     * @internal
     * @param array $data
     * @return EventingFunctionUrlBinding
     * @since 4.7.0
     */
    public static function import(array $data): EventingFunctionUrlBinding
    {
        $authData = $data['auth'] ?? ['authType' => 'no-auth'];
        $authType = $authData['authType'] ?? 'no-auth';
        if ($authType === 'basic') {
            $password = $authData['password'] ?? null;
            if ($password === '' || $password === '*****') {
                $password = null;
            }
            $auth = new EventingFunctionUrlAuthBasic($authData['username'] ?? '', $password);
        } elseif ($authType === 'digest') {
            $password = $authData['password'] ?? null;
            if ($password === '' || $password === '*****') {
                $password = null;
            }
            $auth = new EventingFunctionUrlAuthDigest($authData['username'] ?? '', $password);
        } elseif ($authType === 'bearer') {
            $key = $authData['bearerKey'] ?? null;
            if ($key === '' || $key === '*****') {
                $key = null;
            }
            $auth = new EventingFunctionUrlAuthBearer($key);
        } else {
            $auth = new EventingFunctionUrlNoAuth();
        }

        return new EventingFunctionUrlBinding(
            $data['hostname'],
            $data['alias'],
            $auth,
            (bool) ($data['allowCookies'] ?? false),
            (bool) ($data['validateSslCertificate'] ?? true)
        );
    }
}
