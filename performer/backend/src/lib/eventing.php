<?php

declare(strict_types=1);

use Couchbase\ClusterInterface;
use Couchbase\RequestSpan;
use Couchbase\Management\DeployFunctionOptions;
use Couchbase\Management\DropFunctionOptions;
use Couchbase\Management\EventingFunction;
use Couchbase\Management\EventingFunctionBucketBinding;
use Couchbase\Management\EventingFunctionConstantBinding;
use Couchbase\Management\EventingFunctionKeyspace;
use Couchbase\Management\EventingFunctionManagerInterface;
use Couchbase\Management\EventingFunctionSettings;
use Couchbase\Management\EventingFunctionState;
use Couchbase\Management\EventingFunctionUrlAuth;
use Couchbase\Management\EventingFunctionUrlAuthBasic;
use Couchbase\Management\EventingFunctionUrlAuthBearer;
use Couchbase\Management\EventingFunctionUrlAuthDigest;
use Couchbase\Management\EventingFunctionUrlBinding;
use Couchbase\Management\EventingFunctionUrlNoAuth;
use Couchbase\Management\EventingStatus;
use Couchbase\Management\FunctionsStatusOptions;
use Couchbase\Management\GetAllFunctionsOptions;
use Couchbase\Management\GetFunctionOptions;
use Couchbase\Management\PauseFunctionOptions;
use Couchbase\Management\ResumeFunctionOptions;
use Couchbase\Management\ScopeEventingFunctionManagerInterface;
use Couchbase\Management\UndeployFunctionOptions;
use Couchbase\Management\UpsertFunctionOptions;

function isEventingOperation(string $op): bool
{
    return str_starts_with($op, 'eventing_');
}

function performEventingOperation(
    ClusterInterface $cluster,
    array $body,
    ?int &$elapsedNanos,
    ?RequestSpan $parentSpan = null
): array
{
    $manager = resolveEventingManager($cluster, $body);
    $opts = $body['options'] ?? [];

    switch ($body['op']) {
        case 'eventing_get_function':
            $options = eventingOptions(GetFunctionOptions::class, $opts, $parentSpan);
            $fn = timed(fn() => $manager->getFunction($body['functionName'], $options), $elapsedNanos);
            return ['eventingFunction' => eventingFunctionToWire($fn)];

        case 'eventing_get_all_functions':
            $options = eventingOptions(GetAllFunctionsOptions::class, $opts, $parentSpan);
            $fns = timed(fn() => $manager->getAllFunctions($options), $elapsedNanos);
            return ['eventingFunctions' => array_map('eventingFunctionToWire', $fns)];

        case 'eventing_functions_status':
            $options = eventingOptions(FunctionsStatusOptions::class, $opts, $parentSpan);
            $status = timed(fn() => $manager->functionsStatus($options), $elapsedNanos);
            return ['eventingStatus' => eventingStatusToWire($status)];

        case 'eventing_upsert_function':
            $fn = eventingFunctionFromWire($body['eventingFunction']);
            $options = eventingOptions(UpsertFunctionOptions::class, $opts, $parentSpan);
            timed(fn() => $manager->upsertFunction($fn, $options), $elapsedNanos);
            return [];

        case 'eventing_drop_function':
            $options = eventingOptions(DropFunctionOptions::class, $opts, $parentSpan);
            timed(fn() => $manager->dropFunction($body['functionName'], $options), $elapsedNanos);
            return [];

        case 'eventing_deploy_function':
            $options = eventingOptions(DeployFunctionOptions::class, $opts, $parentSpan);
            timed(fn() => $manager->deployFunction($body['functionName'], $options), $elapsedNanos);
            return [];

        case 'eventing_undeploy_function':
            $options = eventingOptions(UndeployFunctionOptions::class, $opts, $parentSpan);
            timed(fn() => $manager->undeployFunction($body['functionName'], $options), $elapsedNanos);
            return [];

        case 'eventing_pause_function':
            $options = eventingOptions(PauseFunctionOptions::class, $opts, $parentSpan);
            timed(fn() => $manager->pauseFunction($body['functionName'], $options), $elapsedNanos);
            return [];

        case 'eventing_resume_function':
            $options = eventingOptions(ResumeFunctionOptions::class, $opts, $parentSpan);
            timed(fn() => $manager->resumeFunction($body['functionName'], $options), $elapsedNanos);
            return [];

        default:
            throw new \RuntimeException("unknown eventing op {$body['op']}");
    }
}

function resolveEventingManager(
    ClusterInterface $cluster,
    array $body
): EventingFunctionManagerInterface|ScopeEventingFunctionManagerInterface
{
    if (isset($body['bucketName'], $body['scopeName'])) {
        return $cluster->bucket($body['bucketName'])->scope($body['scopeName'])->eventingFunctions();
    }
    return $cluster->eventingFunctions();
}

