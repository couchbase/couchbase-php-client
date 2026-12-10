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

use Couchbase\QueryScanConsistency;

/**
 * Configuration settings for an Eventing function.
 *
 * @since 4.7.0
 */
class EventingFunctionSettings
{
    private ?int $cppWorkerThreadCount = null;
    private ?string $dcpStreamBoundary = null;
    private ?string $description = null;
    private ?string $deploymentStatus = null;
    private ?string $processingStatus = null;
    private ?string $logLevel = null;
    private ?string $languageCompatibility = null;
    private ?int $executionTimeout = null;
    private ?int $lcbInstCapacity = null;
    private ?int $lcbRetryCount = null;
    private ?int $lcbTimeout = null;
    private ?string $queryConsistency = null;
    private ?int $numTimerPartitions = null;
    private ?int $sockBatchSize = null;
    private ?int $tickDuration = null;
    private ?int $timerContextSize = null;
    private ?string $userPrefix = null;
    private ?int $bucketCacheSize = null;
    private ?int $bucketCacheAge = null;
    private ?int $curlMaxAllowedRespSize = null;
    private ?bool $queryPrepareAll = null;
    private ?int $workerCount = null;
    /**
     * @var string[]|null
     */
    private ?array $handlerHeaders = null;
    /**
     * @var string[]|null
     */
    private ?array $handlerFooters = null;
    private ?bool $enableAppLogRotation = null;
    private ?string $appLogDir = null;
    private ?int $appLogMaxSize = null;
    private ?int $appLogMaxFiles = null;
    private ?int $checkpointInterval = null;

    /**
     * Static helper to keep code more readable.
     *
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public static function build(): EventingFunctionSettings
    {
        return new EventingFunctionSettings();
    }

    /**
     * Gets the number of threads each worker utilizes.
     *
     * @return int|null
     * @since 4.7.0
     */
    public function cppWorkerThreadCount(): ?int
    {
        return $this->cppWorkerThreadCount;
    }

    /**
     * Sets the number of threads each worker utilizes.
     *
     * @param int $count
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setCppWorkerThreadCount(int $count): EventingFunctionSettings
    {
        $this->cppWorkerThreadCount = $count;
        return $this;
    }

    /**
     * Gets where the DCP stream starts from.
     *
     * @return string|null
     * @see EventingFunctionDcpBoundary
     * @since 4.7.0
     */
    public function dcpStreamBoundary(): ?string
    {
        return $this->dcpStreamBoundary;
    }

    /**
     * Sets where the DCP stream starts from.
     *
     * @param string $boundary
     * @return EventingFunctionSettings
     * @see EventingFunctionDcpBoundary
     * @since 4.7.0
     */
    public function setDcpStreamBoundary(string $boundary): EventingFunctionSettings
    {
        $this->dcpStreamBoundary = $boundary;
        return $this;
    }

    /**
     * Gets the free-form handler description.
     *
     * @return string|null
     * @since 4.7.0
     */
    public function description(): ?string
    {
        return $this->description;
    }

    /**
     * Sets the free-form handler description.
     *
     * @param string $description
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setDescription(string $description): EventingFunctionSettings
    {
        $this->description = $description;
        return $this;
    }

    /**
     * Gets the deployment status.
     *
     * @return string|null
     * @see EventingFunctionDeploymentStatus
     * @since 4.7.0
     */
    public function deploymentStatus(): ?string
    {
        return $this->deploymentStatus;
    }

    /**
     * Sets the deployment status.
     *
     * @param string $status
     * @return EventingFunctionSettings
     * @see EventingFunctionDeploymentStatus
     * @since 4.7.0
     */
    public function setDeploymentStatus(string $status): EventingFunctionSettings
    {
        $this->deploymentStatus = $status;
        return $this;
    }

    /**
     * Gets the processing status.
     *
     * @return string|null
     * @see EventingFunctionProcessingStatus
     * @since 4.7.0
     */
    public function processingStatus(): ?string
    {
        return $this->processingStatus;
    }

    /**
     * Sets the processing status.
     *
     * @param string $status
     * @return EventingFunctionSettings
     * @see EventingFunctionProcessingStatus
     * @since 4.7.0
     */
    public function setProcessingStatus(string $status): EventingFunctionSettings
    {
        $this->processingStatus = $status;
        return $this;
    }

