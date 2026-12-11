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

use Couchbase\Exception\CouchbaseException;
use Couchbase\Exception\EventingFunctionCompilationFailureException;
use Couchbase\Exception\EventingFunctionDeployedException;
use Couchbase\Exception\EventingFunctionIdenticalKeyspaceException;
use Couchbase\Exception\EventingFunctionNotBootstrappedException;
use Couchbase\Exception\EventingFunctionNotDeployedException;
use Couchbase\Exception\EventingFunctionNotFoundException;
use Couchbase\Exception\EventingFunctionPausedException;
use Couchbase\Management\DeployFunctionOptions;
use Couchbase\Management\DropFunctionOptions;
use Couchbase\Management\EventingFunction;
use Couchbase\Management\EventingFunctionBucketAccess;
use Couchbase\Management\EventingFunctionBucketBinding;
use Couchbase\Management\EventingFunctionConstantBinding;
use Couchbase\Management\EventingFunctionDcpBoundary;
use Couchbase\Management\EventingFunctionDeploymentStatus;
use Couchbase\Management\EventingFunctionKeyspace;
use Couchbase\Management\EventingFunctionLanguageCompatibility;
use Couchbase\Management\EventingFunctionLogLevel;
use Couchbase\Management\EventingFunctionManager;
use Couchbase\Management\EventingFunctionManagerInterface;
use Couchbase\Management\EventingFunctionProcessingStatus;
use Couchbase\Management\EventingFunctionSettings;
use Couchbase\Management\EventingFunctionState;
use Couchbase\Management\EventingFunctionStatus;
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
use Couchbase\Management\ScopeEventingFunctionManager;
use Couchbase\Management\ScopeEventingFunctionManagerInterface;
use Couchbase\Management\UndeployFunctionOptions;
use Couchbase\Management\UpsertFunctionOptions;
use Couchbase\QueryScanConsistency;

include_once __DIR__ . "/Helpers/CouchbaseTestCase.php";

