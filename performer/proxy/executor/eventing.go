package executor

import (
	"errors"
	"fmt"
	"time"

	"google.golang.org/protobuf/types/known/durationpb"

	"github.com/couchbaselabs/transactions-fit-performer/phpbackend"
	"github.com/couchbaselabs/transactions-fit-performer/protocol/sdk"
	eventing "github.com/couchbaselabs/transactions-fit-performer/protocol/sdk/cluster/eventingfunctionmanager"
	scopeEventing "github.com/couchbaselabs/transactions-fit-performer/protocol/sdk/scope/eventingfunctionmanager"
	"github.com/couchbaselabs/transactions-fit-performer/protocol/shared"
	"github.com/couchbaselabs/transactions-fit-performer/sender"
)

func (e *Executor) performClusterEventingCommand(cmd *eventing.Command, returnResult bool,
	sender sender.ResultSender) bool {

	switch op := cmd.Command.(type) {
	case *eventing.Command_GetFunction:
		return e.performEventingGetFunction(nil, nil, op.GetFunction, returnResult, sender)
	case *eventing.Command_GetAllFunctions:
		return e.performEventingGetAllFunctions(nil, nil, op.GetAllFunctions, returnResult, sender)
	case *eventing.Command_DeployFunction:
		return e.performEventingDeployFunction(nil, nil, op.DeployFunction, returnResult, sender)
	case *eventing.Command_DropFunction:
		return e.performEventingDropFunction(nil, nil, op.DropFunction, returnResult, sender)
	case *eventing.Command_FunctionsStatus:
		return e.performEventingFunctionsStatus(nil, nil, op.FunctionsStatus, returnResult, sender)
	case *eventing.Command_PauseFunction:
		return e.performEventingPauseFunction(nil, nil, op.PauseFunction, returnResult, sender)
	case *eventing.Command_ResumeFunction:
		return e.performEventingResumeFunction(nil, nil, op.ResumeFunction, returnResult, sender)
	case *eventing.Command_UndeployFunction:
		return e.performEventingUndeployFunction(nil, nil, op.UndeployFunction, returnResult, sender)
	case *eventing.Command_UpsertFunction:
		return e.performEventingUpsertFunction(nil, nil, op.UpsertFunction, returnResult, sender)
	default:
		e.sendUnimplemented(fmt.Sprintf("cluster eventing %T", op), sender)
		return false
	}
}

func (e *Executor) performScopeEventingCommand(scope *shared.Scope, cmd *scopeEventing.Command, returnResult bool,
	sender sender.ResultSender) bool {

	if scope == nil {
		e.sendSDKError(errors.New("scope eventing command missing scope"), sender)
		return false
	}
	bucketName := scope.BucketName
	scopeName := scope.ScopeName

	switch op := cmd.Command.(type) {
	case *scopeEventing.Command_GetFunction:
		return e.performEventingGetFunction(&bucketName, &scopeName, op.GetFunction, returnResult, sender)
	case *scopeEventing.Command_GetAllFunctions:
		return e.performEventingGetAllFunctions(&bucketName, &scopeName, op.GetAllFunctions, returnResult, sender)
	case *scopeEventing.Command_DeployFunction:
		return e.performEventingDeployFunction(&bucketName, &scopeName, op.DeployFunction, returnResult, sender)
	case *scopeEventing.Command_DropFunction:
		return e.performEventingDropFunction(&bucketName, &scopeName, op.DropFunction, returnResult, sender)
	case *scopeEventing.Command_FunctionsStatus:
		return e.performEventingFunctionsStatus(&bucketName, &scopeName, op.FunctionsStatus, returnResult, sender)
	case *scopeEventing.Command_PauseFunction:
		return e.performEventingPauseFunction(&bucketName, &scopeName, op.PauseFunction, returnResult, sender)
	case *scopeEventing.Command_ResumeFunction:
		return e.performEventingResumeFunction(&bucketName, &scopeName, op.ResumeFunction, returnResult, sender)
	case *scopeEventing.Command_UndeployFunction:
		return e.performEventingUndeployFunction(&bucketName, &scopeName, op.UndeployFunction, returnResult, sender)
	case *scopeEventing.Command_UpsertFunction:
		return e.performEventingUpsertFunction(&bucketName, &scopeName, op.UpsertFunction, returnResult, sender)
	default:
		e.sendUnimplemented(fmt.Sprintf("scope eventing %T", op), sender)
		return false
	}
}

