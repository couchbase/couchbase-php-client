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
 * Composite lifecycle status of an Eventing function.
 *
 * @since 4.7.0
 */
interface EventingFunctionStatus
{
    public const UNDEPLOYED = "undeployed";
    public const DEPLOYING = "deploying";
    public const DEPLOYED = "deployed";
    public const UNDEPLOYING = "undeploying";
    public const PAUSED = "paused";
    public const PAUSING = "pausing";
    public const RESUMING = "resuming";
    public const UNKNOWN = "unknown";
}
