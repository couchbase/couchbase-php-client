// Package phpbackend is the JSON wire contract and HTTP client between the proxy and the PHP backend.
package phpbackend

// ConnectionParams is sent on every request so any PHP worker can serve it statelessly.
// ID isolates sequential ClusterConnectionCreate calls on the same connstr.
type ConnectionParams struct {
	ID      string `json:"id,omitempty"`
	Connstr string `json:"connstr"`

	// cluster_username/cluster_password are folded into the "password" case.
	Auth Authenticator `json:"auth"`

	Config *ClusterConfig `json:"clusterConfig,omitempty"`

	Observability *ObservabilityParams `json:"observability,omitempty"`
}

type ObservabilityParams struct {
	RecordSpans   bool `json:"recordSpans,omitempty"`
	RecordMetrics bool `json:"recordMetrics,omitempty"`
	UseNoopTracer bool `json:"useNoopTracer,omitempty"`
}

type RecordedException struct {
	Type           string `json:"type"`
	Message        string `json:"message"`
	Stacktrace     string `json:"stacktrace"`
	TimestampNanos int64  `json:"timestampNanos,omitempty"`
}

type RecordedSpan struct {
	Id                  int                    `json:"id"`
	ParentId            *int                   `json:"parentId,omitempty"`
	Name                string                 `json:"name"`
	StartTimestampNanos int64                  `json:"startTimestampNanos"`
	EndTimestampNanos   *int64                 `json:"endTimestampNanos,omitempty"`
	Tags                map[string]interface{} `json:"tags,omitempty"`
	Status              string                 `json:"status,omitempty"`
	Exceptions          []RecordedException    `json:"exceptions,omitempty"`
}

type RecordedMetric struct {
	Name  string            `json:"name"`
	Tags  map[string]string `json:"tags,omitempty"`
	Value int64             `json:"value"`
}

type Authenticator struct {
	Kind string `json:"kind"` // "password" | "certificate" | "jwt"

	Username string `json:"username,omitempty"`
	Password string `json:"password,omitempty"`

	// PEM contents, not paths; the backend writes them to files.
	Cert string `json:"cert,omitempty"`
	Key  string `json:"key,omitempty"`

	Jwt string `json:"jwt,omitempty"`
}

// ClusterConfig mirrors shared.ClusterConfig with the protocol's units preserved (...Secs is seconds) and no SDK mapping.
type ClusterConfig struct {
	UseTls              bool `json:"useTls,omitempty"`
	UseCustomSerializer bool `json:"useCustomSerializer,omitempty"`

	CertPath *string `json:"certPath,omitempty"`
	Cert     *string `json:"cert,omitempty"` // PEM contents
	Insecure *bool   `json:"insecure,omitempty"`

	KvConnectTimeoutSecs   *int32 `json:"kvConnectTimeoutSecs,omitempty"`
	KvTimeoutMillis        *int32 `json:"kvTimeoutMillis,omitempty"`
	KvDurableTimeoutMillis *int32 `json:"kvDurableTimeoutMillis,omitempty"`
	KvScanTimeoutSecs      *int32 `json:"kvScanTimeoutSecs,omitempty"`
	ViewTimeoutSecs        *int32 `json:"viewTimeoutSecs,omitempty"`
	QueryTimeoutSecs       *int32 `json:"queryTimeoutSecs,omitempty"`
	AnalyticsTimeoutSecs   *int32 `json:"analyticsTimeoutSecs,omitempty"`
	SearchTimeoutSecs      *int32 `json:"searchTimeoutSecs,omitempty"`
	ManagementTimeoutSecs  *int32 `json:"managementTimeoutSecs,omitempty"`

	Transcoder *string `json:"transcoder,omitempty"`

	EnableMutationTokens          *bool   `json:"enableMutationTokens,omitempty"`
	TcpKeepAliveTimeMillis        *int32  `json:"tcpKeepAliveTimeMillis,omitempty"`
	EnableTcpKeepAlives           *bool   `json:"enableTcpKeepAlives,omitempty"`
	ForceIpv4                     *bool   `json:"forceIpv4,omitempty"`
	ConfigPollIntervalSecs        *int32  `json:"configPollIntervalSecs,omitempty"`
	ConfigPollFloorIntervalSecs   *int32  `json:"configPollFloorIntervalSecs,omitempty"`
	ConfigIdleRedialTimeoutSecs   *int32  `json:"configIdleRedialTimeoutSecs,omitempty"`
	NumKvConnections              *int32  `json:"numKvConnections,omitempty"`
	MaxHttpConnections            *int32  `json:"maxHttpConnections,omitempty"`
	IdleHttpConnectionTimeoutSecs *int32  `json:"idleHttpConnectionTimeoutSecs,omitempty"`
	PreferredServerGroup          *string `json:"preferredServerGroup,omitempty"`

	EnableAppTelemetry           *bool   `json:"enableAppTelemetry,omitempty"`
	AppTelemetryEndpoint         *string `json:"appTelemetryEndpoint,omitempty"`
	AppTelemetryBackoffSecs      *int32  `json:"appTelemetryBackoffSecs,omitempty"`
	AppTelemetryPingIntervalSecs *int32  `json:"appTelemetryPingIntervalSecs,omitempty"`
	AppTelemetryPingTimeoutSecs  *int32  `json:"appTelemetryPingTimeoutSecs,omitempty"`
}