func eventingTimeoutOptions(timeout *durationpb.Duration, parentSpanId *string) (*phpbackend.Options, error) {
	if timeout == nil && parentSpanId == nil {
		return nil, nil
	}
	out := &phpbackend.Options{
		ParentSpanId: parentSpanId,
	}
	if timeout != nil {
		ms := int32(timeout.AsDuration().Milliseconds())
		out.TimeoutMillis = &ms
	}
	return out, nil
}

func (e *Executor) performEventingGetFunction(bucketName, scopeName *string, req *eventing.GetFunctionRequest,
	returnResult bool, sender sender.ResultSender) bool {

	var opts *phpbackend.Options
	var err error
	if req.Options != nil {
		opts, err = eventingTimeoutOptions(req.Options.Timeout, req.Options.ParentSpanId)
		if err != nil {
			e.sendSDKError(err, sender)
			return false
		}
	}
	name := req.Name
	return e.perform(phpbackend.ExecuteRequest{
		Op:           "eventing_get_function",
		BucketName:   bucketName,
		ScopeName:    scopeName,
		FunctionName: &name,
		Options:      opts,
	}, nil, eventingFunctionResult, returnResult, sender)
}

func (e *Executor) performEventingGetAllFunctions(bucketName, scopeName *string, req *eventing.GetAllFunctionsRequest,
	returnResult bool, sender sender.ResultSender) bool {

	var opts *phpbackend.Options
	var err error
	if req.Options != nil {
		opts, err = eventingTimeoutOptions(req.Options.Timeout, req.Options.ParentSpanId)
		if err != nil {
			e.sendSDKError(err, sender)
			return false
		}
	}
	return e.perform(phpbackend.ExecuteRequest{
		Op:         "eventing_get_all_functions",
		BucketName: bucketName,
		ScopeName:  scopeName,
		Options:    opts,
	}, nil, eventingFunctionListResult, returnResult, sender)
}

func (e *Executor) performEventingFunctionsStatus(bucketName, scopeName *string, req *eventing.FunctionsStatusRequest,
	returnResult bool, sender sender.ResultSender) bool {

	var opts *phpbackend.Options
	var err error
	if req.Options != nil {
		opts, err = eventingTimeoutOptions(req.Options.Timeout, req.Options.ParentSpanId)
		if err != nil {
			e.sendSDKError(err, sender)
			return false
		}
	}
	return e.perform(phpbackend.ExecuteRequest{
		Op:         "eventing_functions_status",
		BucketName: bucketName,
		ScopeName:  scopeName,
		Options:    opts,
	}, nil, eventingStatusResult, returnResult, sender)
}

func (e *Executor) performEventingUpsertFunction(bucketName, scopeName *string, req *eventing.UpsertFunctionRequest,
	returnResult bool, sender sender.ResultSender) bool {

	var opts *phpbackend.Options
	var err error
	if req.Options != nil {
		opts, err = eventingTimeoutOptions(req.Options.Timeout, req.Options.ParentSpanId)
		if err != nil {
			e.sendSDKError(err, sender)
			return false
		}
	}
	fn, err := eventingFunctionToWire(req.Function)
	if err != nil {
		e.sendSDKError(err, sender)
		return false
	}
	return e.perform(phpbackend.ExecuteRequest{
		Op:               "eventing_upsert_function",
		BucketName:       bucketName,
		ScopeName:        scopeName,
		EventingFunction: fn,
		Options:          opts,
	}, nil, successResult, returnResult, sender)
}

func (e *Executor) performEventingDropFunction(bucketName, scopeName *string, req *eventing.DropFunctionRequest,
	returnResult bool, sender sender.ResultSender) bool {

	var opts *phpbackend.Options
	var err error
	if req.Options != nil {
		opts, err = eventingTimeoutOptions(req.Options.Timeout, req.Options.ParentSpanId)
		if err != nil {
			e.sendSDKError(err, sender)
			return false
		}
	}
	name := req.Name
	return e.perform(phpbackend.ExecuteRequest{
		Op:           "eventing_drop_function",
		BucketName:   bucketName,
		ScopeName:    scopeName,
		FunctionName: &name,
		Options:      opts,
	}, nil, successResult, returnResult, sender)
}

func (e *Executor) performEventingDeployFunction(bucketName, scopeName *string, req *eventing.DeployFunctionRequest,
	returnResult bool, sender sender.ResultSender) bool {

	var opts *phpbackend.Options
	var err error
	if req.Options != nil {
		opts, err = eventingTimeoutOptions(req.Options.Timeout, req.Options.ParentSpanId)
		if err != nil {
			e.sendSDKError(err, sender)
			return false
		}
	}
	name := req.Name
	return e.perform(phpbackend.ExecuteRequest{
		Op:           "eventing_deploy_function",
		BucketName:   bucketName,
		ScopeName:    scopeName,
		FunctionName: &name,
		Options:      opts,
	}, nil, successResult, returnResult, sender)
}