    /**
     * Gets the system logging level.
     *
     * @return string|null
     * @see EventingFunctionLogLevel
     * @since 4.7.0
     */
    public function logLevel(): ?string
    {
        return $this->logLevel;
    }

    /**
     * Sets the system logging level.
     *
     * @param string $logLevel
     * @return EventingFunctionSettings
     * @see EventingFunctionLogLevel
     * @since 4.7.0
     */
    public function setLogLevel(string $logLevel): EventingFunctionSettings
    {
        $this->logLevel = $logLevel;
        return $this;
    }

    /**
     * Gets the Eventing language compatibility version.
     *
     * @return string|null
     * @see EventingFunctionLanguageCompatibility
     * @since 4.7.0
     */
    public function languageCompatibility(): ?string
    {
        return $this->languageCompatibility;
    }

    /**
     * Sets the Eventing language compatibility version.
     *
     * @param string $version
     * @return EventingFunctionSettings
     * @see EventingFunctionLanguageCompatibility
     * @since 4.7.0
     */
    public function setLanguageCompatibility(string $version): EventingFunctionSettings
    {
        $this->languageCompatibility = $version;
        return $this;
    }

    /**
     * Gets the maximum execution timeout in seconds.
     *
     * @return int|null duration in seconds
     * @since 4.7.0
     */
    public function executionTimeout(): ?int
    {
        return $this->executionTimeout;
    }

    /**
     * Sets the maximum execution timeout in seconds.
     *
     * @param int $seconds duration in seconds
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setExecutionTimeout(int $seconds): EventingFunctionSettings
    {
        $this->executionTimeout = $seconds;
        return $this;
    }

    /**
     * Gets the maximum number of pooled libcouchbase instances.
     *
     * @return int|null
     * @since 4.7.0
     */
    public function lcbInstCapacity(): ?int
    {
        return $this->lcbInstCapacity;
    }

    /**
     * Sets the maximum number of pooled libcouchbase instances.
     *
     * @param int $capacity
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setLcbInstCapacity(int $capacity): EventingFunctionSettings
    {
        $this->lcbInstCapacity = $capacity;
        return $this;
    }

    /**
     * Gets the retry count for retriable libcouchbase failures.
     *
     * @return int|null
     * @since 4.7.0
     */
    public function lcbRetryCount(): ?int
    {
        return $this->lcbRetryCount;
    }

    /**
     * Sets the retry count for retriable libcouchbase failures.
     *
     * @param int $count
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setLcbRetryCount(int $count): EventingFunctionSettings
    {
        $this->lcbRetryCount = $count;
        return $this;
    }

    /**
     * Gets the libcouchbase operation timeout in seconds.
     *
     * @return int|null duration in seconds
     * @since 4.7.0
     */
    public function lcbTimeout(): ?int
    {
        return $this->lcbTimeout;
    }

    /**
     * Sets the libcouchbase operation timeout in seconds.
     *
     * @param int $seconds duration in seconds
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setLcbTimeout(int $seconds): EventingFunctionSettings
    {
        $this->lcbTimeout = $seconds;
        return $this;
    }

    /**
     * Gets the scan consistency used by N1QL queries in the handler.
     *
     * @return string|null
     * @see QueryScanConsistency
     * @since 4.7.0
     */
    public function queryConsistency(): ?string
    {
        return $this->queryConsistency;
    }

    /**
     * Sets the scan consistency used by N1QL queries in the handler.
     *
     * @param string $consistency
     * @return EventingFunctionSettings
     * @see QueryScanConsistency
     * @since 4.7.0
     */
    public function setQueryConsistency(string $consistency): EventingFunctionSettings
    {
        $this->queryConsistency = $consistency;
        return $this;
    }

    /**
     * Gets the number of timer partitions.
     *
     * @return int|null
     * @since 4.7.0
     */
    public function numTimerPartitions(): ?int
    {
        return $this->numTimerPartitions;
    }

    /**
     * Sets the number of timer partitions.
     *
     * @param int $partitions
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setNumTimerPartitions(int $partitions): EventingFunctionSettings
    {
        $this->numTimerPartitions = $partitions;
        return $this;
    }

    /**
     * Gets the batch size for messages from producer to consumer.
     *
     * @return int|null
     * @since 4.7.0
     */
    public function sockBatchSize(): ?int
    {
        return $this->sockBatchSize;
    }