type DocLocation struct {
	Bucket     string `json:"bucket"`
	Scope      string `json:"scope"`
	Collection string `json:"collection"`
	Id         string `json:"id"`
}

type ContentInput struct {
	Kind string `json:"kind"` // "json" | "passthrough_string" | "byte_array" | "null"

	// JSON text, not an embedded value: PHP's assoc json_decode would turn {} into [].
	Json  string  `json:"json,omitempty"`
	Value *string `json:"value,omitempty"` // base64 for "byte_array"; a pointer so "" is still sent
}

type ContentPayload struct {
	Kind   string  `json:"kind"` // "bytes" | "string" | "int64" | "double" | "bool"
	Bytes  string  `json:"bytes,omitempty"`
	String string  `json:"string,omitempty"`
	Int64  int64   `json:"int64,omitempty"`
	Double float64 `json:"double,omitempty"`
	Bool   bool    `json:"bool,omitempty"`
}

type Expiry struct {
	RelativeSecs      *int64 `json:"relativeSecs,omitempty"`
	AbsoluteEpochSecs *int64 `json:"absoluteEpochSecs,omitempty"`
}

type ObserveBased struct {
	PersistTo   string `json:"persistTo"`
	ReplicateTo string `json:"replicateTo"`
}

// Durability carries protobuf enum names unmapped; mapping is the backend's job.
type Durability struct {
	Level   *string       `json:"level,omitempty"`
	Observe *ObserveBased `json:"observe,omitempty"`
}