func (e *Executor) performEventingUndeployFunction(bucketName, scopeName *string, req *eventing.UndeployFunctionRequest,
	returnResult bool, sender sender.ResultSender) bool {

	var opts *phpbackend.Options
	var err error
	if req.Options != nil {
		opts, err = eventingTimeoutOptions(req.Options.Timeout, req.Options.ParentSpanId)
		if err != nil {
			e.sendSDKError(err, sender)
			return false
		}
	}
	name := req.Name
	return e.perform(phpbackend.ExecuteRequest{
		Op:           "eventing_undeploy_function",
		BucketName:   bucketName,
		ScopeName:    scopeName,
		FunctionName: &name,
		Options:      opts,
	}, nil, successResult, returnResult, sender)
}

func (e *Executor) performEventingPauseFunction(bucketName, scopeName *string, req *eventing.PauseFunctionRequest,
	returnResult bool, sender sender.ResultSender) bool {

	var opts *phpbackend.Options
	var err error
	if req.Options != nil {
		opts, err = eventingTimeoutOptions(req.Options.Timeout, req.Options.ParentSpanId)
		if err != nil {
			e.sendSDKError(err, sender)
			return false
		}
	}
	name := req.Name
	return e.perform(phpbackend.ExecuteRequest{
		Op:           "eventing_pause_function",
		BucketName:   bucketName,
		ScopeName:    scopeName,
		FunctionName: &name,
		Options:      opts,
	}, nil, successResult, returnResult, sender)
}

func (e *Executor) performEventingResumeFunction(bucketName, scopeName *string, req *eventing.ResumeFunctionRequest,
	returnResult bool, sender sender.ResultSender) bool {

	var opts *phpbackend.Options
	var err error
	if req.Options != nil {
		opts, err = eventingTimeoutOptions(req.Options.Timeout, req.Options.ParentSpanId)
		if err != nil {
			e.sendSDKError(err, sender)
			return false
		}
	}
	name := req.Name
	return e.perform(phpbackend.ExecuteRequest{
		Op:           "eventing_resume_function",
		BucketName:   bucketName,
		ScopeName:    scopeName,
		FunctionName: &name,
		Options:      opts,
	}, nil, successResult, returnResult, sender)
}

func eventingKeyspaceToWire(ks *eventing.EventingFunctionKeyspace) (phpbackend.EventingKeyspace, error) {
	if ks == nil {
		return phpbackend.EventingKeyspace{}, errors.New("eventing keyspace is required")
	}
	return phpbackend.EventingKeyspace{
		Bucket:     ks.Bucket,
		Scope:      ks.Scope,
		Collection: ks.Collection,
	}, nil
}

func eventingKeyspaceToProto(ks phpbackend.EventingKeyspace) *eventing.EventingFunctionKeyspace {
	return &eventing.EventingFunctionKeyspace{
		Bucket:     ks.Bucket,
		Scope:      ks.Scope,
		Collection: ks.Collection,
	}
}

func eventingFunctionToWire(fn *eventing.EventingFunction) (*phpbackend.EventingFunction, error) {
	if fn == nil {
		return nil, errors.New("eventing function is required")
	}
	metadataKs, err := eventingKeyspaceToWire(fn.MetadataKeyspace)
	if err != nil {
		return nil, err
	}
	sourceKs, err := eventingKeyspaceToWire(fn.SourceKeyspace)
	if err != nil {
		return nil, err
	}

	out := &phpbackend.EventingFunction{
		Name:               fn.Name,
		Code:               fn.Code,
		MetadataKeyspace:   metadataKs,
		SourceKeyspace:     sourceKs,
		Version:            fn.Version,
		EnforceSchema:      fn.EnforceSchema,
		HandlerUuid:        fn.HandlerUuid,
		FunctionInstanceId: fn.FunctionInstanceId,
	}

	for _, b := range fn.BucketBindings {
		ks, err := eventingKeyspaceToWire(b.Name)
		if err != nil {
			return nil, err
		}
		access, err := eventingBucketAccessToWire(b.Access)
		if err != nil {
			return nil, err
		}
		out.BucketBindings = append(out.BucketBindings, phpbackend.EventingBucketBinding{
			Alias:  b.Alias,
			Name:   ks,
			Access: access,
		})
	}

	for _, c := range fn.ConstantBindings {
		out.ConstantBindings = append(out.ConstantBindings, phpbackend.EventingConstantBinding{
			Alias:   c.Alias,
			Literal: c.Literal,
		})
	}

	for _, u := range fn.UrlBindings {
		auth, err := eventingUrlAuthToWire(u.Auth)
		if err != nil {
			return nil, err
		}
		out.UrlBindings = append(out.UrlBindings, phpbackend.EventingUrlBinding{
			Alias:                  u.Alias,
			Hostname:               u.Hostname,
			AllowCookies:           u.AllowCookies,
			ValidateSslCertificate: u.ValidateSslCertificate,
			Auth:                   auth,
		})
	}

	if fn.Settings != nil {
		settings, err := eventingSettingsToWire(fn.Settings)
		if err != nil {
			return nil, err
		}
		out.Settings = settings
	}

	return out, nil
}

