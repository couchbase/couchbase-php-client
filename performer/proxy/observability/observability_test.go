package observability

import (
	"context"
	"testing"

	sdktrace "go.opentelemetry.io/otel/sdk/trace"
	"go.opentelemetry.io/otel/sdk/trace/tracetest"
	semconv "go.opentelemetry.io/otel/semconv/v1.24.0"

	"github.com/couchbaselabs/transactions-fit-performer/phpbackend"
)

func TestReplaySpansRecordsExceptionEvent(t *testing.T) {
	exporter := tracetest.NewInMemoryExporter()
	tp := sdktrace.NewTracerProvider(sdktrace.WithSyncer(exporter))
	defer func() { _ = tp.Shutdown(context.Background()) }()

	p := &Provider{
		tracerProvider: tp,
		tracer:         tp.Tracer("test"),
	}

	endTs := int64(2000)
	p.ReplaySpans(context.Background(), []phpbackend.RecordedSpan{
		{
			Id:                  0,
			Name:                "replace",
			StartTimestampNanos: 1000,
			EndTimestampNanos:   &endTs,
			Status:              "error",
			Exceptions: []phpbackend.RecordedException{
				{
					Type:           "Couchbase\\Exception\\DocumentNotFoundException",
					Message:        "document not found",
					Stacktrace:     "#0 test.php(1): replace()",
					TimestampNanos: 1500,
				},
			},
		},
	})

	spans := exporter.GetSpans()
	if len(spans) != 1 {
		t.Fatalf("expected 1 span, got %d", len(spans))
	}
	events := spans[0].Events
	if len(events) != 1 {
		t.Fatalf("expected 1 span event, got %d", len(events))
	}
	ev := events[0]
	if ev.Name != semconv.ExceptionEventName {
		t.Fatalf("expected event name %q, got %q", semconv.ExceptionEventName, ev.Name)
	}
	if len(ev.Attributes) != 3 {
		t.Fatalf("expected 3 exception attributes, got %d", len(ev.Attributes))
	}
	attrs := make(map[string]string, len(ev.Attributes))
	for _, kv := range ev.Attributes {
		attrs[string(kv.Key)] = kv.Value.AsString()
	}
	if attrs[string(semconv.ExceptionTypeKey)] != "Couchbase\\Exception\\DocumentNotFoundException" {
		t.Fatalf("unexpected exception.type: %q", attrs[string(semconv.ExceptionTypeKey)])
	}
	if attrs[string(semconv.ExceptionMessageKey)] != "document not found" {
		t.Fatalf("unexpected exception.message: %q", attrs[string(semconv.ExceptionMessageKey)])
	}
	if attrs[string(semconv.ExceptionStacktraceKey)] != "#0 test.php(1): replace()" {
		t.Fatalf("unexpected exception.stacktrace: %q", attrs[string(semconv.ExceptionStacktraceKey)])
	}
}