/**
 * @template T
 * @param class-string<T> $class
 * @return T|null
 */
function eventingOptions(string $class, array $o, ?RequestSpan $parentSpan = null)
{
    if (!isset($o['timeoutMillis']) && $parentSpan === null) {
        return null;
    }
    $options = new $class();
    if (isset($o['timeoutMillis'])) {
        $options->timeout((int) $o['timeoutMillis']);
    }
    if ($parentSpan !== null) {
        $options->parentSpan($parentSpan);
    }
    return $options;
}

function eventingKeyspaceFromWire(array $ks): EventingFunctionKeyspace
{
    return new EventingFunctionKeyspace(
        $ks['bucket'],
        $ks['scope'] ?? null,
        $ks['collection'] ?? null
    );
}

function eventingKeyspaceToWire(EventingFunctionKeyspace $ks): array
{
    $out = ['bucket' => $ks->bucket()];
    if ($ks->scope() !== null) {
        $out['scope'] = $ks->scope();
    }
    if ($ks->collection() !== null) {
        $out['collection'] = $ks->collection();
    }
    return $out;
}

function eventingUrlAuthFromWire(array $auth): EventingFunctionUrlAuth
{
    return match ($auth['kind'] ?? 'no_auth') {
        'no_auth' => new EventingFunctionUrlNoAuth(),
        'basic' => new EventingFunctionUrlAuthBasic($auth['username'] ?? '', $auth['password'] ?? ''),
        'digest' => new EventingFunctionUrlAuthDigest($auth['username'] ?? '', $auth['password'] ?? ''),
        'bearer' => new EventingFunctionUrlAuthBearer($auth['key'] ?? ''),
        default => throw new \RuntimeException("unsupported eventing url auth {$auth['kind']}"),
    };
}

function eventingUrlAuthToWire(EventingFunctionUrlAuth $auth): array
{
    if ($auth instanceof EventingFunctionUrlAuthBasic) {
        $out = ['kind' => 'basic', 'username' => $auth->username()];
        if ($auth->password() !== null) {
            $out['password'] = $auth->password();
        }
        return $out;
    }
    if ($auth instanceof EventingFunctionUrlAuthDigest) {
        $out = ['kind' => 'digest', 'username' => $auth->username()];
        if ($auth->password() !== null) {
            $out['password'] = $auth->password();
        }
        return $out;
    }
    if ($auth instanceof EventingFunctionUrlAuthBearer) {
        $out = ['kind' => 'bearer'];
        if ($auth->key() !== null) {
            $out['key'] = $auth->key();
        }
        return $out;
    }
    return ['kind' => 'no_auth'];
}

function eventingSettingsFromWire(array $s): EventingFunctionSettings
{
    $settings = new EventingFunctionSettings();
    if (isset($s['appLogDir'])) {
        $settings->setAppLogDir($s['appLogDir']);
    }
    if (isset($s['appLogMaxFiles'])) {
        $settings->setAppLogMaxFiles((int) $s['appLogMaxFiles']);
    }
    if (isset($s['appLogMaxSize'])) {
        $settings->setAppLogMaxSize((int) $s['appLogMaxSize']);
    }
    if (isset($s['bucketCacheAge'])) {
        $settings->setBucketCacheAge((int) $s['bucketCacheAge']);
    }
    if (isset($s['bucketCacheSize'])) {
        $settings->setBucketCacheSize((int) $s['bucketCacheSize']);
    }
    if (isset($s['checkpointIntervalSecs'])) {
        $settings->setCheckpointInterval((int) $s['checkpointIntervalSecs']);
    }
    if (isset($s['cppWorkerThreadCount'])) {
        $settings->setCppWorkerThreadCount((int) $s['cppWorkerThreadCount']);
    }
    if (isset($s['curlMaxAllowedRespSize'])) {
        $settings->setCurlMaxAllowedRespSize((int) $s['curlMaxAllowedRespSize']);
    }
    if (isset($s['dcpStreamBoundary'])) {
        $settings->setDcpStreamBoundary($s['dcpStreamBoundary']);
    }
    if (isset($s['deploymentStatus'])) {
        $settings->setDeploymentStatus($s['deploymentStatus']);
    }
    if (isset($s['description'])) {
        $settings->setDescription($s['description']);
    }
    if (isset($s['enableAppLogRotation'])) {
        $settings->setEnableAppLogRotation((bool) $s['enableAppLogRotation']);
    }
    if (isset($s['executionTimeoutSecs'])) {
        $settings->setExecutionTimeout((int) $s['executionTimeoutSecs']);
    }
    if (isset($s['handlerFooters'])) {
        $settings->setHandlerFooters($s['handlerFooters']);
    }
    if (isset($s['handlerHeaders'])) {
        $settings->setHandlerHeaders($s['handlerHeaders']);
    }
    if (isset($s['languageCompatibility'])) {
        $settings->setLanguageCompatibility($s['languageCompatibility']);
    }
    if (isset($s['lcbInstCapacity'])) {
        $settings->setLcbInstCapacity((int) $s['lcbInstCapacity']);
    }
    if (isset($s['lcbRetryCount'])) {
        $settings->setLcbRetryCount((int) $s['lcbRetryCount']);
    }
    if (isset($s['lcbTimeoutSecs'])) {
        $settings->setLcbTimeout((int) $s['lcbTimeoutSecs']);
    }
    if (isset($s['logLevel'])) {
        $settings->setLogLevel($s['logLevel']);
    }
    if (isset($s['numTimerPartitions'])) {
        $settings->setNumTimerPartitions((int) $s['numTimerPartitions']);
    }
    if (isset($s['processingStatus'])) {
        $settings->setProcessingStatus($s['processingStatus']);
    }
    if (isset($s['queryConsistency'])) {
        $settings->setQueryConsistency($s['queryConsistency']);
    }
    if (isset($s['queryPrepareAll'])) {
        $settings->setQueryPrepareAll((bool) $s['queryPrepareAll']);
    }
    if (isset($s['sockBatchSize'])) {
        $settings->setSockBatchSize((int) $s['sockBatchSize']);
    }
    if (isset($s['tickDurationMillis'])) {
        $settings->setTickDuration((int) $s['tickDurationMillis']);
    }
    if (isset($s['timerContextSize'])) {
        $settings->setTimerContextSize((int) $s['timerContextSize']);
    }
    if (isset($s['userPrefix'])) {
        $settings->setUserPrefix($s['userPrefix']);
    }
    if (isset($s['workerCount'])) {
        $settings->setWorkerCount((int) $s['workerCount']);
    }
    return $settings;
}

