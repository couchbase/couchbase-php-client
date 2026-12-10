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
 * Language compatibility level for an Eventing function.
 *
 * @since 4.7.0
 */
interface EventingFunctionLanguageCompatibility
{
    public const VERSION_6_0_0 = "6.0.0";
    public const VERSION_6_5_0 = "6.5.0";
    public const VERSION_6_6_2 = "6.6.2";
    public const VERSION_7_2_0 = "7.2.0";
}