    /**
     * Sets the batch size for messages from producer to consumer.
     *
     * @param int $batchSize
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setSockBatchSize(int $batchSize): EventingFunctionSettings
    {
        $this->sockBatchSize = $batchSize;
        return $this;
    }

    /**
     * Gets the tick duration in milliseconds.
     *
     * @return int|null duration in milliseconds
     * @since 4.7.0
     */
    public function tickDuration(): ?int
    {
        return $this->tickDuration;
    }

    /**
     * Sets the tick duration in milliseconds.
     *
     * @param int $milliseconds duration in milliseconds
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setTickDuration(int $milliseconds): EventingFunctionSettings
    {
        $this->tickDuration = $milliseconds;
        return $this;
    }

    /**
     * Gets the size limit of timer context objects.
     *
     * @return int|null
     * @since 4.7.0
     */
    public function timerContextSize(): ?int
    {
        return $this->timerContextSize;
    }

    /**
     * Sets the size limit of timer context objects.
     *
     * @param int $size
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setTimerContextSize(int $size): EventingFunctionSettings
    {
        $this->timerContextSize = $size;
        return $this;
    }

    /**
     * Gets the key prefix for metadata stored by the handler.
     *
     * @return string|null
     * @since 4.7.0
     */
    public function userPrefix(): ?string
    {
        return $this->userPrefix;
    }

    /**
     * Sets the key prefix for metadata stored by the handler.
     *
     * @param string $prefix
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setUserPrefix(string $prefix): EventingFunctionSettings
    {
        $this->userPrefix = $prefix;
        return $this;
    }

    /**
     * Gets the maximum bucket cache size in bytes.
     *
     * @return int|null
     * @since 4.7.0
     */
    public function bucketCacheSize(): ?int
    {
        return $this->bucketCacheSize;
    }

    /**
     * Sets the maximum bucket cache size in bytes.
     *
     * @param int $size
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setBucketCacheSize(int $size): EventingFunctionSettings
    {
        $this->bucketCacheSize = $size;
        return $this;
    }

    /**
     * Gets the bucket cache age in milliseconds.
     *
     * @return int|null duration in milliseconds
     * @since 4.7.0
     */
    public function bucketCacheAge(): ?int
    {
        return $this->bucketCacheAge;
    }

    /**
     * Sets the bucket cache age in milliseconds.
     *
     * @param int $milliseconds duration in milliseconds
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setBucketCacheAge(int $milliseconds): EventingFunctionSettings
    {
        $this->bucketCacheAge = $milliseconds;
        return $this;
    }

    /**
     * Gets the maximum allowed cURL response size in megabytes.
     *
     * @return int|null
     * @since 4.7.0
     */
    public function curlMaxAllowedRespSize(): ?int
    {
        return $this->curlMaxAllowedRespSize;
    }

    /**
     * Sets the maximum allowed cURL response size in megabytes.
     *
     * @param int $size
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setCurlMaxAllowedRespSize(int $size): EventingFunctionSettings
    {
        $this->curlMaxAllowedRespSize = $size;
        return $this;
    }

    /**
     * Whether all N1QL statements in the handler are automatically prepared.
     *
     * @return bool|null
     * @since 4.7.0
     */
    public function queryPrepareAll(): ?bool
    {
        return $this->queryPrepareAll;
    }

    /**
     * Sets whether all N1QL statements in the handler are automatically prepared.
     *
     * @param bool $prepareAll
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setQueryPrepareAll(bool $prepareAll): EventingFunctionSettings
    {
        $this->queryPrepareAll = $prepareAll;
        return $this;
    }

    /**
     * Gets the number of worker processes per Eventing node.
     *
     * @return int|null
     * @since 4.7.0
     */
    public function workerCount(): ?int
    {
        return $this->workerCount;
    }

    /**
     * Sets the number of worker processes per Eventing node.
     *
     * @param int $count
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setWorkerCount(int $count): EventingFunctionSettings
    {
        $this->workerCount = $count;
        return $this;
    }

    /**
     * Gets code lines automatically prepended to the handler code.
     *
     * @return string[]|null
     * @since 4.7.0
     */
    public function handlerHeaders(): ?array
    {
        return $this->handlerHeaders;
    }

