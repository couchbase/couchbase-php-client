package observability

import (
	"context"
	"fmt"
	"net/url"
	"strings"
	"sync"
	"time"

	"go.opentelemetry.io/otel"
	"go.opentelemetry.io/otel/attribute"
	"go.opentelemetry.io/otel/codes"
	"go.opentelemetry.io/otel/exporters/otlp/otlpmetric/otlpmetricgrpc"
	"go.opentelemetry.io/otel/exporters/otlp/otlptrace/otlptracegrpc"
	"go.opentelemetry.io/otel/metric"
	sdkmetric "go.opentelemetry.io/otel/sdk/metric"
	"go.opentelemetry.io/otel/sdk/resource"
	sdktrace "go.opentelemetry.io/otel/sdk/trace"
	semconv "go.opentelemetry.io/otel/semconv/v1.24.0"
	"go.opentelemetry.io/otel/trace"

	"github.com/couchbaselabs/transactions-fit-performer/phpbackend"
	protoObs "github.com/couchbaselabs/transactions-fit-performer/protocol/observability"
)

// Provider owns the OpenTelemetry TracerProvider and MeterProvider for a single cluster connection.
type Provider struct {
	tracerProvider *sdktrace.TracerProvider
	tracer         trace.Tracer
	meterProvider  *sdkmetric.MeterProvider
	meter          metric.Meter
	useNoopTracer  bool

	histLock   sync.Mutex
	histograms map[string]metric.Float64Histogram
}

func NewProvider(ctx context.Context, cfg *protoObs.Config) (*Provider, error) {
	p := &Provider{
		useNoopTracer: cfg.GetUseNoopTracer(),
		histograms:    make(map[string]metric.Float64Histogram),
	}

	if cfg.Tracing != nil && !cfg.GetUseNoopTracer() {
		endpoint, insecure := normalizeOtlpEndpoint(cfg.Tracing.GetEndpointHostname())
		opts := []otlptracegrpc.Option{
			otlptracegrpc.WithEndpoint(endpoint),
		}
		if insecure {
			opts = append(opts, otlptracegrpc.WithInsecure())
		}
		exp, err := otlptracegrpc.New(ctx, opts...)
		if err != nil {
			return nil, fmt.Errorf("creating OTLP trace exporter for %q: %w", endpoint, err)
		}

		res := buildResource(cfg.Tracing.GetResources())
		sampler := buildSampler(cfg.Tracing.GetSamplingPercentage())

		tpOpts := []sdktrace.TracerProviderOption{
			sdktrace.WithResource(res),
			sdktrace.WithSampler(sampler),
		}
		if cfg.Tracing.GetBatching() {
			interval := time.Duration(cfg.Tracing.GetExportEveryMillis()) * time.Millisecond
			if interval <= 0 {
				interval = 50 * time.Millisecond
			}
			tpOpts = append(tpOpts, sdktrace.WithBatcher(exp, sdktrace.WithBatchTimeout(interval)))
		} else {
			tpOpts = append(tpOpts, sdktrace.WithSyncer(exp))
		}

		p.tracerProvider = sdktrace.NewTracerProvider(tpOpts...)
		p.tracer = p.tracerProvider.Tracer("couchbase-php-fit-performer")
	}

	if cfg.Metrics != nil {
		endpoint, insecure := normalizeOtlpEndpoint(cfg.Metrics.GetEndpointHostname())
		opts := []otlpmetricgrpc.Option{
			otlpmetricgrpc.WithEndpoint(endpoint),
		}
		if insecure {
			opts = append(opts, otlpmetricgrpc.WithInsecure())
		}
		exp, err := otlpmetricgrpc.New(ctx, opts...)
		if err != nil {
			_ = p.Shutdown(ctx)
			return nil, fmt.Errorf("creating OTLP metric exporter for %q: %w", endpoint, err)
		}

		res := buildResource(cfg.Metrics.GetResources())
		interval := time.Duration(cfg.Metrics.GetExportEveryMillis()) * time.Millisecond
		if interval <= 0 {
			interval = 50 * time.Millisecond
		}
		reader := sdkmetric.NewPeriodicReader(exp, sdkmetric.WithInterval(interval))
		p.meterProvider = sdkmetric.NewMeterProvider(
			sdkmetric.WithResource(res),
			sdkmetric.WithReader(reader),
		)
		p.meter = p.meterProvider.Meter("couchbase-php-fit-performer")
	}

	return p, nil
}

func (p *Provider) Params() *phpbackend.ObservabilityParams {
	if p == nil {
		return nil
	}
	return &phpbackend.ObservabilityParams{
		RecordSpans:   p.tracerProvider != nil,
		RecordMetrics: p.meterProvider != nil,
		UseNoopTracer: p.useNoopTracer,
	}
}