func eventingUrlAuthToWire(auth *eventing.EventingFunctionUrlAuth) (phpbackend.EventingUrlAuth, error) {
	if auth == nil || auth.Auth == nil {
		return phpbackend.EventingUrlAuth{Kind: "no_auth"}, nil
	}
	switch a := auth.Auth.(type) {
	case *eventing.EventingFunctionUrlAuth_NoAuth:
		return phpbackend.EventingUrlAuth{Kind: "no_auth"}, nil
	case *eventing.EventingFunctionUrlAuth_BasicAuth:
		user := a.BasicAuth.Username
		pass := a.BasicAuth.Password
		return phpbackend.EventingUrlAuth{Kind: "basic", Username: &user, Password: &pass}, nil
	case *eventing.EventingFunctionUrlAuth_DigestAuth:
		user := a.DigestAuth.Username
		pass := a.DigestAuth.Password
		return phpbackend.EventingUrlAuth{Kind: "digest", Username: &user, Password: &pass}, nil
	case *eventing.EventingFunctionUrlAuth_BearerAuth:
		key := a.BearerAuth.Key
		return phpbackend.EventingUrlAuth{Kind: "bearer", Key: &key}, nil
	default:
		return phpbackend.EventingUrlAuth{}, fmt.Errorf("unsupported eventing url auth %T", a)
	}
}

func eventingUrlAuthToProto(auth phpbackend.EventingUrlAuth) (*eventing.EventingFunctionUrlAuth, error) {
	switch auth.Kind {
	case "no_auth", "":
		return &eventing.EventingFunctionUrlAuth{
			Auth: &eventing.EventingFunctionUrlAuth_NoAuth{
				NoAuth: &eventing.EventingFunctionUrlNoAuth{},
			},
		}, nil
	case "basic":
		var user, pass string
		if auth.Username != nil {
			user = *auth.Username
		}
		if auth.Password != nil {
			pass = *auth.Password
		}
		return &eventing.EventingFunctionUrlAuth{
			Auth: &eventing.EventingFunctionUrlAuth_BasicAuth{
				BasicAuth: &eventing.EventingFunctionUrlAuthBasic{Username: user, Password: pass},
			},
		}, nil
	case "digest":
		var user, pass string
		if auth.Username != nil {
			user = *auth.Username
		}
		if auth.Password != nil {
			pass = *auth.Password
		}
		return &eventing.EventingFunctionUrlAuth{
			Auth: &eventing.EventingFunctionUrlAuth_DigestAuth{
				DigestAuth: &eventing.EventingFunctionUrlAuthDigest{Username: user, Password: pass},
			},
		}, nil
	case "bearer":
		var key string
		if auth.Key != nil {
			key = *auth.Key
		}
		return &eventing.EventingFunctionUrlAuth{
			Auth: &eventing.EventingFunctionUrlAuth_BearerAuth{
				BearerAuth: &eventing.EventingFunctionUrlAuthBearer{Key: key},
			},
		}, nil
	default:
		return nil, fmt.Errorf("unsupported eventing url auth kind %q", auth.Kind)
	}
}