    /**
     * Sets code lines automatically prepended to the handler code.
     *
     * @param string[] $headers
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setHandlerHeaders(array $headers): EventingFunctionSettings
    {
        $this->handlerHeaders = $headers;
        return $this;
    }

    /**
     * Gets code lines automatically appended to the handler code.
     *
     * @return string[]|null
     * @since 4.7.0
     */
    public function handlerFooters(): ?array
    {
        return $this->handlerFooters;
    }

    /**
     * Sets code lines automatically appended to the handler code.
     *
     * @param string[] $footers
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setHandlerFooters(array $footers): EventingFunctionSettings
    {
        $this->handlerFooters = $footers;
        return $this;
    }

    /**
     * Whether application log rotation is enabled.
     *
     * @return bool|null
     * @since 4.7.0
     */
    public function enableAppLogRotation(): ?bool
    {
        return $this->enableAppLogRotation;
    }

    /**
     * Sets whether application log rotation is enabled.
     *
     * @param bool $enable
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setEnableAppLogRotation(bool $enable): EventingFunctionSettings
    {
        $this->enableAppLogRotation = $enable;
        return $this;
    }

    /**
     * Gets the application log directory path.
     *
     * @return string|null
     * @since 4.7.0
     */
    public function appLogDir(): ?string
    {
        return $this->appLogDir;
    }

    /**
     * Sets the application log directory path.
     *
     * @param string $dir
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setAppLogDir(string $dir): EventingFunctionSettings
    {
        $this->appLogDir = $dir;
        return $this;
    }

    /**
     * Gets the maximum application log file size in bytes.
     *
     * @return int|null
     * @since 4.7.0
     */
    public function appLogMaxSize(): ?int
    {
        return $this->appLogMaxSize;
    }

    /**
     * Sets the maximum application log file size in bytes.
     *
     * @param int $size
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setAppLogMaxSize(int $size): EventingFunctionSettings
    {
        $this->appLogMaxSize = $size;
        return $this;
    }

    /**
     * Gets the maximum number of rotated application log files.
     *
     * @return int|null
     * @since 4.7.0
     */
    public function appLogMaxFiles(): ?int
    {
        return $this->appLogMaxFiles;
    }

    /**
     * Sets the maximum number of rotated application log files.
     *
     * @param int $maxFiles
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setAppLogMaxFiles(int $maxFiles): EventingFunctionSettings
    {
        $this->appLogMaxFiles = $maxFiles;
        return $this;
    }

    /**
     * Gets the checkpoint interval in seconds.
     *
     * @return int|null duration in seconds
     * @since 4.7.0
     */
    public function checkpointInterval(): ?int
    {
        return $this->checkpointInterval;
    }

    /**
     * Sets the checkpoint interval in seconds.
     *
     * @param int $seconds duration in seconds
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public function setCheckpointInterval(int $seconds): EventingFunctionSettings
    {
        $this->checkpointInterval = $seconds;
        return $this;
    }

    /**
     * @internal
     * @param EventingFunctionSettings $settings
     * @return array
     * @since 4.7.0
     */
    public static function export(EventingFunctionSettings $settings): array
    {
        $exported = [];
        $fields = [
            'cppWorkerThreadCount',
            'dcpStreamBoundary',
            'description',
            'deploymentStatus',
            'processingStatus',
            'logLevel',
            'languageCompatibility',
            'executionTimeout',
            'lcbInstCapacity',
            'lcbRetryCount',
            'lcbTimeout',
            'queryConsistency',
            'numTimerPartitions',
            'sockBatchSize',
            'tickDuration',
            'timerContextSize',
            'userPrefix',
            'bucketCacheSize',
            'bucketCacheAge',
            'curlMaxAllowedRespSize',
            'queryPrepareAll',
            'workerCount',
            'handlerHeaders',
            'handlerFooters',
            'enableAppLogRotation',
            'appLogDir',
            'appLogMaxSize',
            'appLogMaxFiles',
            'checkpointInterval',
        ];
        foreach ($fields as $field) {
            if ($settings->$field !== null) {
                $exported[$field] = $settings->$field;
            }
        }
        return $exported;
    }

