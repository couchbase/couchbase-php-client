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

use Couchbase\Observability\ObservabilityHandler;
use IteratorAggregate;
use Throwable;
use Traversable;

/**
 * Interface for ScanResults containing the iterator which streams back the ScanResults
 */
class ScanResults implements IteratorAggregate
{
    /**
     * @var resource|null
     */
    private $coreScanResult = null;
    /**
     * @var resource keeps the connection from being freed while the scan can still use it
     */
    private $core;
    private Transcoder $transcoder;
    private ?ObservabilityHandler $observabilityHandler = null;
    private bool $observabilityFinished = false;

    /**
     * @param $core
     * @param string $bucketName
     * @param string $scopeName
     * @param string $collectionName
     * @param array $type
     * @param array $options
     * @param Transcoder $transcoder
     * @param ObservabilityHandler|null $observabilityHandler
     *
     * @internal
     *
     * @since 4.1.6
     */
    public function __construct(
        $core,
        string $bucketName,
        string $scopeName,
        string $collectionName,
        array $type,
        array $options,
        Transcoder $transcoder,
        ?ObservabilityHandler $observabilityHandler = null
    )
    {
        $this->core = $core;
        if ($observabilityHandler !== null) {
            $attributes = [];
            try {
                $this->coreScanResult = \Couchbase\Extension\createDocumentScanResult(
                    $core,
                    $bucketName,
                    $scopeName,
                    $collectionName,
                    $type,
                    $options,
                    $observabilityHandler->getCoreSpansArray(),
                    $attributes
                );
            } catch (Throwable $e) {
                $opSpan = $observabilityHandler->getOpSpan();
                foreach ($attributes as $key => $value) {
                    $opSpan->addTag($key, $value);
                }
                throw $e;
            }
        } else {
            $this->coreScanResult = \Couchbase\Extension\createDocumentScanResult(
                $core,
                $bucketName,
                $scopeName,
                $collectionName,
                $type,
                $options
            );
        }
        $this->transcoder = $transcoder;
        $this->observabilityHandler = $observabilityHandler;
    }

    public function __destruct()
    {
        try {
            $this->finishObservability();
        } catch (Throwable) {
        }
    }

    private function finishObservability(?Throwable $error = null): void
    {
        if ($this->observabilityFinished || $this->observabilityHandler === null || $this->coreScanResult === null) {
            return;
        }
        $this->observabilityFinished = true;

        $attributes = [];
        \Couchbase\Extension\documentScanCollectSpans(
            $this->coreScanResult,
            $this->observabilityHandler->getCoreSpansArray(),
            $attributes
        );
        $opSpan = $this->observabilityHandler->getOpSpan();
        foreach ($attributes as $key => $value) {
            $opSpan->addTag($key, $value);
        }

        if ($error !== null) {
            $this->observabilityHandler->addError($error);
        } else {
            $this->observabilityHandler->setSuccess();
        }
        $this->observabilityHandler->createSpansFromCore();
        $this->observabilityHandler->end();
    }

    /**
     * Returns the iterator which streams through the ScanResults
     *
     * @return Traversable
     *
     * @since 4.1.6
     */
    public function getIterator(): Traversable
    {
        return (function () {
            try {
                $res = \Couchbase\Extension\documentScanNextItem($this->coreScanResult);
                while (!is_null($res)) {
                    yield new ScanResult($res, $this->transcoder);
                    $res = \Couchbase\Extension\documentScanNextItem($this->coreScanResult);
                }
                $this->finishObservability();
            } catch (Throwable $e) {
                try {
                    $this->finishObservability($e);
                } catch (Throwable) {
                }
                throw $e;
            }
        })();
    }
}