// Options is the union of all forwarded KV options; nil means the driver sent no options block.
type Options struct {
	TimeoutMillis *int32      `json:"timeoutMillis,omitempty"`
	Expiry        *Expiry     `json:"expiry,omitempty"`
	Durability    *Durability `json:"durability,omitempty"`

	// Hex: the PHP SDK's cas() option rejects decimal.
	Cas *string `json:"cas,omitempty"`

	PreserveExpiry *bool `json:"preserveExpiry,omitempty"`
	WithExpiry     *bool `json:"withExpiry,omitempty"`

	Projections []string `json:"projections,omitempty"`

	Transcoder *string `json:"transcoder,omitempty"`

	ReadPreference *string `json:"readPreference,omitempty"`

	StoreSemantics  *string `json:"storeSemantics,omitempty"`
	AccessDeleted   *bool   `json:"accessDeleted,omitempty"`
	CreateAsDeleted *bool   `json:"createAsDeleted,omitempty"`

	// Delta is always positive; direction is the op.
	Delta   *int64 `json:"delta,omitempty"`
	Initial *int64 `json:"initial,omitempty"`

	// Sort and BatchTimeLimit are unsupported by PHP; forwarded so the backend rejects them.
	IdsOnly        *bool           `json:"idsOnly,omitempty"`
	BatchByteLimit *uint32         `json:"batchByteLimit,omitempty"`
	BatchItemLimit *uint32         `json:"batchItemLimit,omitempty"`
	BatchTimeLimit *uint32         `json:"batchTimeLimit,omitempty"`
	Concurrency    *uint32         `json:"concurrency,omitempty"`
	Sort           *string         `json:"sort,omitempty"`
	ConsistentWith []MutationToken `json:"consistentWith,omitempty"`

	DesiredState *string  `json:"desiredState,omitempty"`
	ServiceTypes []string `json:"serviceTypes,omitempty"`

	ParentSpanId *string `json:"-"`
}

// ScanType lifts the protocol's RangeScan.doc_id_prefix out into its own Prefix case.
type ScanType struct {
	Range    *RangeScanType    `json:"range,omitempty"`
	Sampling *SamplingScanType `json:"sampling,omitempty"`
	Prefix   *string           `json:"prefix,omitempty"`
}

// A nil term means unbounded, distinct from an empty term.
type RangeScanType struct {
	From *ScanTerm `json:"from,omitempty"`
	To   *ScanTerm `json:"to,omitempty"`
}

type ScanTerm struct {
	Term      string `json:"term"`
	Exclusive *bool  `json:"exclusive,omitempty"` // explicit false must reach the SDK
}

type SamplingScanType struct {
	Limit uint64  `json:"limit"`
	Seed  *uint64 `json:"seed,omitempty"`
}

type ScanItem struct {
	Id         string          `json:"id"`
	IdOnly     bool            `json:"idOnly"`
	Cas        string          `json:"cas,omitempty"`
	ExpiryTime *int64          `json:"expiryTime,omitempty"`
	Content    *ContentPayload `json:"content,omitempty"`
}

// StreamLine is one NDJSON line from /execute/stream; see handleExecuteStream in index.php.
type StreamLine struct {
	// After Created, failures belong to the stream rather than the command.
	Created bool `json:"created,omitempty"`

	Item *ScanItem `json:"item,omitempty"`

	Error *Exception `json:"error,omitempty"`

	// A failure converting one item; reported as streams.Error in its place, not terminal.
	ItemError *Exception `json:"itemError,omitempty"`

	// Explicit so a truncated body isn't mistaken for completion.
	Complete bool `json:"complete,omitempty"`

	Spans   []RecordedSpan   `json:"spans,omitempty"`
	Metrics []RecordedMetric `json:"metrics,omitempty"`

	// Only on a failure before the stream exists.
	OK        *bool      `json:"ok,omitempty"`
	Exception *Exception `json:"exception,omitempty"`
}

type MutateInSpec struct {
	Kind string `json:"kind"` // "upsert" | "insert" | "replace" | "remove" | "array_append" | "array_prepend" | "array_insert" | "array_add_unique" | "increment" | "decrement"
	Path string `json:"path"`

	Content  *ContentOrMacro  `json:"content,omitempty"`
	Contents []ContentOrMacro `json:"contents,omitempty"`

	Delta *int64 `json:"delta,omitempty"` // always positive

	Xattr      *bool `json:"xattr,omitempty"`
	CreatePath *bool `json:"createPath,omitempty"`

	// Empty means don't read back this spec's result.
	ContentAs string `json:"contentAs,omitempty"`
}

type ContentOrMacro struct {
	Content *ContentInput `json:"content,omitempty"`

	Macro *string `json:"macro,omitempty"`
}