class EventingFunctionUnitTest extends Helpers\CouchbaseTestCase
{
    public function testEventingFunctionExportImportRoundTrip()
    {
        $settings = EventingFunctionSettings::build()
            ->setCppWorkerThreadCount(2)
            ->setDcpStreamBoundary(EventingFunctionDcpBoundary::FROM_NOW)
            ->setDescription("Test function")
            ->setDeploymentStatus(EventingFunctionDeploymentStatus::UNDEPLOYED)
            ->setProcessingStatus(EventingFunctionProcessingStatus::PAUSED)
            ->setLogLevel(EventingFunctionLogLevel::DEBUG)
            ->setLanguageCompatibility(EventingFunctionLanguageCompatibility::VERSION_7_2_0)
            ->setExecutionTimeout(60)
            ->setLcbInstCapacity(5)
            ->setLcbRetryCount(3)
            ->setLcbTimeout(10)
            ->setQueryConsistency(QueryScanConsistency::REQUEST_PLUS)
            ->setNumTimerPartitions(64)
            ->setSockBatchSize(100)
            ->setTickDuration(60_000)
            ->setTimerContextSize(1024)
            ->setUserPrefix("evt")
            ->setBucketCacheSize(64 * 1024 * 1024)
            ->setBucketCacheAge(1000)
            ->setCurlMaxAllowedRespSize(100)
            ->setQueryPrepareAll(true)
            ->setWorkerCount(3)
            ->setHandlerHeaders(["// header"])
            ->setHandlerFooters(["// footer"])
            ->setEnableAppLogRotation(true)
            ->setAppLogDir("/tmp/eventing")
            ->setAppLogMaxSize(41943040)
            ->setAppLogMaxFiles(10)
            ->setCheckpointInterval(60);

        $function = EventingFunction::build(
            "my_func",
            "function OnUpdate(doc, meta) {}",
            EventingFunctionKeyspace::build("meta_bucket", "meta_scope", "meta_coll"),
            EventingFunctionKeyspace::build("src_bucket", "src_scope", "src_coll"),
            $settings
        )
            ->setEnforceSchema(false)
            ->addBucketBinding(
                EventingFunctionBucketBinding::build(
                    "dst",
                    EventingFunctionKeyspace::build("dst_bucket", "_default", "_default"),
                    EventingFunctionBucketAccess::READ_ONLY
                )
            )
            ->addUrlBinding(
                EventingFunctionUrlBinding::build(
                    "https://example.com",
                    "api_no_auth",
                    EventingFunctionUrlNoAuth::build(),
                    true,
                    false
                )
            )
            ->addUrlBinding(
                EventingFunctionUrlBinding::build(
                    "https://basic.example.com",
                    "api_basic",
                    EventingFunctionUrlAuthBasic::build("user", "secret")
                )
            )
            ->addUrlBinding(
                EventingFunctionUrlBinding::build(
                    "https://digest.example.com",
                    "api_digest",
                    EventingFunctionUrlAuthDigest::build("digest_user", "digest_pass")
                )
            )
            ->addUrlBinding(
                EventingFunctionUrlBinding::build(
                    "https://bearer.example.com",
                    "api_bearer",
                    EventingFunctionUrlAuthBearer::build("token-123")
                )
            )
            ->addConstantBinding(EventingFunctionConstantBinding::build("PI", "3.14"));

        $exported = EventingFunction::export($function);
        $exported['version'] = 'evt-7.2.0-1234-ee';
        $exported['handlerUuid'] = 987654321;
        $exported['functionInstanceId'] = 'abc123';

        $imported = EventingFunction::import($exported);

        $this->assertEquals("my_func", $imported->name());
        $this->assertEquals("function OnUpdate(doc, meta) {}", $imported->code());
        $this->assertEquals("evt-7.2.0-1234-ee", $imported->version());
        $this->assertFalse($imported->enforceSchema());
        $this->assertEquals(987654321, $imported->handlerUuid());
        $this->assertEquals("abc123", $imported->functionInstanceId());

        $this->assertEquals("meta_bucket", $imported->metadataKeyspace()->bucket());
        $this->assertEquals("meta_scope", $imported->metadataKeyspace()->scope());
        $this->assertEquals("meta_coll", $imported->metadataKeyspace()->collection());
        $this->assertEquals("src_bucket", $imported->sourceKeyspace()->bucket());
        $this->assertEquals("src_scope", $imported->sourceKeyspace()->scope());
        $this->assertEquals("src_coll", $imported->sourceKeyspace()->collection());

        $this->assertCount(1, $imported->bucketBindings());
        $this->assertEquals("dst", $imported->bucketBindings()[0]->alias());
        $this->assertEquals("dst_bucket", $imported->bucketBindings()[0]->keyspace()->bucket());
        $this->assertEquals(EventingFunctionBucketAccess::READ_ONLY, $imported->bucketBindings()[0]->access());

        $this->assertCount(4, $imported->urlBindings());
        $this->assertInstanceOf(EventingFunctionUrlNoAuth::class, $imported->urlBindings()[0]->auth());
        $this->assertTrue($imported->urlBindings()[0]->allowCookies());
        $this->assertFalse($imported->urlBindings()[0]->validateSslCertificate());

        $basicAuth = $imported->urlBindings()[1]->auth();
        $this->assertInstanceOf(EventingFunctionUrlAuthBasic::class, $basicAuth);
        $this->assertEquals("user", $basicAuth->username());
        $this->assertEquals("secret", $basicAuth->password());

        $digestAuth = $imported->urlBindings()[2]->auth();
        $this->assertInstanceOf(EventingFunctionUrlAuthDigest::class, $digestAuth);
        $this->assertEquals("digest_user", $digestAuth->username());
        $this->assertEquals("digest_pass", $digestAuth->password());

        $bearerAuth = $imported->urlBindings()[3]->auth();
        $this->assertInstanceOf(EventingFunctionUrlAuthBearer::class, $bearerAuth);
        $this->assertEquals("token-123", $bearerAuth->key());

        $this->assertCount(1, $imported->constantBindings());
        $this->assertEquals("PI", $imported->constantBindings()[0]->alias());
        $this->assertEquals("3.14", $imported->constantBindings()[0]->literal());

        $importedSettings = $imported->settings();
        $this->assertEquals(2, $importedSettings->cppWorkerThreadCount());
        $this->assertEquals(EventingFunctionDcpBoundary::FROM_NOW, $importedSettings->dcpStreamBoundary());
        $this->assertEquals("Test function", $importedSettings->description());
        $this->assertEquals(EventingFunctionDeploymentStatus::UNDEPLOYED, $importedSettings->deploymentStatus());
        $this->assertEquals(EventingFunctionProcessingStatus::PAUSED, $importedSettings->processingStatus());
        $this->assertEquals(EventingFunctionLogLevel::DEBUG, $importedSettings->logLevel());
        $this->assertEquals(EventingFunctionLanguageCompatibility::VERSION_7_2_0, $importedSettings->languageCompatibility());
        $this->assertEquals(60, $importedSettings->executionTimeout());
        $this->assertEquals(5, $importedSettings->lcbInstCapacity());
        $this->assertEquals(3, $importedSettings->lcbRetryCount());
        $this->assertEquals(10, $importedSettings->lcbTimeout());
        $this->assertEquals(QueryScanConsistency::REQUEST_PLUS, $importedSettings->queryConsistency());
        $this->assertEquals(64, $importedSettings->numTimerPartitions());
        $this->assertEquals(100, $importedSettings->sockBatchSize());
        $this->assertEquals(60_000, $importedSettings->tickDuration());
        $this->assertEquals(1024, $importedSettings->timerContextSize());
        $this->assertEquals("evt", $importedSettings->userPrefix());
        $this->assertEquals(64 * 1024 * 1024, $importedSettings->bucketCacheSize());
        $this->assertEquals(1000, $importedSettings->bucketCacheAge());
        $this->assertEquals(100, $importedSettings->curlMaxAllowedRespSize());
        $this->assertTrue($importedSettings->queryPrepareAll());
        $this->assertEquals(3, $importedSettings->workerCount());
        $this->assertEquals(["// header"], $importedSettings->handlerHeaders());
        $this->assertEquals(["// footer"], $importedSettings->handlerFooters());
        $this->assertTrue($importedSettings->enableAppLogRotation());
        $this->assertEquals("/tmp/eventing", $importedSettings->appLogDir());
        $this->assertEquals(41943040, $importedSettings->appLogMaxSize());
        $this->assertEquals(10, $importedSettings->appLogMaxFiles());
        $this->assertEquals(60, $importedSettings->checkpointInterval());
    }