func eventingSettingsToWire(s *eventing.EventingFunctionSettings) (*phpbackend.EventingFunctionSettings, error) {
	out := &phpbackend.EventingFunctionSettings{
		AppLogDir:              s.AppLogDir,
		AppLogMaxFiles:         s.AppLogMaxFiles,
		AppLogMaxSize:          s.AppLogMaxSize,
		BucketCacheAge:         s.BucketCacheAge,
		BucketCacheSize:        s.BucketCacheSize,
		CppWorkerThreadCount:   s.CppWorkerThreadCount,
		CurlMaxAllowedRespSize: s.CurlMaxAllowedRespSize,
		Description:            s.Description,
		EnableAppLogRotation:   s.EnableAppLogRotation,
		HandlerFooters:         s.HandlerFooters,
		HandlerHeaders:         s.HandlerHeaders,
		LcbInstCapacity:        s.LcbInstCapacity,
		LcbRetryCount:          s.LcbRetryCount,
		NumTimerPartitions:     s.NumTimerPartitions,
		QueryPrepareAll:        s.QueryPrepareAll,
		SockBatchSize:          s.SockBatchSize,
		TimerContextSize:       s.TimerContextSize,
		UserPrefix:             s.UserPrefix,
		WorkerCount:            s.WorkerCount,
	}

	if s.CheckpointInterval != nil {
		secs := int64(s.CheckpointInterval.AsDuration() / time.Second)
		out.CheckpointIntervalSecs = &secs
	}
	if s.ExecutionTimeout != nil {
		secs := int64(s.ExecutionTimeout.AsDuration() / time.Second)
		out.ExecutionTimeoutSecs = &secs
	}
	if s.LcbTimeout != nil {
		secs := int64(s.LcbTimeout.AsDuration() / time.Second)
		out.LcbTimeoutSecs = &secs
	}
	if s.TickDuration != nil {
		ms := s.TickDuration.AsDuration().Milliseconds()
		out.TickDurationMillis = &ms
	}
	if s.DcpStreamBoundary != nil {
		v, err := eventingDcpBoundaryToWire(*s.DcpStreamBoundary)
		if err != nil {
			return nil, err
		}
		out.DcpStreamBoundary = &v
	}
	if s.DeploymentStatus != nil {
		v, err := eventingDeploymentStatusToWire(*s.DeploymentStatus)
		if err != nil {
			return nil, err
		}
		out.DeploymentStatus = &v
	}
	if s.ProcessingStatus != nil {
		v, err := eventingProcessingStatusToWire(*s.ProcessingStatus)
		if err != nil {
			return nil, err
		}
		out.ProcessingStatus = &v
	}
	if s.LanguageCompatibility != nil {
		v, err := eventingLanguageCompatibilityToWire(*s.LanguageCompatibility)
		if err != nil {
			return nil, err
		}
		out.LanguageCompatibility = &v
	}
	if s.LogLevel != nil {
		v, err := eventingLogLevelToWire(*s.LogLevel)
		if err != nil {
			return nil, err
		}
		out.LogLevel = &v
	}
	if s.QueryConsistency != nil {
		v, err := eventingScanConsistencyToWire(*s.QueryConsistency)
		if err != nil {
			return nil, err
		}
		out.QueryConsistency = &v
	}
	return out, nil
}

func eventingSettingsToProto(s *phpbackend.EventingFunctionSettings) (*eventing.EventingFunctionSettings, error) {
	if s == nil {
		return nil, nil
	}
	out := &eventing.EventingFunctionSettings{
		AppLogDir:              s.AppLogDir,
		AppLogMaxFiles:         s.AppLogMaxFiles,
		AppLogMaxSize:          s.AppLogMaxSize,
		BucketCacheAge:         s.BucketCacheAge,
		BucketCacheSize:        s.BucketCacheSize,
		CppWorkerThreadCount:   s.CppWorkerThreadCount,
		CurlMaxAllowedRespSize: s.CurlMaxAllowedRespSize,
		Description:            s.Description,
		EnableAppLogRotation:   s.EnableAppLogRotation,
		HandlerFooters:         s.HandlerFooters,
		HandlerHeaders:         s.HandlerHeaders,
		LcbInstCapacity:        s.LcbInstCapacity,
		LcbRetryCount:          s.LcbRetryCount,
		NumTimerPartitions:     s.NumTimerPartitions,
		QueryPrepareAll:        s.QueryPrepareAll,
		SockBatchSize:          s.SockBatchSize,
		TimerContextSize:       s.TimerContextSize,
		UserPrefix:             s.UserPrefix,
		WorkerCount:            s.WorkerCount,
	}

	if s.CheckpointIntervalSecs != nil {
		out.CheckpointInterval = durationpb.New(time.Duration(*s.CheckpointIntervalSecs) * time.Second)
	}
	if s.ExecutionTimeoutSecs != nil {
		out.ExecutionTimeout = durationpb.New(time.Duration(*s.ExecutionTimeoutSecs) * time.Second)
	}
	if s.LcbTimeoutSecs != nil {
		out.LcbTimeout = durationpb.New(time.Duration(*s.LcbTimeoutSecs) * time.Second)
	}
	if s.TickDurationMillis != nil {
		out.TickDuration = durationpb.New(time.Duration(*s.TickDurationMillis) * time.Millisecond)
	}
	if s.DcpStreamBoundary != nil {
		v, err := eventingDcpBoundaryToProto(*s.DcpStreamBoundary)
		if err != nil {
			return nil, err
		}
		out.DcpStreamBoundary = &v
	}
	if s.DeploymentStatus != nil {
		v, err := eventingDeploymentStatusToProto(*s.DeploymentStatus)
		if err != nil {
			return nil, err
		}
		out.DeploymentStatus = &v
	}
	if s.ProcessingStatus != nil {
		v, err := eventingProcessingStatusToProto(*s.ProcessingStatus)
		if err != nil {
			return nil, err
		}
		out.ProcessingStatus = &v
	}
	if s.LanguageCompatibility != nil {
		v, err := eventingLanguageCompatibilityToProto(*s.LanguageCompatibility)
		if err != nil {
			return nil, err
		}
		out.LanguageCompatibility = &v
	}
	if s.LogLevel != nil {
		v, err := eventingLogLevelToProto(*s.LogLevel)
		if err != nil {
			return nil, err
		}
		out.LogLevel = &v
	}
	if s.QueryConsistency != nil {
		v, err := eventingScanConsistencyToProto(*s.QueryConsistency)
		if err != nil {
			return nil, err
		}
		out.QueryConsistency = &v
	}
	return out, nil
}