// SpecResult: both fields nil when the driver didn't ask for content.
type SpecResult struct {
	Content *ContentPayload `json:"content,omitempty"`

	// Content conversion failure for this spec, not a command failure.
	Exception *Exception `json:"exception,omitempty"`
}

type LookupSpec struct {
	Kind string `json:"kind"` // "get" | "exists" | "count"
	Path string `json:"path"`

	Xattr *bool `json:"xattr,omitempty"`

	// Empty means the natural representation, unlike MutateInSpec.ContentAs.
	ContentAs string `json:"contentAs,omitempty"`
}

// Content and exists can fail independently, so each has its own exception.
type LookupSpecResult struct {
	Content          *ContentPayload `json:"content,omitempty"`
	ContentException *Exception      `json:"contentException,omitempty"`

	Exists          *bool      `json:"exists,omitempty"`
	ExistsException *Exception `json:"existsException,omitempty"`
}

type LookupReplicaResult struct {
	Cas       string             `json:"cas,omitempty"`
	IsReplica bool               `json:"isReplica"`
	Results   []LookupSpecResult `json:"results,omitempty"`
}

type ExecuteRequest struct {
	Connection ConnectionParams `json:"connection"`
	Op         string           `json:"op"`
	Location   *DocLocation     `json:"location,omitempty"`
	Content    *ContentInput    `json:"content,omitempty"`
	ContentAs  string           `json:"contentAs,omitempty"`
	Options    *Options         `json:"options,omitempty"`

	// Positional SDK arguments, not options.
	LockSeconds      *int32            `json:"lockSeconds,omitempty"`
	Expiry           *Expiry           `json:"expiry,omitempty"`
	Cas              *string           `json:"cas,omitempty"`
	BucketName       *string           `json:"bucketName,omitempty"`
	ScopeName        *string           `json:"scopeName,omitempty"`
	TimeoutMillis    *int32            `json:"timeoutMillis,omitempty"`
	FunctionName     *string           `json:"functionName,omitempty"`
	EventingFunction *EventingFunction `json:"eventingFunction,omitempty"`

	Specs       []MutateInSpec `json:"specs,omitempty"`
	LookupSpecs []LookupSpec   `json:"lookupSpecs,omitempty"`

	ScanType *ScanType `json:"scanType,omitempty"`

	Conversational *ConversationalRequest `json:"conversational,omitempty"`

	HasParentSpan bool    `json:"hasParentSpan,omitempty"`
	ParentSpanId  *string `json:"-"`
}

type ConversationalKeyspace struct {
	BucketName     string `json:"bucketName"`
	ScopeName      string `json:"scopeName"`
	CollectionName string `json:"collectionName"`
}

type ConversationalModelOptions struct {
	Provider         *string           `json:"provider,omitempty"`
	Name             *string           `json:"name,omitempty"`
	Endpoint         *string           `json:"endpoint,omitempty"`
	OutputTokenLimit *int64            `json:"outputTokenLimit,omitempty"`
	Moderation       *bool             `json:"moderation,omitempty"`
	Raw              map[string]string `json:"raw,omitempty"`
}

type ConversationalModelCredential struct {
	Type           string `json:"type"` // "capella" | "credentialStore" | "apiKey"
	Email          string `json:"email,omitempty"`
	Password       string `json:"password,omitempty"`
	OrganizationId string `json:"organizationId,omitempty"`
	CredentialName string `json:"credentialName,omitempty"`
	Key            string `json:"key,omitempty"`
}

type ConversationalChatState struct {
	HandleJson string                         `json:"handleJson"`
	Model      *ConversationalModelOptions    `json:"model,omitempty"`
	Credential *ConversationalModelCredential `json:"credential,omitempty"`
	Closed     bool                           `json:"closed,omitempty"`
}