    public function testMaskedSecretsInUrlBindingsAreIgnoredOnImport()
    {
        $basic = EventingFunctionUrlBinding::import(
            [
                'hostname' => 'https://basic.example.com',
                'alias' => 'basic',
                'allowCookies' => false,
                'validateSslCertificate' => true,
                'auth' => [
                    'authType' => 'basic',
                    'username' => 'alice',
                    'password' => '*****',
                ],
            ]
        );
        $this->assertInstanceOf(EventingFunctionUrlAuthBasic::class, $basic->auth());
        $this->assertEquals('alice', $basic->auth()->username());
        $this->assertNull($basic->auth()->password());

        $digest = EventingFunctionUrlBinding::import(
            [
                'hostname' => 'https://digest.example.com',
                'alias' => 'digest',
                'allowCookies' => false,
                'validateSslCertificate' => true,
                'auth' => [
                    'authType' => 'digest',
                    'username' => 'bob',
                    'password' => '*****',
                ],
            ]
        );
        $this->assertInstanceOf(EventingFunctionUrlAuthDigest::class, $digest->auth());
        $this->assertEquals('bob', $digest->auth()->username());
        $this->assertNull($digest->auth()->password());

        $bearer = EventingFunctionUrlBinding::import(
            [
                'hostname' => 'https://bearer.example.com',
                'alias' => 'bearer',
                'allowCookies' => false,
                'validateSslCertificate' => true,
                'auth' => [
                    'authType' => 'bearer',
                    'bearerKey' => '*****',
                ],
            ]
        );
        $this->assertInstanceOf(EventingFunctionUrlAuthBearer::class, $bearer->auth());
        $this->assertNull($bearer->auth()->key());
    }