func (p *Provider) Tracer() trace.Tracer {
	if p != nil && p.tracer != nil {
		return p.tracer
	}
	return otel.Tracer("couchbase-php-fit-performer-noop")
}

func (p *Provider) Shutdown(ctx context.Context) error {
	if p == nil {
		return nil
	}
	var firstErr error
	if p.tracerProvider != nil {
		if err := p.tracerProvider.Shutdown(ctx); err != nil && firstErr == nil {
			firstErr = err
		}
	}
	if p.meterProvider != nil {
		if err := p.meterProvider.Shutdown(ctx); err != nil && firstErr == nil {
			firstErr = err
		}
	}
	return firstErr
}

// ReplaySpans recreates spans recorded by the PHP SDK on the connection's OTel TracerProvider.
func (p *Provider) ReplaySpans(parentCtx context.Context, spans []phpbackend.RecordedSpan) {
	if p == nil || p.tracer == nil || len(spans) == 0 {
		return
	}
	if parentCtx == nil {
		parentCtx = context.Background()
	}

	ctxs := make(map[int]context.Context, len(spans))
	created := make([]struct {
		span trace.Span
		end  *int64
	}, 0, len(spans))

	for _, rec := range spans {
		pCtx := parentCtx
		if rec.ParentId != nil {
			if found, ok := ctxs[*rec.ParentId]; ok {
				pCtx = found
			}
		}

		startOpts := []trace.SpanStartOption{trace.WithSpanKind(trace.SpanKindClient)}
		if rec.StartTimestampNanos > 0 {
			startOpts = append(startOpts, trace.WithTimestamp(time.Unix(0, rec.StartTimestampNanos)))
		}
		if len(rec.Tags) > 0 {
			startOpts = append(startOpts, trace.WithAttributes(mapToAttributes(rec.Tags)...))
		}

		spanCtx, span := p.tracer.Start(pCtx, rec.Name, startOpts...)
		switch rec.Status {
		case "ok":
			span.SetStatus(codes.Ok, "")
		case "error":
			span.SetStatus(codes.Error, "")
		}
		for _, ex := range rec.Exceptions {
			eventOpts := []trace.EventOption{
				trace.WithAttributes(
					semconv.ExceptionTypeKey.String(ex.Type),
					semconv.ExceptionMessageKey.String(ex.Message),
					semconv.ExceptionStacktraceKey.String(ex.Stacktrace),
				),
			}
			if ex.TimestampNanos > 0 {
				eventOpts = append(eventOpts, trace.WithTimestamp(time.Unix(0, ex.TimestampNanos)))
			}
			span.AddEvent(semconv.ExceptionEventName, eventOpts...)
		}

		ctxs[rec.Id] = spanCtx
		created = append(created, struct {
			span trace.Span
			end  *int64
		}{span: span, end: rec.EndTimestampNanos})
	}

	for i := len(created) - 1; i >= 0; i-- {
		item := created[i]
		if item.end != nil && *item.end > 0 {
			item.span.End(trace.WithTimestamp(time.Unix(0, *item.end)))
		} else {
			item.span.End()
		}
	}
}

// ReplayMetrics records metric observations captured by the PHP SDK onto the OTel MeterProvider.
func (p *Provider) ReplayMetrics(ctx context.Context, metrics []phpbackend.RecordedMetric) {
	if p == nil || p.meter == nil || len(metrics) == 0 {
		return
	}
	for _, rec := range metrics {
		unit := rec.Tags["__unit"]
		hist, err := p.histogram(rec.Name, unit)
		if err != nil {
			continue
		}
		attrs := make([]attribute.KeyValue, 0, len(rec.Tags))
		for k, v := range rec.Tags {
			if k == "__unit" {
				continue
			}
			attrs = append(attrs, attribute.String(k, v))
		}
		val := float64(rec.Value)
		if unit == "s" {
			// PHP's ObservabilityHandler records operation duration in microseconds with __unit=s.
			val = val / 1e6
		}
		hist.Record(ctx, val, metric.WithAttributes(attrs...))
	}
}

func (p *Provider) histogram(name, unit string) (metric.Float64Histogram, error) {
	key := name + "\x00" + unit
	p.histLock.Lock()
	defer p.histLock.Unlock()

	if h, ok := p.histograms[key]; ok {
		return h, nil
	}
	opts := []metric.Float64HistogramOption{}
	if unit != "" {
		opts = append(opts, metric.WithUnit(unit))
	}
	h, err := p.meter.Float64Histogram(name, opts...)
	if err != nil {
		return nil, err
	}
	p.histograms[key] = h
	return h, nil
}