func eventingFunctionToProto(fn *phpbackend.EventingFunction) (*eventing.EventingFunction, error) {
	if fn == nil {
		return nil, errors.New("php backend did not return an eventing function")
	}

	settings, err := eventingSettingsToProto(fn.Settings)
	if err != nil {
		return nil, err
	}

	out := &eventing.EventingFunction{
		Name:               fn.Name,
		Code:               fn.Code,
		MetadataKeyspace:   eventingKeyspaceToProto(fn.MetadataKeyspace),
		SourceKeyspace:     eventingKeyspaceToProto(fn.SourceKeyspace),
		Version:            fn.Version,
		EnforceSchema:      fn.EnforceSchema,
		HandlerUuid:        fn.HandlerUuid,
		FunctionInstanceId: fn.FunctionInstanceId,
		Settings:           settings,
	}

	for _, b := range fn.BucketBindings {
		access, err := eventingBucketAccessToProto(b.Access)
		if err != nil {
			return nil, err
		}
		out.BucketBindings = append(out.BucketBindings, &eventing.EventingFunctionBucketBinding{
			Alias:  b.Alias,
			Name:   eventingKeyspaceToProto(b.Name),
			Access: access,
		})
	}

	for _, c := range fn.ConstantBindings {
		out.ConstantBindings = append(out.ConstantBindings, &eventing.EventingFunctionConstantBinding{
			Alias:   c.Alias,
			Literal: c.Literal,
		})
	}

	for _, u := range fn.UrlBindings {
		auth, err := eventingUrlAuthToProto(u.Auth)
		if err != nil {
			return nil, err
		}
		out.UrlBindings = append(out.UrlBindings, &eventing.EventingFunctionUrlBinding{
			Alias:                  u.Alias,
			Hostname:               u.Hostname,
			AllowCookies:           u.AllowCookies,
			ValidateSslCertificate: u.ValidateSslCertificate,
			Auth:                   auth,
		})
	}

	return out, nil
}

func eventingFunctionResult(resp *phpbackend.ExecuteResponse) (*sdk.Result, error) {
	fn, err := eventingFunctionToProto(resp.EventingFunction)
	if err != nil {
		return nil, err
	}
	return &sdk.Result{
		Result: &sdk.Result_EventingFunctionManagerResult{
			EventingFunctionManagerResult: &eventing.Result{
				Result: &eventing.Result_EventingFunction{
					EventingFunction: fn,
				},
			},
		},
	}, nil
}

func eventingFunctionListResult(resp *phpbackend.ExecuteResponse) (*sdk.Result, error) {
	fns := make([]*eventing.EventingFunction, 0, len(resp.EventingFunctions))
	for i := range resp.EventingFunctions {
		fn, err := eventingFunctionToProto(&resp.EventingFunctions[i])
		if err != nil {
			return nil, err
		}
		fns = append(fns, fn)
	}
	return &sdk.Result{
		Result: &sdk.Result_EventingFunctionManagerResult{
			EventingFunctionManagerResult: &eventing.Result{
				Result: &eventing.Result_EventingFunctionList{
					EventingFunctionList: &eventing.EventingFunctionList{
						Functions: fns,
					},
				},
			},
		},
	}, nil
}