type ConversationalRequest struct {
	Prompt                  *string                        `json:"prompt,omitempty"`
	Keyspaces               []ConversationalKeyspace       `json:"keyspaces,omitempty"`
	HandleJson              *string                        `json:"handleJson,omitempty"`
	ChatState               *ConversationalChatState       `json:"chatState,omitempty"`
	Model                   *ConversationalModelOptions    `json:"model,omitempty"`
	Credential              *ConversationalModelCredential `json:"credential,omitempty"`
	Hint                    *string                        `json:"hint,omitempty"`
	Execute                 *bool                          `json:"execute,omitempty"`
	Output                  *string                        `json:"output,omitempty"`
	UseKnowledge            *bool                          `json:"useKnowledge,omitempty"`
	ScanConsistency         *string                        `json:"scanConsistency,omitempty"`
	ConsistentWith          []MutationToken                `json:"consistentWith,omitempty"`
	ScanWaitMillis          *int32                         `json:"scanWaitMillis,omitempty"`
	UseReplica              *bool                          `json:"useReplica,omitempty"`
	ClientContextId         *string                        `json:"clientContextId,omitempty"`
	Metrics                 *bool                          `json:"metrics,omitempty"`
	Profile                 *string                        `json:"profile,omitempty"`
	TimeoutMillis           *int64                         `json:"timeoutMillis,omitempty"`
	RawParameters           map[string]string              `json:"rawParameters,omitempty"`
	InactivityTimeoutMillis *int64                         `json:"inactivityTimeoutMillis,omitempty"`
	Summarize               *bool                          `json:"summarize,omitempty"`
}

type ConversationalTokenUsage struct {
	PromptTokens     *int64 `json:"promptTokens,omitempty"`
	CompletionTokens *int64 `json:"completionTokens,omitempty"`
	TotalTokens      *int64 `json:"totalTokens,omitempty"`
}

type ConversationalWarning struct {
	Code    int32  `json:"code"`
	Message string `json:"message"`
}

type ConversationalMetrics struct {
	ElapsedTimeMillis   int64  `json:"elapsedTime"`
	ExecutionTimeMillis int64  `json:"executionTime"`
	SortCount           uint64 `json:"sortCount"`
	ResultCount         uint64 `json:"resultCount"`
	ResultSize          uint64 `json:"resultSize"`
	MutationCount       uint64 `json:"mutationCount"`
	ErrorCount          uint64 `json:"errorCount"`
	WarningCount        uint64 `json:"warningCount"`
}

type ConversationalMetaData struct {
	RequestId                     string                    `json:"requestId"`
	ClientContextId               string                    `json:"clientContextId"`
	Status                        string                    `json:"status"`
	Warnings                      []ConversationalWarning   `json:"warnings,omitempty"`
	Metrics                       *ConversationalMetrics    `json:"metrics,omitempty"`
	Profile                       *string                   `json:"profile,omitempty"`
	RequestTokens                 *ConversationalTokenUsage `json:"requestTokens,omitempty"`
	ChatTokens                    *ConversationalTokenUsage `json:"chatTokens,omitempty"`
	NaturalLanguageProcessingTime *int64                    `json:"naturalLanguageProcessingTime,omitempty"`
	GeneratedStatementExecuted    *bool                     `json:"generatedStatementExecuted,omitempty"`
}

type ConversationalQueryResult struct {
	Rows               []ContentPayload       `json:"rows,omitempty"`
	GeneratedStatement *string                `json:"generatedStatement,omitempty"`
	MetaData           ConversationalMetaData `json:"metaData"`
}

type ConversationalResponse struct {
	QueryResult *ConversationalQueryResult `json:"queryResult,omitempty"`
	HandleJson  *string                    `json:"handleJson,omitempty"`
	MetaData    *ConversationalMetaData    `json:"metaData,omitempty"`
	Closed      bool                       `json:"closed,omitempty"`
}