type spanEntry struct {
	ctx    context.Context
	span   trace.Span
	connID string
}

// SpanRegistry maps FIT SpanCreate span IDs to active OpenTelemetry spans.
type SpanRegistry struct {
	lock  sync.Mutex
	spans map[string]spanEntry
}

func NewSpanRegistry() *SpanRegistry {
	return &SpanRegistry{
		spans: make(map[string]spanEntry),
	}
}

func (r *SpanRegistry) Create(req *protoObs.SpanCreateRequest, provider *Provider) error {
	r.lock.Lock()
	defer r.lock.Unlock()

	parentCtx := context.Background()
	if req.ParentSpanId != nil {
		parent, ok := r.spans[*req.ParentSpanId]
		if !ok {
			return fmt.Errorf("parent span %q not found", *req.ParentSpanId)
		}
		parentCtx = parent.ctx
	}

	attrs := protoAttributes(req.GetAttributes())
	opts := []trace.SpanStartOption{trace.WithSpanKind(trace.SpanKindClient)}
	if len(attrs) > 0 {
		opts = append(opts, trace.WithAttributes(attrs...))
	}

	spanCtx, span := provider.Tracer().Start(parentCtx, req.GetName(), opts...)
	r.spans[req.GetId()] = spanEntry{
		ctx:    spanCtx,
		span:   span,
		connID: req.GetClusterConnectionId(),
	}
	return nil
}

func (r *SpanRegistry) Context(id string) (context.Context, error) {
	r.lock.Lock()
	defer r.lock.Unlock()

	entry, ok := r.spans[id]
	if !ok {
		return nil, fmt.Errorf("span %q not found", id)
	}
	return entry.ctx, nil
}

func (r *SpanRegistry) Finish(id string) error {
	r.lock.Lock()
	entry, ok := r.spans[id]
	if ok {
		delete(r.spans, id)
	}
	r.lock.Unlock()

	if !ok {
		return fmt.Errorf("span %q not found", id)
	}
	entry.span.End()
	return nil
}

func (r *SpanRegistry) RemoveByConnection(connID string) {
	r.lock.Lock()
	var toEnd []trace.Span
	for id, entry := range r.spans {
		if entry.connID == connID {
			toEnd = append(toEnd, entry.span)
			delete(r.spans, id)
		}
	}
	r.lock.Unlock()

	for _, span := range toEnd {
		span.End()
	}
}

func normalizeOtlpEndpoint(raw string) (string, bool) {
	trimmed := strings.TrimSpace(raw)
	if strings.HasPrefix(trimmed, "http://") || strings.HasPrefix(trimmed, "https://") {
		if parsed, err := url.Parse(trimmed); err == nil && parsed.Host != "" {
			return parsed.Host, parsed.Scheme == "http"
		}
	}
	return strings.TrimRight(trimmed, "/"), true
}

func buildResource(attrs map[string]*protoObs.Attribute) *resource.Resource {
	kvs := protoAttributes(attrs)
	return resource.NewWithAttributes(semconv.SchemaURL, kvs...)
}

func buildSampler(pct float32) sdktrace.Sampler {
	const eps = 1e-6
	if pct <= eps {
		return sdktrace.NeverSample()
	}
	if pct >= 1.0-eps {
		return sdktrace.AlwaysSample()
	}
	return sdktrace.TraceIDRatioBased(float64(pct))
}

func protoAttributes(attrs map[string]*protoObs.Attribute) []attribute.KeyValue {
	if len(attrs) == 0 {
		return nil
	}
	out := make([]attribute.KeyValue, 0, len(attrs))
	for k, v := range attrs {
		if v == nil {
			continue
		}
		switch val := v.Value.(type) {
		case *protoObs.Attribute_ValueString:
			out = append(out, attribute.String(k, val.ValueString))
		case *protoObs.Attribute_ValueLong:
			out = append(out, attribute.Int64(k, val.ValueLong))
		case *protoObs.Attribute_ValueBoolean:
			out = append(out, attribute.Bool(k, val.ValueBoolean))
		}
	}
	return out
}

func mapToAttributes(tags map[string]interface{}) []attribute.KeyValue {
	out := make([]attribute.KeyValue, 0, len(tags))
	for k, v := range tags {
		switch tv := v.(type) {
		case string:
			out = append(out, attribute.String(k, tv))
		case bool:
			out = append(out, attribute.Bool(k, tv))
		case float64:
			if tv == float64(int64(tv)) {
				out = append(out, attribute.Int64(k, int64(tv)))
			} else {
				out = append(out, attribute.Float64(k, tv))
			}
		case int64:
			out = append(out, attribute.Int64(k, tv))
		case int:
			out = append(out, attribute.Int(k, tv))
		}
	}
	return out
}