func eventingStatusResult(resp *phpbackend.ExecuteResponse) (*sdk.Result, error) {
	if resp.EventingStatus == nil {
		return nil, errors.New("php backend did not return eventing status")
	}
	states := make([]*eventing.EventingFunctionState, 0, len(resp.EventingStatus.Functions))
	for _, st := range resp.EventingStatus.Functions {
		status, err := eventingFunctionStatusToProto(st.Status)
		if err != nil {
			return nil, err
		}
		depStatus, err := eventingDeploymentStatusToProto(st.DeploymentStatus)
		if err != nil {
			return nil, err
		}
		procStatus, err := eventingProcessingStatusToProto(st.ProcessingStatus)
		if err != nil {
			return nil, err
		}
		states = append(states, &eventing.EventingFunctionState{
			Name:                  st.Name,
			Status:                status,
			NumBootstrappingNodes: st.NumBootstrappingNodes,
			NumDeployedNodes:      st.NumDeployedNodes,
			DeploymentStatus:      depStatus,
			ProcessingStatus:      procStatus,
		})
	}
	return &sdk.Result{
		Result: &sdk.Result_EventingFunctionManagerResult{
			EventingFunctionManagerResult: &eventing.Result{
				Result: &eventing.Result_EventingStatus{
					EventingStatus: &eventing.EventingStatus{
						NumEventingNodes: resp.EventingStatus.NumEventingNodes,
						Functions:        states,
					},
				},
			},
		},
	}, nil
}

func eventingBucketAccessToWire(v eventing.EventingFunctionBucketAccess) (string, error) {
	switch v {
	case eventing.EventingFunctionBucketAccess_READ_ONLY:
		return "readOnly", nil
	case eventing.EventingFunctionBucketAccess_READ_WRITE:
		return "readWrite", nil
	default:
		return "", fmt.Errorf("unsupported bucket access %v", v)
	}
}

func eventingBucketAccessToProto(v string) (eventing.EventingFunctionBucketAccess, error) {
	switch v {
	case "readOnly":
		return eventing.EventingFunctionBucketAccess_READ_ONLY, nil
	case "readWrite":
		return eventing.EventingFunctionBucketAccess_READ_WRITE, nil
	default:
		return 0, fmt.Errorf("unsupported bucket access %q", v)
	}
}

func eventingDcpBoundaryToWire(v eventing.EventingFunctionDcpBoundary) (string, error) {
	switch v {
	case eventing.EventingFunctionDcpBoundary_EVERYTHING:
		return "everything", nil
	case eventing.EventingFunctionDcpBoundary_FROM_NOW:
		return "from_now", nil
	default:
		return "", fmt.Errorf("unsupported dcp boundary %v", v)
	}
}

func eventingDcpBoundaryToProto(v string) (eventing.EventingFunctionDcpBoundary, error) {
	switch v {
	case "everything":
		return eventing.EventingFunctionDcpBoundary_EVERYTHING, nil
	case "from_now":
		return eventing.EventingFunctionDcpBoundary_FROM_NOW, nil
	default:
		return 0, fmt.Errorf("unsupported dcp boundary %q", v)
	}
}

func eventingDeploymentStatusToWire(v eventing.EventingFunctionDeploymentStatus) (string, error) {
	switch v {
	case eventing.EventingFunctionDeploymentStatus_DEPLOYMENT_STATUS_DEPLOYED:
		return "deployed", nil
	case eventing.EventingFunctionDeploymentStatus_DEPLOYMENT_STATUS_UNDEPLOYED:
		return "undeployed", nil
	default:
		return "", fmt.Errorf("unsupported deployment status %v", v)
	}
}

func eventingDeploymentStatusToProto(v string) (eventing.EventingFunctionDeploymentStatus, error) {
	switch v {
	case "deployed":
		return eventing.EventingFunctionDeploymentStatus_DEPLOYMENT_STATUS_DEPLOYED, nil
	case "undeployed":
		return eventing.EventingFunctionDeploymentStatus_DEPLOYMENT_STATUS_UNDEPLOYED, nil
	default:
		return 0, fmt.Errorf("unsupported deployment status %q", v)
	}
}

func eventingProcessingStatusToWire(v eventing.EventingFunctionProcessingStatus) (string, error) {
	switch v {
	case eventing.EventingFunctionProcessingStatus_PROCESSING_STATUS_RUNNING:
		return "running", nil
	case eventing.EventingFunctionProcessingStatus_PROCESSING_STATUS_PAUSED:
		return "paused", nil
	default:
		return "", fmt.Errorf("unsupported processing status %v", v)
	}
}