    /**
     * @internal
     * @param array $data
     * @return EventingFunctionSettings
     * @since 4.7.0
     */
    public static function import(array $data): EventingFunctionSettings
    {
        $settings = new EventingFunctionSettings();
        if (array_key_exists('cppWorkerThreadCount', $data)) {
            $settings->setCppWorkerThreadCount($data['cppWorkerThreadCount']);
        }
        if (array_key_exists('dcpStreamBoundary', $data)) {
            $settings->setDcpStreamBoundary($data['dcpStreamBoundary']);
        }
        if (array_key_exists('description', $data)) {
            $settings->setDescription($data['description']);
        }
        if (array_key_exists('deploymentStatus', $data)) {
            $settings->setDeploymentStatus($data['deploymentStatus']);
        }
        if (array_key_exists('processingStatus', $data)) {
            $settings->setProcessingStatus($data['processingStatus']);
        }
        if (array_key_exists('logLevel', $data)) {
            $settings->setLogLevel($data['logLevel']);
        }
        if (array_key_exists('languageCompatibility', $data)) {
            $settings->setLanguageCompatibility($data['languageCompatibility']);
        }
        if (array_key_exists('executionTimeout', $data)) {
            $settings->setExecutionTimeout($data['executionTimeout']);
        }
        if (array_key_exists('lcbInstCapacity', $data)) {
            $settings->setLcbInstCapacity($data['lcbInstCapacity']);
        }
        if (array_key_exists('lcbRetryCount', $data)) {
            $settings->setLcbRetryCount($data['lcbRetryCount']);
        }
        if (array_key_exists('lcbTimeout', $data)) {
            $settings->setLcbTimeout($data['lcbTimeout']);
        }
        if (array_key_exists('queryConsistency', $data)) {
            $settings->setQueryConsistency($data['queryConsistency']);
        }
        if (array_key_exists('numTimerPartitions', $data)) {
            $settings->setNumTimerPartitions($data['numTimerPartitions']);
        }
        if (array_key_exists('sockBatchSize', $data)) {
            $settings->setSockBatchSize($data['sockBatchSize']);
        }
        if (array_key_exists('tickDuration', $data)) {
            $settings->setTickDuration($data['tickDuration']);
        }
        if (array_key_exists('timerContextSize', $data)) {
            $settings->setTimerContextSize($data['timerContextSize']);
        }
        if (array_key_exists('userPrefix', $data)) {
            $settings->setUserPrefix($data['userPrefix']);
        }
        if (array_key_exists('bucketCacheSize', $data)) {
            $settings->setBucketCacheSize($data['bucketCacheSize']);
        }
        if (array_key_exists('bucketCacheAge', $data)) {
            $settings->setBucketCacheAge($data['bucketCacheAge']);
        }
        if (array_key_exists('curlMaxAllowedRespSize', $data)) {
            $settings->setCurlMaxAllowedRespSize($data['curlMaxAllowedRespSize']);
        }
        if (array_key_exists('queryPrepareAll', $data)) {
            $settings->setQueryPrepareAll($data['queryPrepareAll']);
        }
        if (array_key_exists('workerCount', $data)) {
            $settings->setWorkerCount($data['workerCount']);
        }
        if (array_key_exists('handlerHeaders', $data)) {
            $settings->setHandlerHeaders($data['handlerHeaders']);
        }
        if (array_key_exists('handlerFooters', $data)) {
            $settings->setHandlerFooters($data['handlerFooters']);
        }
        if (array_key_exists('enableAppLogRotation', $data)) {
            $settings->setEnableAppLogRotation($data['enableAppLogRotation']);
        }
        if (array_key_exists('appLogDir', $data)) {
            $settings->setAppLogDir($data['appLogDir']);
        }
        if (array_key_exists('appLogMaxSize', $data)) {
            $settings->setAppLogMaxSize($data['appLogMaxSize']);
        }
        if (array_key_exists('appLogMaxFiles', $data)) {
            $settings->setAppLogMaxFiles($data['appLogMaxFiles']);
        }
        if (array_key_exists('checkpointInterval', $data)) {
            $settings->setCheckpointInterval($data['checkpointInterval']);
        }
        return $settings;
    }
}
