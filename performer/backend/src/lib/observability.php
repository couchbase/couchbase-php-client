<?php

declare(strict_types=1);

use Couchbase\Meter;
use Couchbase\Observability\StatusCode;
use Couchbase\RequestSpan;
use Couchbase\RequestTracer;
use Couchbase\ValueRecorder;

/**
 * In-memory RequestSpan recorded per HTTP request and exported by the Go proxy over OTLP.
 */
class PerformerSpan implements RequestSpan
{
    private int $id;
    private ?int $parentId;
    private string $name;
    private int $startTimestampNanos;
    private ?int $endTimestampNanos = null;
    private array $tags = [];
    private string $status = 'unset';
    private array $exceptions = [];

    public function __construct(int $id, ?int $parentId, string $name, ?int $startTimestampNanoseconds = null)
    {
        $this->id = $id;
        $this->parentId = $parentId;
        $this->name = $name;
        $this->startTimestampNanos = $startTimestampNanoseconds ?? (int) (microtime(true) * 1_000_000_000);
    }

    public static function externalRoot(): self
    {
        return new self(-1, null, '__external_parent__');
    }

    public function id(): int
    {
        return $this->id;
    }

    public function addTag(string $key, int|string|bool $value): void
    {
        $this->tags[$key] = $value;
    }

    public function setStatus(StatusCode $statusCode): void
    {
        $this->status = match ($statusCode) {
            StatusCode::OK => 'ok',
            StatusCode::ERROR => 'error',
            default => 'unset',
        };
    }

    public function recordException(\Throwable $exception): void
    {
        $this->exceptions[] = [
            'type' => get_class($exception),
            'message' => $exception->getMessage(),
            'stacktrace' => $exception->getTraceAsString(),
            'timestampNanos' => (int) (microtime(true) * 1_000_000_000),
        ];
    }

    public function end(?int $endTimestampNanoseconds = null): void
    {
        $this->endTimestampNanos = $endTimestampNanoseconds ?? (int) (microtime(true) * 1_000_000_000);
    }

    public function export(): array
    {
        $out = [
            'id' => $this->id,
            'name' => $this->name,
            'startTimestampNanos' => $this->startTimestampNanos,
            'status' => $this->status,
        ];
        if ($this->parentId !== null) {
            $out['parentId'] = $this->parentId;
        }
        if ($this->endTimestampNanos !== null) {
            $out['endTimestampNanos'] = $this->endTimestampNanos;
        }
        if (count($this->tags) > 0) {
            $out['tags'] = $this->tags;
        }
        if (count($this->exceptions) > 0) {
            $out['exceptions'] = $this->exceptions;
        }
        return $out;
    }
}

class PerformerTracer implements RequestTracer
{
    /** @var PerformerSpan[] */
    private array $spans = [];

    public function requestSpan(
        string $name,
        ?RequestSpan $parent = null,
        ?int $startTimestampNanoseconds = null
    ): RequestSpan {
        $parentId = null;
        if ($parent instanceof PerformerSpan && $parent->id() >= 0) {
            $parentId = $parent->id();
        }
        $span = new PerformerSpan(count($this->spans), $parentId, $name, $startTimestampNanoseconds);
        $this->spans[] = $span;
        return $span;
    }

    public function close(): void
    {
    }

    public function exportSpans(): array
    {
        $out = [];
        foreach ($this->spans as $span) {
            $out[] = $span->export();
        }
        return $out;
    }
}

class PerformerValueRecorder implements ValueRecorder
{
    private PerformerMeter $meter;
    private string $name;
    private array $tags;

    public function __construct(PerformerMeter $meter, string $name, array $tags)
    {
        $this->meter = $meter;
        $this->name = $name;
        $this->tags = $tags;
    }

    public function recordValue(int $value): void
    {
        $this->meter->addSample($this->name, $this->tags, $value);
    }
}

class PerformerMeter implements Meter
{
    private array $samples = [];

    public function valueRecorder(string $name, array $tags): ValueRecorder
    {
        $stringTags = [];
        foreach ($tags as $k => $v) {
            $stringTags[(string) $k] = (string) $v;
        }
        return new PerformerValueRecorder($this, $name, $stringTags);
    }

    public function close(): void
    {
    }

    public function addSample(string $name, array $tags, int $value): void
    {
        $this->samples[] = [
            'name' => $name,
            'tags' => $tags,
            'value' => $value,
        ];
    }

    public function exportMetrics(): array
    {
        return $this->samples;
    }
}
