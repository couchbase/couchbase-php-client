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

namespace Couchbase;

/**
 * Target readiness state for {@link Cluster::waitUntilReady()} and {@link Bucket::waitUntilReady()}.
 *
 * @since 4.7.0
 */
interface ClusterState
{
    /**
     * Every reachable endpoint of every requested service is responsive.
     */
    public const ONLINE = "online";

    /**
     * At least one endpoint of every requested service is responsive.
     */
    public const DEGRADED = "degraded";

    /**
     * Not a valid target state for waitUntilReady; passing it throws InvalidArgumentException.
     */
    public const OFFLINE = "offline";
}