function eventingSettingsToWire(EventingFunctionSettings $s): array
{
    $out = [];
    if ($s->appLogDir() !== null) {
        $out['appLogDir'] = $s->appLogDir();
    }
    if ($s->appLogMaxFiles() !== null) {
        $out['appLogMaxFiles'] = $s->appLogMaxFiles();
    }
    if ($s->appLogMaxSize() !== null) {
        $out['appLogMaxSize'] = $s->appLogMaxSize();
    }
    if ($s->bucketCacheAge() !== null) {
        $out['bucketCacheAge'] = $s->bucketCacheAge();
    }
    if ($s->bucketCacheSize() !== null) {
        $out['bucketCacheSize'] = $s->bucketCacheSize();
    }
    if ($s->checkpointInterval() !== null) {
        $out['checkpointIntervalSecs'] = $s->checkpointInterval();
    }
    if ($s->cppWorkerThreadCount() !== null) {
        $out['cppWorkerThreadCount'] = $s->cppWorkerThreadCount();
    }
    if ($s->curlMaxAllowedRespSize() !== null) {
        $out['curlMaxAllowedRespSize'] = $s->curlMaxAllowedRespSize();
    }
    if ($s->dcpStreamBoundary() !== null) {
        $out['dcpStreamBoundary'] = $s->dcpStreamBoundary();
    }
    if ($s->deploymentStatus() !== null) {
        $out['deploymentStatus'] = $s->deploymentStatus();
    }
    if ($s->description() !== null) {
        $out['description'] = $s->description();
    }
    if ($s->enableAppLogRotation() !== null) {
        $out['enableAppLogRotation'] = $s->enableAppLogRotation();
    }
    if ($s->executionTimeout() !== null) {
        $out['executionTimeoutSecs'] = $s->executionTimeout();
    }
    if ($s->handlerFooters() !== null) {
        $out['handlerFooters'] = $s->handlerFooters();
    }
    if ($s->handlerHeaders() !== null) {
        $out['handlerHeaders'] = $s->handlerHeaders();
    }
    if ($s->languageCompatibility() !== null) {
        $out['languageCompatibility'] = $s->languageCompatibility();
    }
    if ($s->lcbInstCapacity() !== null) {
        $out['lcbInstCapacity'] = $s->lcbInstCapacity();
    }
    if ($s->lcbRetryCount() !== null) {
        $out['lcbRetryCount'] = $s->lcbRetryCount();
    }
    if ($s->lcbTimeout() !== null) {
        $out['lcbTimeoutSecs'] = $s->lcbTimeout();
    }
    if ($s->logLevel() !== null) {
        $out['logLevel'] = $s->logLevel();
    }
    if ($s->numTimerPartitions() !== null) {
        $out['numTimerPartitions'] = $s->numTimerPartitions();
    }
    if ($s->processingStatus() !== null) {
        $out['processingStatus'] = $s->processingStatus();
    }
    if ($s->queryConsistency() !== null) {
        $out['queryConsistency'] = $s->queryConsistency();
    }
    if ($s->queryPrepareAll() !== null) {
        $out['queryPrepareAll'] = $s->queryPrepareAll();
    }
    if ($s->sockBatchSize() !== null) {
        $out['sockBatchSize'] = $s->sockBatchSize();
    }
    if ($s->tickDuration() !== null) {
        $out['tickDurationMillis'] = $s->tickDuration();
    }
    if ($s->timerContextSize() !== null) {
        $out['timerContextSize'] = $s->timerContextSize();
    }
    if ($s->userPrefix() !== null) {
        $out['userPrefix'] = $s->userPrefix();
    }
    if ($s->workerCount() !== null) {
        $out['workerCount'] = $s->workerCount();
    }
    return $out;
}