// Exception identifies the PHP exception class; mapping to protocol error types is in executor/exceptions.go.
type Exception struct {
	Name string `json:"name"`

	// Set via instanceof; PHP's own InvalidArgumentException must not pass as the SDK's.
	Couchbase bool `json:"couchbase,omitempty"`

	Serialized string `json:"serialized"`
}

func (e *Exception) GetName() string {
	if e == nil {
		return "MissingException"
	}
	return e.Name
}

func (e *Exception) GetSerialized() string {
	if e == nil {
		return "the php backend reported a failure with no exception attached"
	}
	return e.Serialized
}

func (e *Exception) IsCouchbase() bool {
	if e == nil {
		return false
	}
	return e.Couchbase
}

type ExecuteResponse struct {
	OK           bool            `json:"ok"`
	ElapsedNanos int64           `json:"elapsedNanos"`
	Cas          string          `json:"cas,omitempty"`
	ExpiryTime   *int64          `json:"expiryTime,omitempty"`
	Content      *ContentPayload `json:"content,omitempty"`

	MutationToken *MutationToken `json:"mutationToken,omitempty"`

	Exists *bool `json:"exists,omitempty"`

	IsReplica *bool `json:"isReplica,omitempty"`

	SpecResults []SpecResult `json:"specResults,omitempty"`

	Counter *int64 `json:"counter,omitempty"`

	Replicas []ReplicaResult `json:"replicas,omitempty"`

	LookupResults  []LookupSpecResult    `json:"lookupResults,omitempty"`
	LookupReplicas []LookupReplicaResult `json:"lookupReplicas,omitempty"`

	Conversational *ConversationalResponse `json:"conversational,omitempty"`

	EventingFunction  *EventingFunction  `json:"eventingFunction,omitempty"`
	EventingFunctions []EventingFunction `json:"eventingFunctions,omitempty"`
	EventingStatus    *EventingStatus    `json:"eventingStatus,omitempty"`

	Spans   []RecordedSpan   `json:"spans,omitempty"`
	Metrics []RecordedMetric `json:"metrics,omitempty"`

	Exception *Exception `json:"exception,omitempty"`
}

type EventingKeyspace struct {
	Bucket     string  `json:"bucket"`
	Scope      *string `json:"scope,omitempty"`
	Collection *string `json:"collection,omitempty"`
}

type EventingBucketBinding struct {
	Alias  string           `json:"alias"`
	Name   EventingKeyspace `json:"name"`
	Access string           `json:"access"`
}

type EventingConstantBinding struct {
	Alias   string `json:"alias"`
	Literal string `json:"literal"`
}

type EventingUrlAuth struct {
	Kind     string  `json:"kind"` // "no_auth" | "basic" | "digest" | "bearer"
	Username *string `json:"username,omitempty"`
	Password *string `json:"password,omitempty"`
	Key      *string `json:"key,omitempty"`
}

type EventingUrlBinding struct {
	Alias                  string          `json:"alias"`
	Hostname               string          `json:"hostname"`
	AllowCookies           bool            `json:"allowCookies"`
	ValidateSslCertificate bool            `json:"validateSslCertificate"`
	Auth                   EventingUrlAuth `json:"auth"`
}