    public function testEventingFunctionStatusIncludesResumingAndMapsUnrecognizedToUnknown()
    {
        $status = EventingStatus::import(
            [
                'numEventingNodes' => 2,
                'functions' => [
                    [
                        'name' => 'fn_undeployed',
                        'status' => 'undeployed',
                        'numBootstrappingNodes' => 0,
                        'numDeployedNodes' => 0,
                        'deploymentStatus' => EventingFunctionDeploymentStatus::UNDEPLOYED,
                        'processingStatus' => EventingFunctionProcessingStatus::PAUSED,
                    ],
                    [
                        'name' => 'fn_deploying',
                        'status' => 'deploying',
                        'numBootstrappingNodes' => 1,
                        'numDeployedNodes' => 0,
                        'deploymentStatus' => EventingFunctionDeploymentStatus::DEPLOYED,
                        'processingStatus' => EventingFunctionProcessingStatus::RUNNING,
                    ],
                    [
                        'name' => 'fn_deployed',
                        'status' => 'deployed',
                        'numBootstrappingNodes' => 0,
                        'numDeployedNodes' => 2,
                        'deploymentStatus' => EventingFunctionDeploymentStatus::DEPLOYED,
                        'processingStatus' => EventingFunctionProcessingStatus::RUNNING,
                    ],
                    [
                        'name' => 'fn_undeploying',
                        'status' => 'undeploying',
                        'numBootstrappingNodes' => 0,
                        'numDeployedNodes' => 1,
                        'deploymentStatus' => EventingFunctionDeploymentStatus::UNDEPLOYED,
                        'processingStatus' => EventingFunctionProcessingStatus::PAUSED,
                    ],
                    [
                        'name' => 'fn_paused',
                        'status' => 'paused',
                        'numBootstrappingNodes' => 0,
                        'numDeployedNodes' => 2,
                        'deploymentStatus' => EventingFunctionDeploymentStatus::DEPLOYED,
                        'processingStatus' => EventingFunctionProcessingStatus::PAUSED,
                    ],
                    [
                        'name' => 'fn_pausing',
                        'status' => 'pausing',
                        'numBootstrappingNodes' => 0,
                        'numDeployedNodes' => 2,
                        'deploymentStatus' => EventingFunctionDeploymentStatus::DEPLOYED,
                        'processingStatus' => EventingFunctionProcessingStatus::PAUSED,
                    ],
                    [
                        'name' => 'fn_resuming',
                        'status' => 'resuming',
                        'numBootstrappingNodes' => 1,
                        'numDeployedNodes' => 1,
                        'deploymentStatus' => EventingFunctionDeploymentStatus::DEPLOYED,
                        'processingStatus' => EventingFunctionProcessingStatus::RUNNING,
                    ],
                    [
                        'name' => 'fn_future_state',
                        'status' => 'some_future_server_status',
                        'numBootstrappingNodes' => 0,
                        'numDeployedNodes' => 0,
                        'deploymentStatus' => EventingFunctionDeploymentStatus::UNDEPLOYED,
                        'processingStatus' => EventingFunctionProcessingStatus::PAUSED,
                    ],
                    [
                        'name' => 'fn_unknown_explicit',
                        'status' => 'unknown',
                        'numBootstrappingNodes' => 0,
                        'numDeployedNodes' => 0,
                        'deploymentStatus' => EventingFunctionDeploymentStatus::UNDEPLOYED,
                        'processingStatus' => EventingFunctionProcessingStatus::PAUSED,
                    ],
                ],
            ]
        );

        $this->assertEquals(2, $status->numEventingNodes());
        $functions = $status->functions();
        $this->assertCount(9, $functions);

        $this->assertEquals(EventingFunctionStatus::UNDEPLOYED, $functions[0]->status());
        $this->assertEquals(EventingFunctionStatus::DEPLOYING, $functions[1]->status());
        $this->assertEquals(EventingFunctionStatus::DEPLOYED, $functions[2]->status());
        $this->assertEquals(EventingFunctionStatus::UNDEPLOYING, $functions[3]->status());
        $this->assertEquals(EventingFunctionStatus::PAUSED, $functions[4]->status());
        $this->assertEquals(EventingFunctionStatus::PAUSING, $functions[5]->status());
        $this->assertEquals(EventingFunctionStatus::RESUMING, $functions[6]->status());
        $this->assertEquals(1, $functions[6]->numBootstrappingNodes());
        $this->assertEquals(1, $functions[6]->numDeployedNodes());
        $this->assertEquals(EventingFunctionStatus::UNKNOWN, $functions[7]->status());
        $this->assertEquals(EventingFunctionStatus::UNKNOWN, $functions[8]->status());
    }