function eventingFunctionFromWire(array $data): EventingFunction
{
    $settings = isset($data['settings']) ? eventingSettingsFromWire($data['settings']) : null;
    $fn = new EventingFunction(
        $data['name'],
        $data['code'],
        eventingKeyspaceFromWire($data['metadataKeyspace']),
        eventingKeyspaceFromWire($data['sourceKeyspace']),
        $settings
    );

    if (isset($data['enforceSchema'])) {
        $fn->setEnforceSchema((bool) $data['enforceSchema']);
    }
    if (!empty($data['bucketBindings'])) {
        $bindings = [];
        foreach ($data['bucketBindings'] as $b) {
            $bindings[] = new EventingFunctionBucketBinding(
                $b['alias'],
                eventingKeyspaceFromWire($b['name']),
                $b['access']
            );
        }
        $fn->setBucketBindings($bindings);
    }
    if (!empty($data['urlBindings'])) {
        $bindings = [];
        foreach ($data['urlBindings'] as $u) {
            $bindings[] = new EventingFunctionUrlBinding(
                $u['hostname'],
                $u['alias'],
                eventingUrlAuthFromWire($u['auth'] ?? ['kind' => 'no_auth']),
                (bool) ($u['allowCookies'] ?? false),
                (bool) ($u['validateSslCertificate'] ?? true)
            );
        }
        $fn->setUrlBindings($bindings);
    }
    if (!empty($data['constantBindings'])) {
        $bindings = [];
        foreach ($data['constantBindings'] as $c) {
            $bindings[] = new EventingFunctionConstantBinding($c['alias'], $c['literal']);
        }
        $fn->setConstantBindings($bindings);
    }

    return $fn;
}

function eventingFunctionToWire(EventingFunction $fn): array
{
    $out = [
        'name' => $fn->name(),
        'code' => $fn->code(),
        'metadataKeyspace' => eventingKeyspaceToWire($fn->metadataKeyspace()),
        'sourceKeyspace' => eventingKeyspaceToWire($fn->sourceKeyspace()),
        'bucketBindings' => array_map(
            static fn(EventingFunctionBucketBinding $b): array => [
                'alias' => $b->alias(),
                'name' => eventingKeyspaceToWire($b->keyspace()),
                'access' => $b->access(),
            ],
            $fn->bucketBindings()
        ),
        'urlBindings' => array_map(
            static fn(EventingFunctionUrlBinding $u): array => [
                'alias' => $u->alias(),
                'hostname' => $u->hostname(),
                'allowCookies' => $u->allowCookies(),
                'validateSslCertificate' => $u->validateSslCertificate(),
                'auth' => eventingUrlAuthToWire($u->auth()),
            ],
            $fn->urlBindings()
        ),
        'constantBindings' => array_map(
            static fn(EventingFunctionConstantBinding $c): array => [
                'alias' => $c->alias(),
                'literal' => $c->literal(),
            ],
            $fn->constantBindings()
        ),
        'settings' => eventingSettingsToWire($fn->settings()),
    ];

    if ($fn->version() !== null) {
        $out['version'] = $fn->version();
    }
    if ($fn->enforceSchema() !== null) {
        $out['enforceSchema'] = $fn->enforceSchema();
    }
    if ($fn->handlerUuid() !== null) {
        $out['handlerUuid'] = $fn->handlerUuid();
    }
    if ($fn->functionInstanceId() !== null) {
        $out['functionInstanceId'] = $fn->functionInstanceId();
    }

    return $out;
}

function eventingStatusToWire(EventingStatus $status): array
{
    return [
        'numEventingNodes' => $status->numEventingNodes(),
        'functions' => array_map(
            static fn(EventingFunctionState $st): array => [
                'name' => $st->name(),
                'status' => $st->status(),
                'numBootstrappingNodes' => $st->numBootstrappingNodes(),
                'numDeployedNodes' => $st->numDeployedNodes(),
                'deploymentStatus' => $st->deploymentStatus(),
                'processingStatus' => $st->processingStatus(),
            ],
            $status->functions()
        ),
    ];
}