type EventingFunctionSettings struct {
	AppLogDir              *string  `json:"appLogDir,omitempty"`
	AppLogMaxFiles         *int64   `json:"appLogMaxFiles,omitempty"`
	AppLogMaxSize          *int64   `json:"appLogMaxSize,omitempty"`
	BucketCacheAge         *int64   `json:"bucketCacheAge,omitempty"`
	BucketCacheSize        *int64   `json:"bucketCacheSize,omitempty"`
	CheckpointIntervalSecs *int64   `json:"checkpointIntervalSecs,omitempty"`
	CppWorkerThreadCount   *int64   `json:"cppWorkerThreadCount,omitempty"`
	CurlMaxAllowedRespSize *int64   `json:"curlMaxAllowedRespSize,omitempty"`
	DcpStreamBoundary      *string  `json:"dcpStreamBoundary,omitempty"`
	DeploymentStatus       *string  `json:"deploymentStatus,omitempty"`
	Description            *string  `json:"description,omitempty"`
	EnableAppLogRotation   *bool    `json:"enableAppLogRotation,omitempty"`
	ExecutionTimeoutSecs   *int64   `json:"executionTimeoutSecs,omitempty"`
	HandlerFooters         []string `json:"handlerFooters,omitempty"`
	HandlerHeaders         []string `json:"handlerHeaders,omitempty"`
	LanguageCompatibility  *string  `json:"languageCompatibility,omitempty"`
	LcbInstCapacity        *int64   `json:"lcbInstCapacity,omitempty"`
	LcbRetryCount          *int64   `json:"lcbRetryCount,omitempty"`
	LcbTimeoutSecs         *int64   `json:"lcbTimeoutSecs,omitempty"`
	LogLevel               *string  `json:"logLevel,omitempty"`
	NumTimerPartitions     *int64   `json:"numTimerPartitions,omitempty"`
	ProcessingStatus       *string  `json:"processingStatus,omitempty"`
	QueryConsistency       *string  `json:"queryConsistency,omitempty"`
	QueryPrepareAll        *bool    `json:"queryPrepareAll,omitempty"`
	SockBatchSize          *int64   `json:"sockBatchSize,omitempty"`
	TickDurationMillis     *int64   `json:"tickDurationMillis,omitempty"`
	TimerContextSize       *int64   `json:"timerContextSize,omitempty"`
	UserPrefix             *string  `json:"userPrefix,omitempty"`
	WorkerCount            *int64   `json:"workerCount,omitempty"`
}

type EventingFunction struct {
	Name               string                    `json:"name"`
	Code               string                    `json:"code"`
	MetadataKeyspace   EventingKeyspace          `json:"metadataKeyspace"`
	SourceKeyspace     EventingKeyspace          `json:"sourceKeyspace"`
	Version            *string                   `json:"version,omitempty"`
	EnforceSchema      *bool                     `json:"enforceSchema,omitempty"`
	HandlerUuid        *int64                    `json:"handlerUuid,omitempty"`
	FunctionInstanceId *string                   `json:"functionInstanceId,omitempty"`
	BucketBindings     []EventingBucketBinding   `json:"bucketBindings,omitempty"`
	UrlBindings        []EventingUrlBinding      `json:"urlBindings,omitempty"`
	ConstantBindings   []EventingConstantBinding `json:"constantBindings,omitempty"`
	Settings           *EventingFunctionSettings `json:"settings,omitempty"`
}

type EventingFunctionState struct {
	Name                  string `json:"name"`
	Status                string `json:"status"`
	NumBootstrappingNodes int32  `json:"numBootstrappingNodes"`
	NumDeployedNodes      int32  `json:"numDeployedNodes"`
	DeploymentStatus      string `json:"deploymentStatus"`
	ProcessingStatus      string `json:"processingStatus"`
}

type EventingStatus struct {
	NumEventingNodes int32                   `json:"numEventingNodes"`
	Functions        []EventingFunctionState `json:"functions"`
}

type ReplicaResult struct {
	Cas       string          `json:"cas,omitempty"`
	IsReplica bool            `json:"isReplica"`
	Content   *ContentPayload `json:"content,omitempty"`
}

// PartitionUuid and SequenceNumber are hex strings: PHP has no uint64.
type MutationToken struct {
	PartitionId    int32  `json:"partitionId"`
	PartitionUuid  string `json:"partitionUuid"`
	SequenceNumber string `json:"sequenceNumber"`
	BucketName     string `json:"bucketName"`
}

type connectionRequest struct {
	Connection ConnectionParams `json:"connection"`
}

type connectionResponse struct {
	OK        bool       `json:"ok"`
	Exception *Exception `json:"exception,omitempty"`
}