func eventingProcessingStatusToProto(v string) (eventing.EventingFunctionProcessingStatus, error) {
	switch v {
	case "running":
		return eventing.EventingFunctionProcessingStatus_PROCESSING_STATUS_RUNNING, nil
	case "paused":
		return eventing.EventingFunctionProcessingStatus_PROCESSING_STATUS_PAUSED, nil
	default:
		return 0, fmt.Errorf("unsupported processing status %q", v)
	}
}

func eventingFunctionStatusToProto(v string) (eventing.EventingFunctionStatus, error) {
	switch v {
	case "deployed":
		return eventing.EventingFunctionStatus_DEPLOYED, nil
	case "deploying":
		return eventing.EventingFunctionStatus_DEPLOYING, nil
	case "paused":
		return eventing.EventingFunctionStatus_PAUSED, nil
	case "pausing":
		return eventing.EventingFunctionStatus_PAUSING, nil
	case "undeployed":
		return eventing.EventingFunctionStatus_UNDEPLOYED, nil
	case "undeploying":
		return eventing.EventingFunctionStatus_UNDEPLOYING, nil
	case "resuming":
		return eventing.EventingFunctionStatus_RESUMING, nil
	case "unknown":
		return eventing.EventingFunctionStatus_UNKNOWN, nil
	default:
		return eventing.EventingFunctionStatus_UNKNOWN, nil
	}
}

func eventingLanguageCompatibilityToWire(v eventing.EventingFunctionLanguageCompatibility) (string, error) {
	switch v {
	case eventing.EventingFunctionLanguageCompatibility_VERSION_6_0_0:
		return "6.0.0", nil
	case eventing.EventingFunctionLanguageCompatibility_VERSION_6_5_0:
		return "6.5.0", nil
	case eventing.EventingFunctionLanguageCompatibility_VERSION_6_6_2:
		return "6.6.2", nil
	case eventing.EventingFunctionLanguageCompatibility_VERSION_7_2_0:
		return "7.2.0", nil
	default:
		return "", fmt.Errorf("unsupported language compatibility %v", v)
	}
}

func eventingLanguageCompatibilityToProto(v string) (eventing.EventingFunctionLanguageCompatibility, error) {
	switch v {
	case "6.0.0":
		return eventing.EventingFunctionLanguageCompatibility_VERSION_6_0_0, nil
	case "6.5.0":
		return eventing.EventingFunctionLanguageCompatibility_VERSION_6_5_0, nil
	case "6.6.2":
		return eventing.EventingFunctionLanguageCompatibility_VERSION_6_6_2, nil
	case "7.2.0":
		return eventing.EventingFunctionLanguageCompatibility_VERSION_7_2_0, nil
	default:
		return 0, fmt.Errorf("unsupported language compatibility %q", v)
	}
}

func eventingLogLevelToWire(v eventing.EventingFunctionLogLevel) (string, error) {
	switch v {
	case eventing.EventingFunctionLogLevel_DEBUG:
		return "DEBUG", nil
	case eventing.EventingFunctionLogLevel_ERROR:
		return "ERROR", nil
	case eventing.EventingFunctionLogLevel_INFO:
		return "INFO", nil
	case eventing.EventingFunctionLogLevel_TRACE:
		return "TRACE", nil
	case eventing.EventingFunctionLogLevel_WARNING:
		return "WARNING", nil
	default:
		return "", fmt.Errorf("unsupported log level %v", v)
	}
}

func eventingLogLevelToProto(v string) (eventing.EventingFunctionLogLevel, error) {
	switch v {
	case "DEBUG":
		return eventing.EventingFunctionLogLevel_DEBUG, nil
	case "ERROR":
		return eventing.EventingFunctionLogLevel_ERROR, nil
	case "INFO":
		return eventing.EventingFunctionLogLevel_INFO, nil
	case "TRACE":
		return eventing.EventingFunctionLogLevel_TRACE, nil
	case "WARNING":
		return eventing.EventingFunctionLogLevel_WARNING, nil
	default:
		return 0, fmt.Errorf("unsupported log level %q", v)
	}
}

func eventingScanConsistencyToWire(v shared.ScanConsistency) (string, error) {
	switch v {
	case shared.ScanConsistency_NOT_BOUNDED:
		return "notBounded", nil
	case shared.ScanConsistency_REQUEST_PLUS:
		return "requestPlus", nil
	default:
		return "", fmt.Errorf("unsupported scan consistency %v", v)
	}
}

func eventingScanConsistencyToProto(v string) (shared.ScanConsistency, error) {
	switch v {
	case "notBounded":
		return shared.ScanConsistency_NOT_BOUNDED, nil
	case "requestPlus":
		return shared.ScanConsistency_REQUEST_PLUS, nil
	default:
		return 0, fmt.Errorf("unsupported scan consistency %q", v)
	}
}
