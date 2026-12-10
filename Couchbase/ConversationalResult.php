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
 * Result of a one-shot Conversational Query or a multi-turn chat ask operation.
 *
 * @since 4.7.0
 */
class ConversationalResult
{
    private ConversationalMetaData $meta;
    private array $rows;
    private ?string $generatedStatement = null;

    /**
     * @internal
     *
     * @param array $result
     * @param Transcoder $transcoder
     */
    public function __construct(array $result, Transcoder $transcoder)
    {
        $this->meta = new ConversationalMetaData($result["meta"]);
        if (array_key_exists("generatedStatement", $result) && $result["generatedStatement"] !== null) {
            $this->generatedStatement = $result["generatedStatement"];
        }
        $this->rows = [];
        if (array_key_exists("rows", $result) && is_array($result["rows"])) {
            foreach ($result["rows"] as $row) {
                $this->rows[] = $transcoder->decode($row, 0);
            }
        }
    }

    /**
     * Returns metadata generated during execution.
     *
     * @return ConversationalMetaData
     * @since 4.7.0
     */
    public function metaData(): ConversationalMetaData
    {
        return $this->meta;
    }

    /**
     * Returns the decoded result rows.
     *
     * @return array
     * @since 4.7.0
     */
    public function rows(): array
    {
        return $this->rows;
    }

    /**
     * Returns the SQL++ statement generated from the natural-language prompt, if any.
     *
     * @return string|null
     * @since 4.7.0
     */
    public function generatedStatement(): ?string
    {
        return $this->generatedStatement;
    }
}