    public function testFunctionAndStateDoNotExposeFunctionScope()
    {
        $fnReflection = new ReflectionClass(EventingFunction::class);
        $this->assertFalse($fnReflection->hasProperty('functionScope'));
        $this->assertFalse($fnReflection->hasProperty('function_scope'));
        $this->assertFalse($fnReflection->hasMethod('functionScope'));

        $stateReflection = new ReflectionClass(EventingFunctionState::class);
        $this->assertFalse($stateReflection->hasProperty('functionScope'));
        $this->assertFalse($stateReflection->hasProperty('function_scope'));
        $this->assertFalse($stateReflection->hasMethod('functionScope'));
    }

    public function testClusterAndScopeManagersHaveNoInheritanceRelationship()
    {
        $this->assertFalse(is_subclass_of(ScopeEventingFunctionManager::class, EventingFunctionManager::class));
        $this->assertFalse(is_subclass_of(EventingFunctionManager::class, ScopeEventingFunctionManager::class));
        $this->assertFalse(is_subclass_of(ScopeEventingFunctionManager::class, EventingFunctionManagerInterface::class));
        $this->assertFalse(is_subclass_of(EventingFunctionManager::class, ScopeEventingFunctionManagerInterface::class));
        $this->assertFalse(is_subclass_of(ScopeEventingFunctionManagerInterface::class, EventingFunctionManagerInterface::class));
        $this->assertFalse(is_subclass_of(EventingFunctionManagerInterface::class, ScopeEventingFunctionManagerInterface::class));
    }

    public function testEventingExceptionsAreRegisteredAndExtendCouchbaseException()
    {
        $exceptionClasses = [
            EventingFunctionNotFoundException::class,
            EventingFunctionNotDeployedException::class,
            EventingFunctionCompilationFailureException::class,
            EventingFunctionIdenticalKeyspaceException::class,
            EventingFunctionNotBootstrappedException::class,
            EventingFunctionDeployedException::class,
            EventingFunctionPausedException::class,
        ];

        foreach ($exceptionClasses as $class) {
            $this->assertTrue(class_exists($class), "Expected exception class $class to exist");
            $this->assertTrue(
                is_subclass_of($class, CouchbaseException::class),
                "Expected $class to extend CouchbaseException"
            );
        }
    }

    public function testEventingExtensionFunctionsAreRegistered()
    {
        $functions = [
            'Couchbase\\Extension\\eventingUpsertFunction',
            'Couchbase\\Extension\\eventingDropFunction',
            'Couchbase\\Extension\\eventingDeployFunction',
            'Couchbase\\Extension\\eventingUndeployFunction',
            'Couchbase\\Extension\\eventingPauseFunction',
            'Couchbase\\Extension\\eventingResumeFunction',
            'Couchbase\\Extension\\eventingGetFunction',
            'Couchbase\\Extension\\eventingGetAllFunctions',
            'Couchbase\\Extension\\eventingGetStatus',
        ];

        foreach ($functions as $fn) {
            $this->assertTrue(function_exists($fn), "Expected extension function $fn to exist");
        }
    }

    public function testEventingOptionsExportTimeout()
    {
        $optionClasses = [
            UpsertFunctionOptions::class,
            DropFunctionOptions::class,
            DeployFunctionOptions::class,
            UndeployFunctionOptions::class,
            PauseFunctionOptions::class,
            ResumeFunctionOptions::class,
            GetFunctionOptions::class,
            GetAllFunctionsOptions::class,
            FunctionsStatusOptions::class,
        ];

        foreach ($optionClasses as $class) {
            $this->assertEquals([], $class::export(null));
            $opts = $class::build()->timeout(12_345);
            $this->assertEquals(['timeoutMilliseconds' => 12_345], $class::export($opts));
        }
    }
}
