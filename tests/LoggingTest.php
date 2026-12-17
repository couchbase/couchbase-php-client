<?php

/**
 * Copyright 2026-Present Couchbase, Inc.
 *
 * Licensed under the Apache License, Version 2.0 (the 'License');
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an 'AS IS' BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

declare(strict_types=1);

use Couchbase\Cluster;

include_once __DIR__ . "/Helpers/CouchbaseTestCase.php";

class LoggingTest extends Helpers\CouchbaseTestCase
{
    private const PHP_WARNING = "couchbase-php-client: SDK logging is not enabled.";
    private const CXX_WARNING = "couchbase-cxx-client: SDK logging is not enabled.";

    private function uniqueConnectionString(): string
    {
        $connstr = self::env()->connectionString();
        return $connstr . (strpos($connstr, "?") === false ? "?" : "&") . $this->uniqueId() . "=" . $this->uniqueId();
    }

    /**
     * Runs a PHP CLI process with isolated Couchbase logging INI and environment settings and
     * returns [stdout, stderr].
     *
     * @param array<string, string> $ini
     * @param array<string, string> $env
     * @return array{0: string, 1: string}
     */
    private function runCli(string $body, array $ini = [], array $env = [], bool $applyDefaults = true): array
    {
        $args = json_decode((string)getenv("TEST_PHP_ARGS"), true);
        if (!is_array($args)) {
            $cmdline = @file_get_contents("/proc/self/cmdline");
            $args = $cmdline === false ? null : array_slice(explode("\0", rtrim($cmdline, "\0")), 1);
        }
        if ($args === null) {
            $this->markTestSkipped("Requires TEST_PHP_ARGS or /proc/self/cmdline");
        }

        /* Skip host php.ini and scanned INI files so inherited couchbase.log_level cannot leak in. */
        $defines = ["-n"];
        $extensionDir = ini_get("extension_dir");
        if (is_string($extensionDir) && $extensionDir !== "") {
            $defines[] = "-d";
            $defines[] = "extension_dir=$extensionDir";
        }
        $hasCouchbaseExtension = false;
        for ($i = 0; $i < count($args); $i++) {
            $setting = null;
            if ($args[$i] === "-d" && $i + 1 < count($args)) {
                $setting = $args[++$i];
            } elseif (strncmp($args[$i], "-d", 2) === 0 && strlen($args[$i]) > 2) {
                $setting = substr($args[$i], 2);
            }
            if ($setting === null) {
                continue;
            }
            if (preg_match('/^couchbase\.log_/', $setting)) {
                continue;
            }
            if (preg_match('/^extension=.*couchbase/i', $setting)) {
                $hasCouchbaseExtension = true;
            }
            $defines[] = "-d";
            $defines[] = $setting;
        }
        if (!$hasCouchbaseExtension) {
            $defines[] = "-d";
            $defines[] = "extension=couchbase";
        }
        $defaults = $applyDefaults ? [
            "error_log" => "",
            "couchbase.log_path" => "",
            "couchbase.log_stderr" => "0",
            "couchbase.log_php_log_err" => "0",
        ] : [];
        foreach (array_merge($defaults, $ini) as $name => $value) {
            $defines[] = "-d";
            $defines[] = "$name=$value";
        }

        $childEnv = array_filter(
            getenv(),
            fn($key) => strcasecmp((string)$key, "COUCHBASE_LOG_LEVEL") !== 0,
            ARRAY_FILTER_USE_KEY
        );
        $childEnv = array_merge($childEnv, $env);

        $script = tempnam(sys_get_temp_dir(), "couchbase-log-test");
        $stdoutFile = tempnam(sys_get_temp_dir(), "couchbase-log-stdout");
        $stderrFile = tempnam(sys_get_temp_dir(), "couchbase-log-stderr");
        file_put_contents(
            $script,
            sprintf(
                <<<'PHP'
                <?php
                if (!extension_loaded("couchbase")) {
                    echo "no-couchbase\n";
                    return;
                }
                require_once %s;
                $options = (new Couchbase\ClusterOptions())->authenticator(new Couchbase\PasswordAuthenticator(%s, %s));

                PHP,
                var_export(dirname((new ReflectionClass(Cluster::class))->getFileName()) . "/autoload.php", true),
                var_export(self::env()->username(), true),
                var_export(self::env()->password(), true)
            ) . $body . "\necho \"done\\n\";\n"
        );

        try {
            $command = array_merge([PHP_BINARY], $defines, [$script]);
            $worker = proc_open(
                $command,
                [1 => ["file", $stdoutFile, "w"], 2 => ["file", $stderrFile, "w"]],
                $pipes,
                null,
                $childEnv
            );
            $deadline = microtime(true) + 120;
            while (($info = proc_get_status($worker))["running"] && microtime(true) < $deadline) {
                usleep(100_000);
            }
            if ($info["running"]) {
                proc_terminate($worker, 9);
            }
            proc_close($worker);
            $stdout = (string)file_get_contents($stdoutFile);
            $stderr = (string)file_get_contents($stderrFile);
            $this->assertFalse($info["running"], "the worker did not exit within 120 seconds:\n$stdout\n$stderr");
            $status = $info["exitcode"];
        } finally {
            unlink($script);
            unlink($stdoutFile);
            unlink($stderrFile);
        }

        if (strpos($stdout, "no-couchbase") !== false) {
            $this->markTestSkipped("the worker does not load the couchbase extension with this configuration");
        }
        $this->assertSame(0, $status, "stdout:\n$stdout\nstderr:\n$stderr");
        $this->assertStringContainsString("done", $stdout);
        return [$stdout, $stderr];
    }

    public function testDefaultLoggingIniSettings()
    {
        $this->skipIfProtostellar();

        $body = sprintf(
            <<<'PHP'
            $all = ini_get_all("couchbase");
            echo json_encode([
                "log_level_global" => $all["couchbase.log_level"]["global_value"],
                "log_level_local" => $all["couchbase.log_level"]["local_value"],
                "log_level" => ini_get("couchbase.log_level"),
                "log_php_log_err" => ini_get("couchbase.log_php_log_err"),
                "log_stderr" => ini_get("couchbase.log_stderr"),
                "log_path" => ini_get("couchbase.log_path"),
            ]), "\n";
            $cluster = new Couchbase\Cluster(%s, $options);
            PHP,
            var_export($this->uniqueConnectionString(), true)
        );

        [$stdout, $stderr] = $this->runCli($body, [], [], false);
        $lines = explode("\n", trim($stdout));
        $defaults = json_decode($lines[0], true);
        $this->assertSame(
            [
                "log_level_global" => null,
                "log_level_local" => null,
                "log_level" => "",
                "log_php_log_err" => "1",
                "log_stderr" => "0",
                "log_path" => "",
            ],
            $defaults
        );
        $this->assertSame(1, substr_count($stderr, self::PHP_WARNING), $stderr);
        $this->assertStringNotContainsString(self::CXX_WARNING, $stderr);
    }

    public function testConnectWithoutLoggingWarnsOnceWithPhpAdvice()
    {
        $this->skipIfProtostellar();

        $body = sprintf(
            <<<'PHP'
            $first = new Couchbase\Cluster(%s, $options);
            $second = new Couchbase\Cluster(%s, $options);
            PHP,
            var_export($this->uniqueConnectionString(), true),
            var_export($this->uniqueConnectionString(), true)
        );

        [, $stderr] = $this->runCli($body);
        $this->assertSame(1, substr_count($stderr, self::PHP_WARNING), $stderr);
        $this->assertStringContainsString("couchbase.log_level", $stderr);
        $this->assertStringContainsString("COUCHBASE_LOG_LEVEL", $stderr);
        $this->assertStringContainsString(
            "https://docs.couchbase.com/php-sdk/current/howtos/collecting-information-and-logging.html",
            $stderr
        );
        $this->assertStringNotContainsString(self::CXX_WARNING, $stderr);
    }

    public function testConnectWithoutLoggingWritesWarningToPhpErrorLog()
    {
        $this->skipIfProtostellar();

        $errorLog = tempnam(sys_get_temp_dir(), "couchbase-warning-error-log");
        $body = sprintf(
            <<<'PHP'
            $first = new Couchbase\Cluster(%s, $options);
            $second = new Couchbase\Cluster(%s, $options);
            PHP,
            var_export($this->uniqueConnectionString(), true),
            var_export($this->uniqueConnectionString(), true)
        );

        try {
            [, $stderr] = $this->runCli($body, ["error_log" => $errorLog, "log_errors" => "0"]);
            $logContents = (string)file_get_contents($errorLog);
            $this->assertSame(1, substr_count($logContents, self::PHP_WARNING), $logContents);
            $this->assertStringContainsString("couchbase.log_level", $logContents);
            $this->assertStringContainsString("COUCHBASE_LOG_LEVEL", $logContents);
            $this->assertStringNotContainsString(self::PHP_WARNING, $stderr);
            $this->assertStringNotContainsString(self::CXX_WARNING, $stderr);
        } finally {
            unlink($errorLog);
        }
    }

    public function testConnectWithIniLogLevelDoesNotWarn()
    {
        $this->skipIfProtostellar();

        $body = sprintf(
            '$cluster = new Couchbase\Cluster(%s, $options);',
            var_export($this->uniqueConnectionString(), true)
        );

        [, $stderr] = $this->runCli($body, ["couchbase.log_level" => "info"]);
        $this->assertStringNotContainsString(self::PHP_WARNING, $stderr);
        $this->assertStringNotContainsString(self::CXX_WARNING, $stderr);
    }

    public function testConnectWithEnvLogLevelDoesNotWarn()
    {
        $this->skipIfProtostellar();

        $body = sprintf(
            '$cluster = new Couchbase\Cluster(%s, $options);',
            var_export($this->uniqueConnectionString(), true)
        );

        [, $stderr] = $this->runCli($body, ["couchbase.log_stderr" => "1"], ["COUCHBASE_LOG_LEVEL" => "debug"]);
        $this->assertStringContainsString("[debu]", $stderr);
        $this->assertStringNotContainsString(self::PHP_WARNING, $stderr);
        $this->assertStringNotContainsString(self::CXX_WARNING, $stderr);

        [, $stderrFatal] = $this->runCli($body, [], ["COUCHBASE_LOG_LEVEL" => "FATAL"]);
        $this->assertStringNotContainsString(self::PHP_WARNING, $stderrFatal);
        $this->assertStringNotContainsString(self::CXX_WARNING, $stderrFatal);
    }

    public function testConnectWithUnrecognizedLogLevelStillWarns()
    {
        $this->skipIfProtostellar();

        $body = sprintf(
            '$cluster = new Couchbase\Cluster(%s, $options);',
            var_export($this->uniqueConnectionString(), true)
        );

        [, $stderrIni] = $this->runCli($body, ["couchbase.log_level" => "invalid"]);
        $this->assertSame(1, substr_count($stderrIni, self::PHP_WARNING), $stderrIni);
        $this->assertStringNotContainsString(self::CXX_WARNING, $stderrIni);

        [, $stderrEnv] = $this->runCli($body, [], ["COUCHBASE_LOG_LEVEL" => "invalid"]);
        $this->assertSame(1, substr_count($stderrEnv, self::PHP_WARNING), $stderrEnv);
        $this->assertStringNotContainsString(self::CXX_WARNING, $stderrEnv);
    }

    public function testConnectWithExplicitOffSilencesWarning()
    {
        $this->skipIfProtostellar();

        $body = sprintf(
            '$cluster = new Couchbase\Cluster(%s, $options);',
            var_export($this->uniqueConnectionString(), true)
        );

        [, $stderrIni] = $this->runCli($body, ["couchbase.log_level" => "off"]);
        $this->assertStringNotContainsString(self::PHP_WARNING, $stderrIni);
        $this->assertStringNotContainsString(self::CXX_WARNING, $stderrIni);

        [, $stderrIniQuoted] = $this->runCli($body, ["couchbase.log_level" => '"off"']);
        $this->assertStringNotContainsString(self::PHP_WARNING, $stderrIniQuoted);
        $this->assertStringNotContainsString(self::CXX_WARNING, $stderrIniQuoted);

        [, $stderrEnv] = $this->runCli($body, [], ["COUCHBASE_LOG_LEVEL" => "OFF"]);
        $this->assertStringNotContainsString(self::PHP_WARNING, $stderrEnv);
        $this->assertStringNotContainsString(self::CXX_WARNING, $stderrEnv);

        /* Enable stderr sink so a failed INI override emits [debu] lines and fails this check. */
        [, $stderrOverride] = $this->runCli(
            $body,
            ["couchbase.log_level" => "off", "couchbase.log_stderr" => "1"],
            ["COUCHBASE_LOG_LEVEL" => "debug"]
        );
        $this->assertStringNotContainsString(self::PHP_WARNING, $stderrOverride);
        $this->assertStringNotContainsString(self::CXX_WARNING, $stderrOverride);
        $this->assertStringNotContainsString("[debu]", $stderrOverride);

        [, $stderrBlankOverride] = $this->runCli(
            $body,
            ["couchbase.log_level" => "", "couchbase.log_stderr" => "1"],
            ["COUCHBASE_LOG_LEVEL" => "debug"]
        );
        $this->assertStringNotContainsString(self::PHP_WARNING, $stderrBlankOverride);
        $this->assertStringNotContainsString(self::CXX_WARNING, $stderrBlankOverride);
        $this->assertStringNotContainsString("[debu]", $stderrBlankOverride);
    }

    public function testUnopenableLogPathFallsBackWithoutCrashing()
    {
        $this->skipIfProtostellar();

        /* A regular file in place of a parent directory fails on every OS and for every user. */
        $blocker = tempnam(sys_get_temp_dir(), "couchbase-log-blocker");
        $body = sprintf(
            '$cluster = new Couchbase\Cluster(%s, $options);',
            var_export($this->uniqueConnectionString(), true)
        );

        try {
            [, $stderr] = $this->runCli(
                $body,
                [
                    "couchbase.log_level" => "warning",
                    "couchbase.log_stderr" => "1",
                    "couchbase.log_php_log_err" => "0",
                    "couchbase.log_path" => $blocker . DIRECTORY_SEPARATOR . "sdk.log",
                ]
            );
            $this->assertStringContainsString("logging without couchbase.log_path:", $stderr);
            $this->assertStringContainsString($blocker, $stderr);
            $this->assertStringNotContainsString(self::PHP_WARNING, $stderr);
            $this->assertStringNotContainsString(self::CXX_WARNING, $stderr);
        } finally {
            unlink($blocker);
        }
    }
}
